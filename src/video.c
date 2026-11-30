#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <SDL.h>
#include "launcher.h"
#include "debug.h"
#include "video.h"

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;

#ifdef HAVE_FFMPEG
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>

#define LATE_MS 250             // a frame this late means the computer fell behind: play on from here instead of rushing

typedef struct {
    AVFormatContext *format;
    AVCodecContext *codec;
    struct SwsContext *scaler;
    int stream;
    AVRational time_base;
    double frame_ms;            // the length of one frame, used when the file has no timestamps
    int width, height;          // the size the video is shown at (even numbers)
    Uint8 *work[3];             // the picture being made
    Uint8 *ready[3];            // the newest finished picture
    int pitch[3];
    bool fresh;                 // ready[] holds a picture that has not been uploaded yet
    SDL_Thread *thread;
    SDL_mutex *lock;
    volatile bool quit;
    volatile bool paused;
    SDL_Texture *texture;
    enum AVPixelFormat hw_pix_fmt;      // the format of the frames when the graphics card decodes (AV_PIX_FMT_NONE: the processor does)
    const char *how;                    // "vaapi", "cuda", "vdpau" or "software" (for the log)
} Video;

static Video *video = NULL;

static void free_planes(Video *v)
{
    for (int i = 0; i < 3; i++) {
        free(v->work[i]);
        free(v->ready[i]);
        v->work[i] = v->ready[i] = NULL;
    }
}

// Sleep until `when` (milliseconds on the SDL clock), but wake up quickly to stop or pause
static void wait_until(Video *v, Uint32 start, double offset_ms)
{
    for (;;) {
        double passed = (double) (Uint32) (SDL_GetTicks() - start);
        double left = offset_ms - passed;
        if (v->quit || v->paused || left <= 0.0)
            return;
        SDL_Delay(left > 15.0 ? 15 : (Uint32) left + 1);
    }
}

// Convert a decoded frame to the size and format of the texture and hand it to the main thread
static void publish(Video *v, AVFrame *frame)
{
    v->scaler = sws_getCachedContext(v->scaler,
                    frame->width, frame->height, (enum AVPixelFormat) frame->format,
                    v->width, v->height, AV_PIX_FMT_YUV420P,
                    SWS_BILINEAR, NULL, NULL, NULL);
    if (v->scaler == NULL)
        return;
    uint8_t *dst[4] = { v->work[0], v->work[1], v->work[2], NULL };
    int dst_pitch[4] = { v->pitch[0], v->pitch[1], v->pitch[2], 0 };
    sws_scale(v->scaler, (const uint8_t *const *) frame->data, frame->linesize, 0, frame->height, dst, dst_pitch);
    SDL_LockMutex(v->lock);
    for (int i = 0; i < 3; i++) {
        Uint8 *swap = v->ready[i];
        v->ready[i] = v->work[i];
        v->work[i] = swap;
    }
    v->fresh = true;
    SDL_UnlockMutex(v->lock);
}

static int decode_thread(void *data)
{
    Video *v = data;
    AVPacket *packet = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    AVFrame *system_frame = av_frame_alloc();       // a frame the graphics card decoded, copied back to the main memory
    if (packet == NULL || frame == NULL || system_frame == NULL) {
        av_packet_free(&packet);
        av_frame_free(&frame);
        av_frame_free(&system_frame);
        return 0;
    }
    Uint32 start = SDL_GetTicks();      // when the video's time 0 is on the SDL clock
    bool rebase = true;                 // set the clock again at the next frame (start, after a loop, after a pause)
    double last_ms = 0.0;
    int frames_this_round = 0;
    int empty_rounds = 0;

    while (!v->quit) {
        if (v->paused) {
            rebase = true;
            SDL_Delay(50);
            continue;
        }
        int result = av_read_frame(v->format, packet);
        if (result < 0) {                                       // the end of the file: go back to the start
            if (frames_this_round == 0 && ++empty_rounds >= 3) {
                log_error("The wallpaper video could not be played, stopping it");
                break;
            }
            if (frames_this_round > 0)
                empty_rounds = 0;
            frames_this_round = 0;
            av_seek_frame(v->format, v->stream, 0, AVSEEK_FLAG_BACKWARD);
            avcodec_flush_buffers(v->codec);
            rebase = true;
            last_ms = 0.0;
            continue;
        }
        if (packet->stream_index != v->stream) {
            av_packet_unref(packet);
            continue;
        }
        result = avcodec_send_packet(v->codec, packet);
        av_packet_unref(packet);
        if (result < 0 && result != AVERROR(EAGAIN))
            continue;
        while (!v->quit && !v->paused && avcodec_receive_frame(v->codec, frame) == 0) {
            double pts_ms;
            int64_t stamp = frame->best_effort_timestamp;
            if (stamp != AV_NOPTS_VALUE)
                pts_ms = (double) stamp * av_q2d(v->time_base) * 1000.0;
            else
                pts_ms = last_ms + v->frame_ms;
            if (frames_this_round == 0 || pts_ms < last_ms - 1000.0)
                rebase = true;                                  // the first frame of a round (or the time jumped back)
            Uint32 now = SDL_GetTicks();
            if (rebase) {
                start = now - (Uint32) (pts_ms > 0.0 ? pts_ms : 0.0);
                rebase = false;
            }
            wait_until(v, start, pts_ms);
            if (v->quit || v->paused) {
                av_frame_unref(frame);
                break;
            }
            double late = (double) (Uint32) (SDL_GetTicks() - start) - pts_ms;
            if (late > LATE_MS)
                start = SDL_GetTicks() - (Uint32) (pts_ms > 0.0 ? pts_ms : 0.0);
            else if (late > v->frame_ms * 2.0 + 1.0) {          // a little behind: skip this picture to catch up
                last_ms = pts_ms;
                frames_this_round++;
                av_frame_unref(frame);
                continue;
            }
            AVFrame *shown = frame;
            if (v->hw_pix_fmt != AV_PIX_FMT_NONE && frame->format == (int) v->hw_pix_fmt) {
                if (av_hwframe_transfer_data(system_frame, frame, 0) < 0) {
                    av_frame_unref(frame);
                    continue;
                }
                system_frame->best_effort_timestamp = frame->best_effort_timestamp;
                shown = system_frame;
            }
            publish(v, shown);
            last_ms = pts_ms;
            frames_this_round++;
            av_frame_unref(system_frame);
            av_frame_unref(frame);
        }
    }
    av_packet_free(&packet);
    av_frame_free(&frame);
    av_frame_free(&system_frame);
    return 0;
}

// The graphics card's way of decoding, found in the decoder's list of what it can do
static enum AVPixelFormat hw_format_for(const AVCodec *decoder, enum AVHWDeviceType type)
{
    for (int i = 0;; i++) {
        const AVCodecHWConfig *hw = avcodec_get_hw_config(decoder, i);
        if (hw == NULL)
            return AV_PIX_FMT_NONE;
        if ((hw->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) && hw->device_type == type)
            return hw->pix_fmt;
    }
}

// ffmpeg asks which of the formats the video can be decoded to it wants: take the graphics card's if it is offered
static enum AVPixelFormat pick_format(AVCodecContext *context, const enum AVPixelFormat *formats)
{
    const Video *v = context->opaque;
    for (const enum AVPixelFormat *f = formats; *f != AV_PIX_FMT_NONE; f++)
        if (*f == v->hw_pix_fmt)
            return *f;
    return AV_PIX_FMT_NONE;                                     // not offered: decoding fails and the next way is tried
}

// Make the decoder. type is "vaapi", "cuda" or "vdpau" (the graphics card), or NULL for the processor.
static bool open_decoder(Video *v, const AVCodec *decoder, const char *type)
{
    AVStream *stream = v->format->streams[v->stream];
    v->hw_pix_fmt = AV_PIX_FMT_NONE;
    AVCodecContext *context = avcodec_alloc_context3(decoder);
    if (context == NULL || avcodec_parameters_to_context(context, stream->codecpar) < 0) {
        avcodec_free_context(&context);
        return false;
    }
    if (type != NULL) {
        enum AVHWDeviceType device_type = av_hwdevice_find_type_by_name(type);
        if (device_type == AV_HWDEVICE_TYPE_NONE) {
            avcodec_free_context(&context);
            return false;
        }
        v->hw_pix_fmt = hw_format_for(decoder, device_type);
        AVBufferRef *device = NULL;
        if (v->hw_pix_fmt == AV_PIX_FMT_NONE || av_hwdevice_ctx_create(&device, device_type, NULL, NULL, 0) < 0) {
            v->hw_pix_fmt = AV_PIX_FMT_NONE;
            avcodec_free_context(&context);
            return false;
        }
        context->hw_device_ctx = av_buffer_ref(device);
        av_buffer_unref(&device);
        context->get_format = pick_format;
        context->opaque = v;
        context->thread_count = 1;                              // the graphics card does the work
    }
    else {
        context->thread_count = 0;                              // 0: as many as the computer has
        context->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
    }
    if (avcodec_open2(context, decoder, NULL) < 0) {
        v->hw_pix_fmt = AV_PIX_FMT_NONE;
        avcodec_free_context(&context);
        return false;
    }
    v->codec = context;
    v->how = type != NULL ? type : "software";
    return true;
}

// Does this decoder really work? The graphics card may refuse the video (a format it can't do) only once it
// gets the first pictures, so decode until one comes out. Then go back to the start of the file.
static bool decoder_works(Video *v)
{
    AVPacket *packet = av_packet_alloc();
    AVFrame *frame = av_frame_alloc();
    bool ok = false;
    if (packet != NULL && frame != NULL) {
        for (int tries = 0; tries < 300 && !ok; tries++) {
            if (av_read_frame(v->format, packet) < 0)
                break;
            if (packet->stream_index == v->stream) {
                if (avcodec_send_packet(v->codec, packet) >= 0 && avcodec_receive_frame(v->codec, frame) == 0)
                    ok = true;
            }
            av_packet_unref(packet);
        }
    }
    av_packet_free(&packet);
    av_frame_free(&frame);
    av_seek_frame(v->format, v->stream, 0, AVSEEK_FLAG_BACKWARD);
    avcodec_flush_buffers(v->codec);
    return ok;
}

// Try the graphics card first (VAAPI for Intel and AMD, CUDA or VDPAU for NVIDIA), then the processor
static bool choose_decoder(Video *v, const AVCodec *decoder)
{
    const char *wanted = config.video_decoder;                  // NULL or "auto": try everything
    static const char *const cards[] = { "vaapi", "cuda", "vdpau" };
    bool software_only = wanted != NULL && !strcmp(wanted, "software");
    if (!software_only) {
        for (size_t i = 0; i < sizeof(cards) / sizeof(cards[0]); i++) {
            if (wanted != NULL && strcmp(wanted, "auto") != 0 && strcmp(wanted, cards[i]) != 0)
                continue;
            if (!open_decoder(v, decoder, cards[i]))
                continue;
            if (decoder_works(v))
                return true;
            log_debug("The wallpaper video can't be decoded with %s, trying the next way", cards[i]);
            avcodec_free_context(&v->codec);
        }
        if (wanted != NULL && strcmp(wanted, "auto") != 0)
            log_error("VideoDecoder=%s did not work for this video, using the processor instead", wanted);
    }
    return open_decoder(v, decoder, NULL);
}

bool video_start(const char *path)
{
    if (video != NULL)
        return true;
    Video *v = calloc(1, sizeof(Video));
    if (v == NULL)
        return false;
    v->stream = -1;
    if (avformat_open_input(&v->format, path, NULL, NULL) < 0) {
        log_error("Could not open the wallpaper video '%s'", path);
        goto fail;
    }
    if (avformat_find_stream_info(v->format, NULL) < 0) {
        log_error("Could not read the wallpaper video '%s'", path);
        goto fail;
    }
    const AVCodec *decoder = NULL;
    v->stream = av_find_best_stream(v->format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
    if (v->stream < 0 || decoder == NULL) {
        log_error("'%s' has no video that can be played", path);
        goto fail;
    }
    for (unsigned int i = 0; i < v->format->nb_streams; i++)    // the sound track (and anything else) is not needed
        if ((int) i != v->stream)
            v->format->streams[i]->discard = AVDISCARD_ALL;
    AVStream *stream = v->format->streams[v->stream];
    v->time_base = stream->time_base;
    if (!choose_decoder(v, decoder)) {
        log_error("Could not open the video decoder for '%s'", path);
        goto fail;
    }
    double fps = stream->avg_frame_rate.num > 0 && stream->avg_frame_rate.den > 0 ? av_q2d(stream->avg_frame_rate) : 25.0;
    if (fps < 1.0 || fps > 240.0)
        fps = 25.0;
    v->frame_ms = 1000.0 / fps;

    // The picture is made no bigger than the screen needs (a 4K video on a 1080p screen is shrunk first)
    int vw = stream->codecpar->width;
    int vh = stream->codecpar->height;
    if (vw < 2 || vh < 2) {
        log_error("The wallpaper video has no size");
        goto fail;
    }
    double shrink_x = (double) geo.screen_width / (double) vw;
    double shrink_y = (double) geo.screen_height / (double) vh;
    double shrink = shrink_x > shrink_y ? shrink_x : shrink_y;  // the screen is filled in both directions
    if (shrink > 1.0)
        shrink = 1.0;
    v->width = ((int) ((double) vw * shrink + 0.5) + 1) & ~1;
    v->height = ((int) ((double) vh * shrink + 0.5) + 1) & ~1;
    v->pitch[0] = v->width;
    v->pitch[1] = v->pitch[2] = v->width / 2;
    for (int i = 0; i < 3; i++) {
        size_t size = (size_t) v->pitch[i] * (size_t) (i == 0 ? v->height : v->height / 2);
        v->work[i] = calloc(size, 1);
        v->ready[i] = calloc(size, 1);
        if (v->work[i] == NULL || v->ready[i] == NULL)
            goto fail;
        if (i > 0)
            memset(v->work[i], 128, size), memset(v->ready[i], 128, size);     // grey, not green, before the first frame
    }
    v->texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, v->width, v->height);
    if (v->texture == NULL) {
        log_error("Could not create the video texture\n%s", SDL_GetError());
        goto fail;
    }
    SDL_SetTextureScaleMode(v->texture, SDL_ScaleModeLinear);
#if SDL_VERSION_ATLEAST(2, 0, 8)
    SDL_SetYUVConversionMode(SDL_YUV_CONVERSION_AUTOMATIC);
#endif
    v->lock = SDL_CreateMutex();
    if (v->lock == NULL)
        goto fail;
    v->thread = SDL_CreateThread(decode_thread, "wallpaper-video", v);
    if (v->thread == NULL) {
        log_error("Could not start the video thread\n%s", SDL_GetError());
        goto fail;
    }
    video = v;
    log_debug("Wallpaper video: %ix%i shown at %ix%i, %.1f frames per second, decoded by: %s", vw, vh, v->width, v->height, fps, v->how);
    return true;

fail:
    if (v->texture != NULL)
        SDL_DestroyTexture(v->texture);
    if (v->lock != NULL)
        SDL_DestroyMutex(v->lock);
    free_planes(v);
    if (v->codec != NULL)
        avcodec_free_context(&v->codec);
    if (v->format != NULL)
        avformat_close_input(&v->format);
    free(v);
    return false;
}

SDL_Texture *video_frame(int *width, int *height)
{
    if (video == NULL)
        return NULL;
    SDL_LockMutex(video->lock);
    if (video->fresh) {
        SDL_UpdateYUVTexture(video->texture, NULL,
            video->ready[0], video->pitch[0],
            video->ready[1], video->pitch[1],
            video->ready[2], video->pitch[2]);
        video->fresh = false;
    }
    SDL_UnlockMutex(video->lock);
    if (width != NULL)
        *width = video->width;
    if (height != NULL)
        *height = video->height;
    return video->texture;
}

void video_pause(void)
{
    if (video != NULL)
        video->paused = true;
}

void video_resume(void)
{
    if (video != NULL)
        video->paused = false;
}

void video_stop(void)
{
    if (video == NULL)
        return;
    video->quit = true;
    SDL_WaitThread(video->thread, NULL);
    SDL_DestroyMutex(video->lock);
    if (video->texture != NULL)
        SDL_DestroyTexture(video->texture);
    if (video->scaler != NULL)
        sws_freeContext(video->scaler);
    free_planes(video);
    avcodec_free_context(&video->codec);
    avformat_close_input(&video->format);
    free(video);
    video = NULL;
}

#else

bool video_start(const char *path)
{
    (void) path;
    log_error("This build has no ffmpeg, so the wallpaper video can't play. Install ffmpeg and build again.");
    return false;
}
SDL_Texture *video_frame(int *width, int *height) { (void) width; (void) height; return NULL; }
void video_pause(void) {}
void video_resume(void) {}
void video_stop(void) {}

#endif

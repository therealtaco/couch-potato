// Wallpaper for the row layout: a full screen picture (optionally blurred)
// with a dark gradient over the bottom, like Plasma Bigscreen.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <SDL.h>
#include <SDL_ttf.h>
#include "launcher.h"
#include <launcher_config.h>
#include "image.h"
#include "util.h"
#include "debug.h"
#include "wallpaper.h"
#include "video.h"

extern Config config;
extern Geometry geo;
extern SDL_Renderer *renderer;
extern SDL_Texture *background_texture;

#define GRADIENT_ROWS 256   // the gradient is a 1x256 texture stretched over the screen
#define STRIP_SIZE    2048  // the gradient background is a strip of this many pixels stretched over the screen
#define FADE_MS       1500  // slideshow: how long one picture takes to fade into the next

static bool active = false;
typedef struct {
    SDL_Texture *texture;               // the picture (already blurred if Blur is set), NULL if there is none
    SDL_Rect src;                       // which part of it to show
    bool use_src;
    bool owned;                         // true if this file made the texture and has to destroy it
} Picture;

static Picture current;                 // the wallpaper
static Picture incoming;                // slideshow: the next picture, fading in over the current one
static bool fading = false;
static Uint32 fade_started = 0;
static Uint32 shown_since = 0;          // slideshow: when the current picture was fully on screen
static char **files = NULL;             // slideshow: the pictures found in the folder, in name order
static bool *bad = NULL;                // slideshow: pictures that could not be loaded
static int num_files = 0;
static int file_index = -1;             // slideshow: which file is on screen now
static bool slideshow = false;
static SDL_Texture *gradient = NULL;    // the dark gradient, NULL if there is no dimming
static bool solid = false;              // Type=Color
static SDL_Texture *strip = NULL;       // Type=Gradient: a 1-pixel-thick strip of the colors
static bool video_mode = false;         // Type=Video: the picture is the newest frame of the video

bool wallpaper_enabled(void)
{
    return active;
}

// Work out which part of an iw x ih picture fills the screen without stretching it
// ("cover": scale until the screen is full, then crop the overflow evenly on both sides)
static SDL_Rect cover_rect(int iw, int ih, int sw, int sh)
{
    float scale_x = (float) sw / (float) iw;
    float scale_y = (float) sh / (float) ih;
    float scale = scale_x > scale_y ? scale_x : scale_y;
    int w = (int) ((float) sw / scale + 0.5F);
    int h = (int) ((float) sh / scale + 0.5F);
    if (w > iw)
        w = iw;
    if (h > ih)
        h = ih;
    return (SDL_Rect) { (iw - w) / 2, (ih - h) / 2, w, h };
}

// Blur by shrinking the picture and letting the GPU stretch it back up smoothly.
// Each blur step halves the resolution once more. Returns NULL if it can't be done.
static SDL_Texture *blur_picture(SDL_Texture *source, const SDL_Rect *source_rect, int blur)
{
    if (!SDL_RenderTargetSupported(renderer)) {
        log_error("This renderer can't draw to textures, so the wallpaper Blur setting is ignored");
        return NULL;
    }
    SDL_Texture *current = source;
    const SDL_Rect *current_rect = source_rect;
    int w = geo.screen_width;
    int h = geo.screen_height;
    for (int step = 0; step <= blur; step++) {
        w = w / 2 > 1 ? w / 2 : 1;
        h = h / 2 > 1 ? h / 2 : 1;
        SDL_Texture *target = SDL_CreateTexture(renderer,
                                  SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_TARGET,
                                  w,
                                  h
                              );
        if (target == NULL) {
            log_error("Could not create the wallpaper blur texture\n%s", SDL_GetError());
            if (current != source)
                SDL_DestroyTexture(current);
            set_draw_color();
            return NULL;
        }
        SDL_SetTextureScaleMode(target, SDL_ScaleModeLinear);
        SDL_SetRenderTarget(renderer, target);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0xFF);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, current, current_rect, NULL);
        SDL_SetRenderTarget(renderer, NULL);
        if (current != source)
            SDL_DestroyTexture(current);
        current = target;
        current_rect = NULL;
    }
    set_draw_color();
    return current;
}

// The darkness (0 to 1) at a height y (0 = top of the screen, 1 = bottom)
static float dim_at(float y)
{
    float start = config.wallpaper_gradient_start;
    float end = config.wallpaper_gradient_end;
    if (end <= start)
        end = start + 0.001F;
    float t = (y - start) / (end - start);
    if (t < 0.0F)
        t = 0.0F;
    if (t > 1.0F)
        t = 1.0F;
    t = t * t * (3.0F - 2.0F * t);   // smooth start and finish
    return config.wallpaper_dim_top + (config.wallpaper_dim_bottom - config.wallpaper_dim_top) * t;
}

static SDL_Texture *make_gradient(void)
{
    if (config.wallpaper_dim_top <= 0.0F && config.wallpaper_dim_bottom <= 0.0F)
        return NULL;
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, 1, GRADIENT_ROWS, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == NULL)
        return NULL;
    for (int row = 0; row < GRADIENT_ROWS; row++) {
        float y = ((float) row + 0.5F) / (float) GRADIENT_ROWS;
        Uint8 alpha = (Uint8) (dim_at(y) * 255.0F + 0.5F);
        Uint32 pixel = SDL_MapRGBA(surface->format,
                           config.wallpaper_dim_color.r,
                           config.wallpaper_dim_color.g,
                           config.wallpaper_dim_color.b,
                           alpha
                       );
        *(Uint32 *) ((Uint8 *) surface->pixels + row * surface->pitch) = pixel;
    }
    SDL_Texture *texture = load_texture(surface);   // also frees the surface
    if (texture != NULL)
        SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    return texture;
}

float wallpaper_gradient_mix(float p, int center, bool horizontal)
{
    // The middle of the gradient, from the first color's edge (left or top). In a vertical gradient the
    // percent is counted from the bottom, so 100 is the top of the screen.
    float middle = (float) center / 100.0F;
    if (!horizontal)
        middle = 1.0F - middle;
    float m;
    if (p <= middle)
        m = middle > 0.0F ? 0.5F * p / middle : 0.5F;
    else
        m = middle < 1.0F ? 0.5F + 0.5F * (p - middle) / (1.0F - middle) : 0.5F;
    if (m < 0.0F)
        m = 0.0F;
    if (m > 1.0F)
        m = 1.0F;
    return m;
}

static SDL_Texture *make_strip(void)
{
    bool horizontal = config.wallpaper_gradient_horizontal;
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, horizontal ? STRIP_SIZE : 1, horizontal ? 1 : STRIP_SIZE, 32, SDL_PIXELFORMAT_ARGB8888);
    if (surface == NULL)
        return NULL;
    SDL_Color a = config.wallpaper_color1;
    SDL_Color b = config.wallpaper_color2;
    for (int i = 0; i < STRIP_SIZE; i++) {
        float m = wallpaper_gradient_mix(((float) i + 0.5F) / (float) STRIP_SIZE, config.wallpaper_gradient_center, horizontal);
        Uint8 r = (Uint8) ((float) a.r + ((float) b.r - (float) a.r) * m + 0.5F);
        Uint8 g = (Uint8) ((float) a.g + ((float) b.g - (float) a.g) * m + 0.5F);
        Uint8 bl = (Uint8) ((float) a.b + ((float) b.b - (float) a.b) * m + 0.5F);
        Uint32 pixel = SDL_MapRGBA(surface->format, r, g, bl, 0xFF);
        Uint8 *where = (Uint8 *) surface->pixels + (horizontal ? i * 4 : i * surface->pitch);
        *(Uint32 *) where = pixel;
    }
    SDL_Texture *texture = load_texture(surface);   // also frees the surface
    if (texture != NULL)
        SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    return texture;
}

// Turn a loaded texture into something that fills the screen: cropped to fit, and blurred if Blur is set.
// owned: the texture was made for this picture (so it is destroyed when the picture goes away)
static bool make_picture(SDL_Texture *source, bool owned, Picture *out)
{
    int iw = 0;
    int ih = 0;
    SDL_QueryTexture(source, NULL, NULL, &iw, &ih);
    if (iw <= 0 || ih <= 0)
        return false;
    out->texture = source;
    out->src = cover_rect(iw, ih, geo.screen_width, geo.screen_height);
    out->use_src = true;
    out->owned = owned;
    if (config.wallpaper_blur > 0) {
        SDL_Texture *blurred = blur_picture(source, &out->src, config.wallpaper_blur);
        if (blurred != NULL) {
            if (owned)
                SDL_DestroyTexture(source);     // only the blurred copy is needed
            out->texture = blurred;
            out->use_src = false;
            out->owned = true;
        }
    }
    return true;
}

static void free_picture(Picture *picture)
{
    if (picture->texture != NULL && picture->owned)
        SDL_DestroyTexture(picture->texture);
    *picture = (Picture) { NULL, { 0, 0, 0, 0 }, false, false };
}

// ---- the slideshow ----

static bool is_picture_file(const char *name)
{
    static const char *const endings[] = { ".jpg", ".jpeg", ".png", ".webp", ".bmp" };
    size_t length = strlen(name);
    for (size_t i = 0; i < sizeof(endings) / sizeof(endings[0]); i++) {
        size_t end = strlen(endings[i]);
        if (length > end && !strcasecmp(name + length - end, endings[i]))
            return true;
    }
    return false;
}

static int compare_names(const void *a, const void *b)
{
    return strcasecmp(*(char *const *) a, *(char *const *) b);
}

// The folder with the slideshow pictures: SlideshowFolder= in the config, or wallpapers/slideshow next to config.ini
static void slideshow_folder(char *out, size_t size)
{
    if (config.wallpaper_slideshow_dir != NULL) {
        snprintf(out, size, "%s", config.wallpaper_slideshow_dir);
        return;
    }
    const char *config_path = get_config_file_path();
    const char *slash = config_path != NULL ? strrchr(config_path, '/') : NULL;
    if (slash != NULL)
        snprintf(out, size, "%.*s/wallpapers/slideshow", (int) (slash - config_path), config_path);
    else
        snprintf(out, size, "wallpapers/slideshow");
}

static void free_files(void)
{
    for (int i = 0; i < num_files; i++)
        free(files[i]);
    free(files);
    free(bad);
    files = NULL;
    bad = NULL;
    num_files = 0;
}

// Make a list of the pictures in the folder (full paths, sorted by name)
static void scan_folder(const char *folder)
{
    free_files();
    DIR *dir = opendir(folder);
    if (dir == NULL)
        return;
    struct dirent *item;
    while ((item = readdir(dir)) != NULL) {
        if (item->d_name[0] == '.' || !is_picture_file(item->d_name))
            continue;
        char *path = NULL;
        sprintf_alloc(&path, "%s/%s", folder, item->d_name);
        if (path == NULL)
            continue;
        char **grown = realloc(files, (size_t) (num_files + 1) * sizeof(char *));
        if (grown == NULL) {
            free(path);
            continue;
        }
        files = grown;
        files[num_files++] = path;
    }
    closedir(dir);
    if (num_files > 1)
        qsort(files, (size_t) num_files, sizeof(char *), compare_names);
    bad = calloc((size_t) (num_files > 0 ? num_files : 1), sizeof(bool));
}

// Load the next picture that can be loaded, starting after file `from`. Returns its index, or -1 if there is none.
static int load_next(int from, Picture *out)
{
    for (int step = 1; step <= num_files; step++) {
        int i = (from + step) % num_files;
        if (bad[i])
            continue;
        SDL_Texture *texture = load_texture_from_file(files[i]);
        if (texture != NULL && make_picture(texture, true, out))
            return i;
        if (texture != NULL)
            SDL_DestroyTexture(texture);
        log_error("Could not load the slideshow picture '%s'", files[i]);
        bad[i] = true;
    }
    return -1;
}

// Called every frame: when the time is up, fade in the next picture
static void update_slideshow(Uint32 now)
{
    if (fading) {
        if (now - fade_started >= FADE_MS) {
            free_picture(&current);
            current = incoming;
            incoming = (Picture) { NULL, { 0, 0, 0, 0 }, false, false };
            fading = false;
            shown_since = now;
        }
        return;
    }
    if (now - shown_since < (Uint32) config.wallpaper_slideshow_seconds * 1000U)
        return;
    int next = load_next(file_index, &incoming);
    if (next < 0 || next == file_index) {               // nothing else to show: stay on this picture
        free_picture(&incoming);
        shown_since = now;
        return;
    }
    SDL_SetTextureBlendMode(incoming.texture, SDL_BLENDMODE_BLEND);
    file_index = next;
    fading = true;
    fade_started = now;
}

static bool init_slideshow(void)
{
    char folder[1024];
    slideshow_folder(folder, sizeof(folder));
    scan_folder(folder);
    if (num_files == 0) {
        log_error("There are no pictures in the slideshow folder '%s'. Put .jpg, .png, .webp or .bmp pictures there.", folder);
        free_files();
        return false;
    }
    file_index = load_next(-1 + num_files, &current);    // starts with the first file that works
    if (file_index < 0) {
        free_files();
        return false;
    }
    slideshow = true;
    shown_since = SDL_GetTicks();
    log_debug("Wallpaper slideshow: %i pictures in '%s', %i seconds each", num_files, folder, config.wallpaper_slideshow_seconds);
    return true;
}

void wallpaper_init(void)
{
    // A plain color or a gradient instead of a picture (the dimming below is for pictures only)
    if (config.wallpaper_type == WALLPAPER_COLOR) {
        solid = true;
        active = true;
        return;
    }
    if (config.wallpaper_type == WALLPAPER_GRADIENT) {
        strip = make_strip();
        if (strip == NULL)
            log_error("Could not make the gradient background");
        else
            active = true;
        return;
    }
    if (config.wallpaper_type == WALLPAPER_SLIDESHOW) {
        if (!init_slideshow())
            return;                                     // the plain background stays
        gradient = make_gradient();
        active = true;
        return;
    }

    if (config.wallpaper_type == WALLPAPER_VIDEO) {
        if (config.wallpaper_video == NULL)
            log_error("[Wallpaper] Type=Video needs a Video= line with the file. Using a picture instead.");
        else if (video_start(config.wallpaper_video)) {
            video_mode = true;
            gradient = make_gradient();
            active = true;
            return;
        }
        else
            log_error("The wallpaper video did not start. Using a picture instead.");
    }

    // The picture comes from Image= in [Wallpaper]. If that isn't set (or can't be loaded),
    // fall back to the older Mode=Image setting in [Background].
    SDL_Texture *source = NULL;
    bool owned = false;
    if (config.wallpaper_image != NULL) {
        source = load_texture_from_file(config.wallpaper_image);
        owned = source != NULL;
        if (source == NULL)
            log_error("Could not load the wallpaper '%s'", config.wallpaper_image);
    }
    if (source == NULL && config.background_mode == BACKGROUND_IMAGE)
        source = background_texture;
    if (source == NULL)
        return;
    if (!make_picture(source, owned, &current))
        return;
    gradient = make_gradient();
    active = true;
    log_debug("Wallpaper: blur %i, dim %.0f%% at the top to %.0f%% at the bottom",
        config.wallpaper_blur,
        (double) (config.wallpaper_dim_top * 100.0F), (double) (config.wallpaper_dim_bottom * 100.0F));
}

void wallpaper_draw(void)
{
    if (!active)
        return;
    if (solid) {
        SDL_SetRenderDrawColor(renderer, config.wallpaper_color.r, config.wallpaper_color.g, config.wallpaper_color.b, 0xFF);
        SDL_RenderFillRect(renderer, NULL);
        set_draw_color();
        return;
    }
    if (strip != NULL) {
        SDL_RenderCopy(renderer, strip, NULL, NULL);
        return;
    }
    if (video_mode) {
        int vw = 0;
        int vh = 0;
        SDL_Texture *frame = video_frame(&vw, &vh);
        if (frame != NULL) {
            SDL_Rect src = cover_rect(vw, vh, geo.screen_width, geo.screen_height);
            SDL_RenderCopy(renderer, frame, &src, NULL);
        }
        if (gradient != NULL)
            SDL_RenderCopy(renderer, gradient, NULL, NULL);
        return;
    }
    Uint32 now = SDL_GetTicks();
    if (slideshow)
        update_slideshow(now);
    SDL_RenderCopy(renderer, current.texture, current.use_src ? &current.src : NULL, NULL);
    if (fading && incoming.texture != NULL) {
        Uint32 passed = now - fade_started;
        SDL_SetTextureAlphaMod(incoming.texture, (Uint8) (passed >= FADE_MS ? 255 : passed * 255 / FADE_MS));
        SDL_RenderCopy(renderer, incoming.texture, incoming.use_src ? &incoming.src : NULL, NULL);
    }
    if (gradient != NULL)
        SDL_RenderCopy(renderer, gradient, NULL, NULL);
}

void wallpaper_refresh_dim(void)
{
    if (!active || solid || strip != NULL)          // a plain color or a gradient has no dimming
        return;
    if (gradient != NULL) {
        SDL_DestroyTexture(gradient);
        gradient = NULL;
    }
    gradient = make_gradient();
}

void wallpaper_pause(void)
{
    if (video_mode)
        video_pause();
}

void wallpaper_resume(void)
{
    if (video_mode)
        video_resume();
}

void wallpaper_stop(void)
{
    if (video_mode) {
        video_stop();
        video_mode = false;
    }
}

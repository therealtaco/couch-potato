#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <SDL.h>
#include <launcher_config.h>
#include "launcher.h"
#include "util.h"
#include "debug.h"
#include "sound.h"

extern Config config;

// Every sound is played at this format, so one audio device serves them all. Sound files in another
// format (mono, 44100 Hz, 8-bit...) are converted when the launcher starts.
#define SOUND_FREQ     48000
#define SOUND_CHANNELS 2

enum { SND_NAVIGATE, SND_SELECT, SND_BACK, SND_ERROR, SND_MENU_OPEN, SND_MENU_CLOSE, SND_LAUNCH, SND_COUNT };

typedef struct {
    const char *name;               // the standard file name (navigate -> navigate.wav)
    char **custom;                  // the config.ini line: NULL = no sound, "default" = the standard one, otherwise your own file
    Uint8 *data;                    // the sound, already at the right volume
    Uint32 len;
} Sound;

static Sound sounds[SND_COUNT] = {
    { "navigate", &config.navigate_sound, NULL, 0 },
    { "select",   &config.select_sound,   NULL, 0 },
    { "back",     &config.back_sound,     NULL, 0 },
    { "error",    &config.error_sound,    NULL, 0 },
    { "menu",     &config.menu_open_sound,  NULL, 0 },      // opening and closing the menu on the left have separate lines in config.ini
    { "menu",     &config.menu_close_sound, NULL, 0 },      // but the same standard sound (menu.wav)
    { "launch",   &config.launch_sound,     NULL, 0 },      // starting an app: no standard file (there is no launch.wav), only one of your own
};

static SDL_AudioDeviceID device = 0;
static bool audio_started = false;

// Make the sound quieter (percent below 100). The sounds are always 16-bit by now.
static void apply_volume(Uint8 *data, Uint32 len, int percent)
{
    if (percent >= 100)
        return;
    Sint16 *s = (Sint16 *) (void *) data;
    for (Uint32 i = 0; i < len / 2; i++)
        s[i] = (Sint16) ((int) s[i] * percent / 100);
}

// The first sound file that exists: your own (config.ini), your sounds folder (~/.config/<name>/sounds),
// the one next to the program, the installed one
static bool find_sound_file(const Sound *snd, char *out, size_t size)
{
    char list[4][1024];
    int count = 0;
    bool own = *snd->custom != NULL && strcmp(*snd->custom, "default") != 0;
    if (own)
        snprintf(list[count++], sizeof(list[0]), "%s", *snd->custom);
    const char *home = getenv("HOME");
    if (home != NULL && home[0] != '\0')
        snprintf(list[count++], sizeof(list[0]), "%s/.config/%s/sounds/%s.wav", home, EXECUTABLE_TITLE, snd->name);
    if (config.exe_path != NULL && config.exe_path[0] != '\0')
        snprintf(list[count++], sizeof(list[0]), "%s/assets/sounds/%s.wav", config.exe_path, snd->name);
#ifdef __unix__
    snprintf(list[count++], sizeof(list[0]), "%ssounds/%s.wav", PATH_ASSETS_SYSTEM, snd->name);
#endif
    for (int i = 0; i < count; i++) {
        FILE *f = fopen(list[i], "rb");
        if (f != NULL) {
            fclose(f);
            snprintf(out, size, "%s", list[i]);
            return true;
        }
        if (i == 0 && own)
            log_error("Sound file '%s' not found, using the standard one", list[i]);
    }
    return false;
}

// Load one .wav, convert it to the common format and set its volume
static bool load_sound(Sound *snd, const char *path)
{
    SDL_AudioSpec spec;
    Uint8 *wav = NULL;
    Uint32 wav_len = 0;
    if (SDL_LoadWAV(path, &spec, &wav, &wav_len) == NULL) {
        log_error("Could not load sound %s: %s", path, SDL_GetError());
        return false;
    }
    SDL_AudioCVT cvt;
    int need = SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_S16SYS, SOUND_CHANNELS, SOUND_FREQ);
    if (need < 0) {
        log_error("Cannot convert sound %s: %s", path, SDL_GetError());
        SDL_FreeWAV(wav);
        return false;
    }
    size_t room = (size_t) wav_len * (need > 0 ? (size_t) cvt.len_mult : 1);
    Uint8 *buf = SDL_malloc(room > 0 ? room : 1);
    if (buf == NULL) {
        SDL_FreeWAV(wav);
        return false;
    }
    memcpy(buf, wav, wav_len);
    SDL_FreeWAV(wav);
    Uint32 len = wav_len;
    if (need > 0) {
        cvt.buf = buf;
        cvt.len = (int) wav_len;
        if (SDL_ConvertAudio(&cvt) < 0) {
            log_error("Cannot convert sound %s: %s", path, SDL_GetError());
            SDL_free(buf);
            return false;
        }
        len = (Uint32) cvt.len_cvt;
    }
    apply_volume(buf, len, config.sound_volume_pct);
    snd->data = buf;
    snd->len = len;
    return true;
}

void sound_init(void)
{
    if (!config.sound_enabled || config.sound_volume_pct <= 0)
        return;
    if (config.navigate_sound == NULL && config.select_sound == NULL && config.back_sound == NULL && config.error_sound == NULL &&
        config.menu_open_sound == NULL && config.menu_close_sound == NULL && config.launch_sound == NULL)
        return;                                                 // every sound is off: no need to touch the audio at all
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
        log_debug("No audio for sounds: %s", SDL_GetError());
        return;
    }
    audio_started = true;
    for (int i = 0; i < SND_COUNT; i++) {
        char path[1024];
        if (*sounds[i].custom == NULL)                          // no line in config.ini: this sound is switched off
            continue;
        if (!find_sound_file(&sounds[i], path, sizeof(path))) {
            log_error("Could not find %s.wav, that sound stays silent", sounds[i].name);
            continue;
        }
        load_sound(&sounds[i], path);
    }
    SDL_AudioSpec spec;
    SDL_zero(spec);
    spec.freq = SOUND_FREQ;
    spec.format = AUDIO_S16SYS;
    spec.channels = SOUND_CHANNELS;
    spec.samples = 1024;
    device = SDL_OpenAudioDevice(NULL, 0, &spec, NULL, 0);      // SDL converts to whatever the sound card wants
    if (device == 0) {
        log_error("Could not open the audio device for sounds: %s", SDL_GetError());
        return;
    }
    SDL_PauseAudioDevice(device, 0);
}

static void play(int which)
{
    if (device == 0 || sounds[which].data == NULL)
        return;
    SDL_ClearQueuedAudio(device);                               // a quick second press starts the sound again
    SDL_QueueAudio(device, sounds[which].data, sounds[which].len);
}

void sound_navigate(void) { play(SND_NAVIGATE); }
void sound_select(void)   { play(SND_SELECT); }
void sound_back(void)     { play(SND_BACK); }
void sound_error(void)    { play(SND_ERROR); }
void sound_menu_open(void)  { play(SND_MENU_OPEN); }
void sound_menu_close(void) { play(SND_MENU_CLOSE); }
void sound_launch(void)     { play(SND_LAUNCH); }
bool sound_launch_on(void)  { return device != 0 && sounds[SND_LAUNCH].data != NULL; }

void sound_free(void)
{
    if (device != 0) {
        SDL_CloseAudioDevice(device);
        device = 0;
    }
    for (int i = 0; i < SND_COUNT; i++) {
        if (sounds[i].data != NULL) {
            SDL_free(sounds[i].data);
            sounds[i].data = NULL;
        }
    }
    if (audio_started) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        audio_started = false;
    }
}

void sound_reload(void)
{
    sound_free();
    sound_init();
}

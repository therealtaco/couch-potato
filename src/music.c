#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <SDL.h>
#include "launcher.h"
#include "debug.h"
#include "music.h"

extern Config config;

#ifdef HAVE_SDL_MIXER
#include <SDL_mixer.h>

static Mix_Music *track = NULL;
static bool mixer_open = false;

void music_init(void)
{
    if (!config.sound_enabled || config.music_file == NULL || mixer_open)
        return;
    FILE *f = fopen(config.music_file, "rb");
    if (f == NULL) {
        log_error("Music file '%s' not found, there will be no background music", config.music_file);
        return;
    }
    fclose(f);
    Mix_Init(MIX_INIT_MP3 | MIX_INIT_OGG | MIX_INIT_FLAC);      // the ones that can't be loaded are reported below
    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) < 0) {
        log_error("Could not start the audio for the background music: %s", Mix_GetError());
        return;
    }
    mixer_open = true;
    track = Mix_LoadMUS(config.music_file);
    if (track == NULL) {
        log_error("Could not load the music '%s': %s", config.music_file, Mix_GetError());
        return;
    }
    Mix_VolumeMusic(config.music_volume_pct * MIX_MAX_VOLUME / 100);
    if (Mix_PlayMusic(track, -1) < 0)                           // -1: again and again, for ever
        log_error("Could not play the music: %s", Mix_GetError());
}

void music_pause(void)
{
    if (track != NULL)
        Mix_PauseMusic();
}

void music_resume(void)
{
    if (track != NULL)
        Mix_ResumeMusic();
}

void music_free(void)
{
    if (track != NULL) {
        Mix_HaltMusic();
        Mix_FreeMusic(track);
        track = NULL;
    }
    if (mixer_open) {
        Mix_CloseAudio();
        mixer_open = false;
    }
    Mix_Quit();
}

#else

void music_init(void)
{
    if (config.music_file != NULL)
        log_error("MusicFile is set, but this build has no SDL2_mixer: there will be no background music");
}
void music_pause(void) {}
void music_resume(void) {}
void music_free(void) {}

#endif

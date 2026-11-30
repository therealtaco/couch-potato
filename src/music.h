// Background music: one track (mp3, ogg, flac or wav) that plays from the start and begins again when it ends.
// It needs the SDL2_mixer library. Without it, or without a MusicFile line in config.ini, there is no music.
#ifndef MUSIC_H
#define MUSIC_H

void music_init(void);      // after SDL_Init: starts the track from [Sound] MusicFile (if there is one)
void music_pause(void);     // while another program is on screen
void music_resume(void);
void music_free(void);

#endif

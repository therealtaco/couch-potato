// Sounds: a click while you move around the menus, and different ones for Enter, going back and errors. Uses SDL's own audio (no extra library).
// If there is no sound card or no sound file, the launcher simply stays quiet.
#ifndef SOUND_H
#define SOUND_H

#include <stdbool.h>

void sound_init(void);          // after SDL_Init: loads the sound and opens the audio device
void sound_navigate(void);      // moving around (starts over if it is still playing)
void sound_select(void);        // Enter on something
void sound_back(void);          // going back or closing
void sound_menu_open(void);     // the menu on the left slides in
void sound_menu_close(void);    // ... and out
void sound_launch(void);        // an app is started
bool sound_launch_on(void);     // true if there is a launch sound to play
void sound_error(void);         // something went wrong (a program that would not start, a failed connection)
void sound_free(void);
void sound_reload(void);        // after the sound settings changed (volume, which sounds are on): loads everything again

#endif

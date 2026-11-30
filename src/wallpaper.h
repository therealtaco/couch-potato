// Wallpaper for the row layout: a full screen picture (optionally blurred)
// with a dark gradient over the bottom, like Plasma Bigscreen.
// Include this header after launcher.h.
#ifndef WALLPAPER_H
#define WALLPAPER_H

#include <stdbool.h>

bool wallpaper_enabled(void);
void wallpaper_init(void);
void wallpaper_draw(void);
void wallpaper_refresh_dim(void);   // the dimming settings changed: make the dark gradient again
void wallpaper_pause(void);      // a video wallpaper stops decoding while another program is on screen
void wallpaper_resume(void);
void wallpaper_stop(void);       // before SDL_Quit
// How much of the second gradient color there is (0 to 1) at a place on the screen. p is how far along the
// screen you are: from the left edge (horizontal) or from the top edge (vertical), 0 to 1.
// center is where the middle of the gradient is, as a percent: from the left edge (horizontal) or the bottom edge (vertical).
float wallpaper_gradient_mix(float p, int center, bool horizontal);

#endif

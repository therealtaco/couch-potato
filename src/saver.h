// The clock screensaver: a big clock that drifts slowly around a black screen (so nothing burns in).
// Include this header after launcher.h.
#ifndef SAVER_H
#define SAVER_H

#include <stdbool.h>
#include <SDL.h>

// Where the clock is, for a given time in milliseconds. range_x and range_y are how far it may travel.
void saver_position(Uint32 ms, int range_x, int range_y, int *x, int *y);
// Draw the clock; alpha (0 to 255) fades it in
void saver_clock_draw(Uint8 alpha, Uint32 ms);
void saver_free(void);

#endif

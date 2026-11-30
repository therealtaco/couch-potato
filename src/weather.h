// The weather widget: an icon and the temperature, under the header icons.
// Include this header after launcher.h.
#ifndef WEATHER_H
#define WEATHER_H

#include <stdbool.h>

void weather_init(void);                // starts looking up the weather (in the background)
void weather_free(void);
void weather_draw(void);
void weather_apply_settings(void);      // the unit, side or on/off changed: redraw
void weather_set_top(int y);            // the y position of the widget's top edge
int weather_height(void);               // how tall it is (0 when it is turned off)
bool weather_enabled(void);
bool weather_on_right(void);

#endif

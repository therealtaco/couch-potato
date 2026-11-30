// Header: clock, date and a row of icon buttons at the top of the screen.
// Include this header after launcher.h.
#ifndef HEADER_H
#define HEADER_H

#include <stdbool.h>
#include <stddef.h>

bool header_enabled(void);
void header_init(void);
void header_draw(void);
int header_bottom(void);
const char *header_buttons_text(void);    // the shown buttons as a comma separated list ("search,apps,...")
int header_weather_gap(void);    // the extra room under the weather widget before a page title: [Weather] Spacing (0 if there is no widget)
bool header_has_focus(void);
bool header_set_focus(bool focus);
void header_move(int dx);
bool header_at_left(void);              // the focus is on the first button
const char *header_current_cmd(void);
void header_clock_strings(char *time_out, size_t time_size, char *date_out, size_t date_size);   // the time and date now, as the header shows them
void header_place_weather(void);                                   // work out where the weather widget goes (call again when its side changes)
void header_apply_formats(void);                                   // re-read the time and date formats from the config
void header_date_example(DateFormat df, char *out, size_t size);   // today's date in that format, for examples

#endif

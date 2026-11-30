// Panels: small pop-up lists in the middle of the screen (power menu, volume, and later network...)
// Include this header after launcher.h.
#ifndef PANEL_H
#define PANEL_H

#include <stdbool.h>

bool panel_open(const char *name);      // returns false if there is no panel with that name
bool panel_active(void);
void panel_close(void);
void panel_move(int dy);                // Up/Down: change the selected item
void panel_adjust(int dx);              // Left/Right: change the value of a slider item
const char *panel_activate(void);       // Enter: returns a command to run (or NULL); closes the panel if the item says so
void panel_draw(void);

#endif

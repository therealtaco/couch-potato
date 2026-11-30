// The settings page: categories on the left (audio, bluetooth, wallpaper, network, clock, language, colors), their settings on the right.
// Include this header after launcher.h.
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>

void settings_startup(void);            // apply the saved time zone (call once, after the config is read)
bool settings_open(int item);           // show the page: item < 0 starts at the list of categories, otherwise that setting is highlighted. false if it can't be shown
bool settings_open_named(const char *category);   // the same, opened at a category by name ("wallpaper"); NULL or an unknown name: the first one
bool settings_active(void);
void settings_close(void);
void settings_back(void);               // Back: close a list that is open, otherwise leave the page
void settings_move(int dx, int dy);     // arrow keys
void settings_activate(void);           // Enter
void settings_draw(void);

#endif

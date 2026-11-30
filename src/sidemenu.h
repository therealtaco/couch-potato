// The menu that slides in from the left edge of the screen (Left, when the highlight is as far left as it can go):
// the time and date, Home, Search and Settings. Include this header after launcher.h.
#ifndef SIDEMENU_H
#define SIDEMENU_H

#include <stdbool.h>

bool sidemenu_open(void);               // slide the menu in. false if it cannot be used (only the row layout has it)
void sidemenu_close(bool instantly);    // slide it out again (or hide it at once)
bool sidemenu_active(void);             // is it open (or opening)? Then it gets all the keys
void sidemenu_move(int dy);             // Up/Down
bool sidemenu_on_settings(void);        // the highlight is on the Settings button
void sidemenu_back(void);               // Back/Esc: closes the Backup menu if it is open, otherwise the menu
void sidemenu_left(void);               // Left: closes the Backup menu
void sidemenu_right(void);              // Right: closes the menu
const char *sidemenu_activate(void);    // Enter: closes the menu; returns the command to run (NULL: nothing more to do)

void sidemenu_update(void);             // every frame, before anything is drawn: runs the animation
void sidemenu_draw_backdrop(void);      // the dimmed, blurred wallpaper behind the menu (after the normal wallpaper)
float sidemenu_home_alpha(void);        // how visible the home screen still is: 1 with the menu closed, 0 with it open
bool sidemenu_home_begin(void);         // the home screen is drawn into a picture while it fades...
void sidemenu_home_end(float alpha);    // ...and the picture is drawn here
void sidemenu_draw(void);               // the menu itself (on top of everything)
void sidemenu_free(void);

#endif

// On-screen keyboard for game controllers. Include this header after launcher.h.
// It appears by itself when you are typing (searching for an app, or naming a row) and
// the last thing you used was a controller. With a real keyboard it never shows up.
#ifndef OSK_H
#define OSK_H

#include <stdbool.h>

void osk_note_input(bool from_pad);   // tell it what you used last: a controller (true) or keyboard/mouse (false)
bool osk_active(void);                // is it on the screen (and so listening to the controller)?
bool osk_key(int keycode);            // a keyboard key (arrows, Enter, Esc) while the keyboard is up: true if it was used
bool osk_command(const char *cmd);    // a controller command (":left", ":select", ...): true if the keyboard used it up
void osk_buttons(bool x, bool y, bool start, bool lb, bool rb);   // extra buttons, once per frame
void osk_update(void);                // once per frame: starts the keyboard fresh each time it opens
void osk_draw(void);
void osk_free(void);

#endif

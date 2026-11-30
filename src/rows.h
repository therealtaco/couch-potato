// Plasma Bigscreen style rows: vertically stacked rows of tiles.
// Include this header after launcher.h.
#ifndef ROWS_H
#define ROWS_H

#include <stdbool.h>

// Distance from the screen edge to the header and the rows, as a fraction of the screen width
#define LAYOUT_SIDE_MARGIN 0.0800F

bool rows_enabled(void);
void rows_init(void);
void rows_draw(void);
void rows_move(int dx, int dy);
Entry *rows_current_entry(void);
bool rows_editing(void);
bool rows_options_target(char *title, size_t size, bool *is_favorite, bool *can_favorite, bool *in_recent);
bool rows_recent_remove(void);
bool rows_favorite_add(void);
bool rows_favorite_remove(void);
void rows_note_launch(const char *command);
bool rows_apps_active(void);
bool rows_apps_on_top(void);
bool rows_search_open(void);
bool rows_search_active(void);
bool rows_search_on_box(void);
bool rows_search_has_text(void);
void rows_search_text(const char *text);
void rows_search_backspace(void);
bool rows_apps_open(void);
void rows_apps_close(void);
void rows_apps_back(void);
void rows_apps_move(int dx, int dy);
const char *rows_apps_activate(void);
bool rows_renaming(void);
void rows_rename_text(const char *text);
void rows_rename_key(SDL_Keycode key);
bool rows_edit_click(int x, int y);
bool rows_edit_begin(void);
void rows_edit_enter(void);
void rows_edit_back(void);
void rows_edit_end(void);
void rows_edit_move(int dx, int dy);
bool rows_at_top(void);
bool rows_at_left(void);                // the highlight is on the first tile of its row
bool rows_apps_at_left(void);           // the same on the list of apps
void rows_set_focus(bool focus);
SDL_Texture *rounded_rect(int w, int h, int radius, SDL_Color color, int stroke);

#endif

// The history of launched apps (the "Recent" row). It is kept in ~/.local/state/couch-potato/recent.ini,
// newest first. This file has nothing to do with config.ini, so the two can never fight.
#ifndef RECENT_H
#define RECENT_H

#include <stdbool.h>
#include <stddef.h>

#define RECENT_KEEP 30          // how many launches are remembered in the file

typedef struct {
    char *title;
    char *cmd;
} RecentRecord;

typedef struct {
    RecentRecord *records;      // records[0] is the app launched last
    int          count;
    bool         dirty;         // something changed that is not saved yet
    const char   *comment;      // the note at the top of the saved file (NULL: the one for the recent apps)
    int          keep;          // how many records are kept (0: RECENT_KEEP)
} RecentState;

// ~/.local/state/couch-potato/recent.ini (or under $XDG_STATE_HOME). Returns false if there is no home folder.
bool recent_state_path(char *out, size_t size);

// The same for another list kept in the same folder, like "favorites.ini"
bool recent_state_path_named(char *out, size_t size, const char *file_name);

// Read the file. A missing or damaged file gives an empty history. NULL only when out of memory.
RecentState *recent_load(const char *path);
void recent_free(RecentState *state);

// Remember a launch: the app goes to the front. If it was in the list already, it moves (it is never listed twice).
// Only the newest RECENT_KEEP launches are kept. Returns false if there was no memory left.
bool recent_note(RecentState *state, const char *title, const char *cmd);

// The favorites use the same file format, but new apps go to the END of the list. An app is never listed twice.
// Returns false if there was no memory left, or the list is full.
bool recent_append(RecentState *state, const char *title, const char *cmd);
// Take an app out of the list. Returns true if it was in the list.
bool recent_remove(RecentState *state, const char *title, const char *cmd);
bool recent_contains(const RecentState *state, const char *title, const char *cmd);

// Save the file if something changed
bool recent_save(const char *path, RecentState *state);

#endif

// The list of all apps (the dotted-square button): which sort the user picked, and when each app was first seen.
// Both are kept in ~/.local/state/couch-potato/apps.ini. This file has nothing to do with the order of rows
// and tiles in config.ini, so the two can never fight.
#ifndef APPLIST_H
#define APPLIST_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    APPS_SORT_ALPHA,        // A to Z
    APPS_SORT_NEWEST,       // the app added last comes first
    APPS_SORT_OLDEST,       // the app added first comes first
    APPS_NUM_SORTS
} AppsSort;

typedef struct {
    char *title;
    char *cmd;
    long seq;               // 1, 2, 3 ... in the order the apps were first seen
    long when;              // the time it was first seen (seconds since 1970), only for people to read
} AppRecord;

typedef struct {
    AppsSort  sort;
    AppRecord *records;
    int       count;
    int       capacity;
    long      next_seq;
    bool      dirty;        // something changed that is not saved yet
} AppsState;

// ~/.local/state/couch-potato/apps.ini (or under $XDG_STATE_HOME). Returns false if there is no home folder.
bool applist_state_path(char *out, size_t size);

// Read the file. A missing or damaged file gives an empty state (A to Z). NULL only when out of memory.
AppsState *applist_load(const char *path);
void applist_free(AppsState *state);

// The number of an app (found by title and command). An app seen for the first time gets the next number.
long applist_seq(AppsState *state, const char *title, const char *cmd, long now);

// Save the file if something changed
bool applist_save(const char *path, AppsState *state);

// Work out the display order of n apps. order[k] is the index of the app that goes in position k.
void applist_sort(const char *const *titles, const long *seqs, int n, AppsSort mode, int *order);

// Searching. Capital letters do not matter ("KODI", "kodi" and "Kodi" all find Kodi).
// A word-by-word search: every word you typed has to be in the app's name or its subtitle.
// How well one app matches: 0 not at all, 1 the name starts with what was typed, 2 the name contains it,
// 3 every word is somewhere in the name or the subtitle (subtitle may be NULL).
int applist_match(const char *title, const char *subtitle, const char *query);

// The apps that match, best first (then A to Z). order[k] is the index of the k-th match. Returns how many match.
// Nothing matches an empty query.
int applist_search(const char *const *titles, const char *const *subtitles, int n, const char *query, int *order);

#endif

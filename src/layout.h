// The remembered order of rows and tiles (set with the pencil button), saved in a small text file.
#ifndef LAYOUT_H
#define LAYOUT_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char  *name;            // the name of the row
    char  **tiles;          // the titles of its tiles, in the saved order
    int   num_tiles;
} SavedRow;

typedef struct {
    SavedRow *rows;         // in the saved order
    int      num_rows;
} SavedLayout;

// Where the file lives: ~/.local/state/couch-potato/layout.ini (or $XDG_STATE_HOME/couch-potato/layout.ini).
// Returns false if there is no home folder.
bool layout_path(char *out, size_t size);

// Read the file. Returns NULL if there is no file (or nothing usable in it).
SavedLayout *layout_load(const char *path);
void layout_free(SavedLayout *layout);
const SavedRow *layout_find_row(const SavedLayout *layout, const char *name);

// Work out the new order of n names so that they follow the saved order.
// Names that are not in the saved list (new ones) keep their old order and go last.
// order[k] is the index in "current" of the name that goes in position k.
void layout_order(const char *const *current, int n, const char *const *saved, int num_saved, int *order);

// Write the file (the folders are made if needed). tiles[r][t] is the title of tile t of row r.
bool layout_save(const char *path, int num_rows, const char *const *row_names,
                 const char *const *const *tiles, const int *num_tiles);

// Write a whole text file in one step: it is never left half written. The folders are made if needed.
bool layout_write_text(const char *path, const char *text);

#endif

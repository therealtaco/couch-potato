// Writes the order of rows and tiles (changed with the pencil button) back into the config file,
// so the config file always shows what is on screen and nothing has to be kept in a second file.
#ifndef CONFWRITE_H
#define CONFWRITE_H

#include <stdbool.h>

// Work out the new text of a config file. menu_names[r] is the menu section of row r (the rows in their
// new order) and tiles[r][t] the title of tile t of that row. Only the order of the Row lines and of the
// Entry lines (together with their .Subtitle, .Color, ... lines) is changed; everything else, comments
// included, stays exactly where it is. Returns a new string (free it), or NULL if the file does not fit
// what the program has on screen (then nothing should be written).
// titles[r] is the name shown for row r (the Title= line of its menu section). It may be NULL, or have NULL
// entries: those rows keep whatever the file says. A Title= line that is missing is added.
char *confwrite_transform(const char *text, int num_rows, const char *const *menu_names,
                          const char *const *const *tiles, const int *num_tiles, const char *const *titles);

// Same, for a file on disk: keeps a copy of the original next to it as <file>.bak (the first time only)
// and replaces the file in one step, so it is never left half written.
bool confwrite_save(const char *path, int num_rows, const char *const *menu_names,
                    const char *const *const *tiles, const int *num_tiles, const char *const *titles);


// Change one setting of the config file, for example confwrite_set(path, "Clock", "TimeFormat", "24hr").
// The line "Key=Value" inside [Section] gets the new value. If the section has no such line, one is added at
// the end of the section; if there is no such section, it is added at the end of the file. Nothing else
// changes (comments, other settings, line endings). The first change keeps a copy as <file>.bak.
// The _transform version works on text and returns a new string (free it), or NULL if the arguments are
// unusable (for example a value with a line break in it).
char *confwrite_set_transform(const char *text, const char *section, const char *key, const char *value);
bool confwrite_set(const char *path, const char *section, const char *key, const char *value);

// Switch a line on or off by commenting it out: commented = true puts a # in front of "Key=Value" (the value stays,
// so it can come back); commented = false takes the # off again. If there is no such line to switch on, "Key=fallback"
// is added at the end of the section. value_out (may be NULL) gets the value of the line afterwards.
char *confwrite_comment_transform(const char *text, const char *section, const char *key, bool commented,
                                  const char *fallback, char *value_out, size_t value_size);
bool confwrite_set_commented(const char *path, const char *section, const char *key, bool commented,
                             const char *fallback, char *value_out, size_t value_size);

#endif

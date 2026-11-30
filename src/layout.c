// The remembered order of rows and tiles: see layout.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MAKE_DIRECTORY(path) _mkdir(path)
#else
#define MAKE_DIRECTORY(path) mkdir(path, 0755)
#endif
#include <launcher_config.h>
#include "layout.h"

#define MAX_SAVED_ROWS  1000
#define MAX_SAVED_TILES 10000
#define MAX_LINE        4096
#define MAX_PATH_BYTES  1024

bool layout_path(char *out, size_t size)
{
    const char *state = getenv("XDG_STATE_HOME");
    int written;
    if (state != NULL && state[0] == '/')        // the standard says it must be an absolute path
        written = snprintf(out, size, "%s/%s/layout.ini", state, EXECUTABLE_TITLE);
    else {
        const char *home = getenv("HOME");
        if (home == NULL || *home == '\0')
            return false;
        written = snprintf(out, size, "%s/.local/state/%s/layout.ini", home, EXECUTABLE_TITLE);
    }
    return written > 0 && (size_t) written < size;
}

void layout_free(SavedLayout *layout)
{
    if (layout == NULL)
        return;
    for (int r = 0; r < layout->num_rows; r++) {
        for (int t = 0; t < layout->rows[r].num_tiles; t++)
            free(layout->rows[r].tiles[t]);
        free(layout->rows[r].tiles);
        free(layout->rows[r].name);
    }
    free(layout->rows);
    free(layout);
}

const SavedRow *layout_find_row(const SavedLayout *layout, const char *name)
{
    if (layout == NULL || name == NULL)
        return NULL;
    for (int r = 0; r < layout->num_rows; r++) {
        if (!strcmp(layout->rows[r].name, name))
            return &layout->rows[r];
    }
    return NULL;
}

// Read one line without its line ending. Returns 1 for a line, 0 at the end of the file,
// -1 for a line that is too long to be real (it is skipped completely).
static int read_line(FILE *file, char *line, size_t size)
{
    if (fgets(line, (int) size, file) == NULL)
        return 0;
    size_t length = strlen(line);
    if (length > 0 && line[length - 1] != '\n' && !feof(file)) {
        int c;
        while ((c = fgetc(file)) != EOF && c != '\n')
            ;
        return -1;
    }
    while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r'))
        line[--length] = '\0';
    return 1;
}

SavedLayout *layout_load(const char *path)
{
    FILE *file = fopen(path, "r");
    if (file == NULL)
        return NULL;
    SavedLayout *layout = calloc(1, sizeof(SavedLayout));
    if (layout == NULL) {
        fclose(file);
        return NULL;
    }

    char line[MAX_LINE];
    SavedRow *row = NULL;
    int status;
    while ((status = read_line(file, line, sizeof(line))) != 0) {
        if (status < 0 || line[0] == '#' || line[0] == '\0')
            continue;
        if (!strncmp(line, "row=", 4)) {
            if (layout->num_rows >= MAX_SAVED_ROWS || line[4] == '\0') {
                row = NULL;
                continue;
            }
            SavedRow *grown = realloc(layout->rows, (size_t) (layout->num_rows + 1) * sizeof(SavedRow));
            if (grown == NULL)
                break;
            layout->rows = grown;
            row = &layout->rows[layout->num_rows];
            *row = (SavedRow) { .name = strdup(line + 4) };
            if (row->name == NULL) {
                row = NULL;
                break;
            }
            layout->num_rows++;
        }
        else if (!strncmp(line, "tile=", 5) && row != NULL && line[5] != '\0' && row->num_tiles < MAX_SAVED_TILES) {
            char **grown = realloc(row->tiles, (size_t) (row->num_tiles + 1) * sizeof(char *));
            if (grown == NULL)
                break;
            row->tiles = grown;
            char *title = strdup(line + 5);
            if (title == NULL)
                break;
            row->tiles[row->num_tiles++] = title;
        }
    }
    fclose(file);
    if (layout->num_rows == 0) {
        layout_free(layout);
        return NULL;
    }
    return layout;
}

void layout_order(const char *const *current, int n, const char *const *saved, int num_saved, int *order)
{
    for (int i = 0; i < n; i++)
        order[i] = i;                           // if anything goes wrong the order stays as it was
    if (n <= 1 || num_saved <= 0)
        return;
    bool *used = calloc((size_t) n, sizeof(bool));
    if (used == NULL)
        return;
    int next = 0;
    for (int s = 0; s < num_saved && next < n; s++) {
        for (int i = 0; i < n; i++) {
            if (!used[i] && !strcmp(current[i] != NULL ? current[i] : "", saved[s])) {
                used[i] = true;
                order[next++] = i;
                break;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (!used[i])
            order[next++] = i;
    }
    free(used);
}

// Make every folder of a path, like "mkdir -p" (the last part is a file name and is left out)
static bool make_parent_directories(const char *path)
{
    char buffer[MAX_PATH_BYTES];
    if (strlen(path) >= sizeof(buffer))
        return false;
    strcpy(buffer, path);
    for (char *p = buffer + 1; *p != '\0'; p++) {
        if (*p != '/')
            continue;
        *p = '\0';
        if (MAKE_DIRECTORY(buffer) != 0 && errno != EEXIST)
            return false;
        *p = '/';
    }
    return true;
}

bool layout_save(const char *path, int num_rows, const char *const *row_names,
                 const char *const *const *tiles, const int *num_tiles)
{
    char temporary[MAX_PATH_BYTES];
    if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= (int) sizeof(temporary))
        return false;
    if (!make_parent_directories(path))
        return false;
    FILE *file = fopen(temporary, "w");
    if (file == NULL)
        return false;
    bool ok = fprintf(file, "# The order of your rows and tiles, written by the pencil button.\n"
                            "# Delete this file to go back to the order in config.ini.\n") > 0;
    for (int r = 0; r < num_rows && ok; r++) {
        ok = fprintf(file, "row=%s\n", row_names[r]) > 0;
        for (int t = 0; t < num_tiles[r] && ok; t++)
            ok = fprintf(file, "tile=%s\n", tiles[r][t] != NULL ? tiles[r][t] : "") > 0;
    }
    if (fclose(file) != 0)
        ok = false;
    if (ok && rename(temporary, path) != 0)     // the old file is replaced in one step: never half written
        ok = false;
    if (!ok)
        remove(temporary);
    return ok;
}

// Write a whole text file in one step (the folders are made if needed)
bool layout_write_text(const char *path, const char *text)
{
    char temporary[MAX_PATH_BYTES];
    if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= (int) sizeof(temporary))
        return false;
    if (!make_parent_directories(path))
        return false;
    FILE *file = fopen(temporary, "w");
    if (file == NULL)
        return false;
    bool ok = fputs(text, file) >= 0;
    if (fclose(file) != 0)
        ok = false;
    if (ok && rename(temporary, path) != 0)
        ok = false;
    if (!ok)
        remove(temporary);
    return ok;
}

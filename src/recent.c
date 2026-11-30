// The history of launched apps: see recent.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "layout.h"
#include "recent.h"

#define MAX_LINE 4096

// A copy of a text that is safe to keep in the file (a tab or a line break would break the format)
static char *clean_copy(const char *text)
{
    char *copy = strdup(text != NULL ? text : "");
    if (copy == NULL)
        return NULL;
    for (char *p = copy; *p != '\0'; p++) {
        if (*p == '\t' || *p == '\n' || *p == '\r')
            *p = ' ';
    }
    return copy;
}

bool recent_state_path(char *out, size_t size)
{
    return recent_state_path_named(out, size, "recent.ini");
}

bool recent_state_path_named(char *out, size_t size, const char *file_name)
{
    char path[1024];
    if (!layout_path(path, sizeof(path)))
        return false;
    char *slash = strrchr(path, '/');
    if (slash == NULL)
        return false;
    size_t room = sizeof(path) - (size_t) (slash + 1 - path);
    if (snprintf(slash + 1, room, "%s", file_name) >= (int) room || strlen(path) >= size)
        return false;
    strcpy(out, path);
    return true;
}

// Put a record at the position `at` (0 = the front), moving the others back
static bool insert_record(RecentState *state, int at, char *title, char *cmd)
{
    RecentRecord *grown = realloc(state->records, (size_t) (state->count + 1) * sizeof(RecentRecord));
    if (grown == NULL)
        return false;
    state->records = grown;
    memmove(&state->records[at + 1], &state->records[at], (size_t) (state->count - at) * sizeof(RecentRecord));
    state->records[at] = (RecentRecord) { title, cmd };
    state->count++;
    return true;
}

static void remove_record(RecentState *state, int at)
{
    free(state->records[at].title);
    free(state->records[at].cmd);
    memmove(&state->records[at], &state->records[at + 1], (size_t) (state->count - at - 1) * sizeof(RecentRecord));
    state->count--;
}

RecentState *recent_load(const char *path)
{
    RecentState *state = calloc(1, sizeof(RecentState));
    if (state == NULL)
        return NULL;
    FILE *file = path != NULL ? fopen(path, "r") : NULL;
    if (file == NULL)
        return state;
    char line[MAX_LINE];
    while (fgets(line, sizeof(line), file) != NULL && state->count < RECENT_KEEP) {
        size_t length = strlen(line);
        if (length == sizeof(line) - 1 && line[length - 1] != '\n') {      // a line that is far too long: skip it
            int c;
            while ((c = fgetc(file)) != EOF && c != '\n')
                ;
            continue;
        }
        while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r'))
            line[--length] = '\0';
        if (strncmp(line, "launch=", 7) != 0)                              // launch=<title>\t<command>
            continue;
        char *title = line + 7;
        char *tab = strchr(title, '\t');
        if (tab == NULL)
            continue;
        *tab = '\0';
        bool listed = false;                                                // a damaged file could list an app twice
        for (int i = 0; i < state->count && !listed; i++)
            listed = !strcmp(state->records[i].title, title) && !strcmp(state->records[i].cmd, tab + 1);
        if (listed)
            continue;
        char *t = clean_copy(title);
        char *c = clean_copy(tab + 1);
        if (t == NULL || c == NULL || !insert_record(state, state->count, t, c)) {
            free(t);
            free(c);
            break;
        }
    }
    fclose(file);
    return state;
}

void recent_free(RecentState *state)
{
    if (state == NULL)
        return;
    for (int i = 0; i < state->count; i++) {
        free(state->records[i].title);
        free(state->records[i].cmd);
    }
    free(state->records);
    free(state);
}

bool recent_note(RecentState *state, const char *title, const char *cmd)
{
    char *t = clean_copy(title);
    char *c = clean_copy(cmd);
    if (state == NULL || t == NULL || c == NULL) {
        free(t);
        free(c);
        return false;
    }
    for (int i = 0; i < state->count; i++) {
        if (!strcmp(state->records[i].title, t) && !strcmp(state->records[i].cmd, c)) {
            remove_record(state, i);
            break;
        }
    }
    if (!insert_record(state, 0, t, c)) {
        free(t);
        free(c);
        state->dirty = true;                // the old entry may be gone, so the file differs from the list
        return false;
    }
    while (state->count > RECENT_KEEP)
        remove_record(state, state->count - 1);
    state->dirty = true;
    return true;
}

bool recent_contains(const RecentState *state, const char *title, const char *cmd)
{
    if (state == NULL || title == NULL || cmd == NULL)
        return false;
    for (int i = 0; i < state->count; i++) {
        if (!strcmp(state->records[i].title, title) && !strcmp(state->records[i].cmd, cmd))
            return true;
    }
    return false;
}

bool recent_append(RecentState *state, const char *title, const char *cmd)
{
    if (state == NULL || title == NULL || cmd == NULL)
        return false;
    char *t = clean_copy(title);
    char *c = clean_copy(cmd);
    if (t == NULL || c == NULL) {
        free(t);
        free(c);
        return false;
    }
    if (recent_contains(state, t, c)) {
        free(t);
        free(c);
        return true;
    }
    if (state->count >= (state->keep > 0 ? state->keep : RECENT_KEEP) || !insert_record(state, state->count, t, c)) {
        free(t);
        free(c);
        return false;
    }
    state->dirty = true;
    return true;
}

bool recent_remove(RecentState *state, const char *title, const char *cmd)
{
    if (state == NULL || title == NULL || cmd == NULL)
        return false;
    for (int i = 0; i < state->count; i++) {
        if (!strcmp(state->records[i].title, title) && !strcmp(state->records[i].cmd, cmd)) {
            remove_record(state, i);
            state->dirty = true;
            return true;
        }
    }
    return false;
}

bool recent_save(const char *path, RecentState *state)
{
    if (path == NULL || state == NULL)
        return false;
    if (!state->dirty)
        return true;
    size_t size = 256;
    for (int i = 0; i < state->count; i++)
        size += strlen(state->records[i].title) + strlen(state->records[i].cmd) + 16;
    char *text = malloc(size);
    if (text == NULL)
        return false;
    int used = snprintf(text, size, "%s", state->comment != NULL ? state->comment :
                                    "# The apps you started most recently, newest first.\n"
                                    "# Written by the program. Safe to delete.\n");
    for (int i = 0; i < state->count && used > 0 && (size_t) used < size; i++)
        used += snprintf(text + used, size - (size_t) used, "launch=%s\t%s\n", state->records[i].title, state->records[i].cmd);
    bool ok = used > 0 && (size_t) used < size && layout_write_text(path, text);
    free(text);
    if (ok)
        state->dirty = false;
    return ok;
}

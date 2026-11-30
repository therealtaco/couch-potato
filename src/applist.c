// The list of all apps: see applist.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include "layout.h"
#include "applist.h"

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

bool applist_state_path(char *out, size_t size)
{
    char path[1024];
    if (!layout_path(path, sizeof(path)))
        return false;
    char *slash = strrchr(path, '/');
    if (slash == NULL)
        return false;
    size_t room = sizeof(path) - (size_t) (slash + 1 - path);
    if (snprintf(slash + 1, room, "apps.ini") >= (int) room || strlen(path) >= size)
        return false;
    strcpy(out, path);
    return true;
}

static bool add_record(AppsState *state, const char *title, const char *cmd, long seq, long when)
{
    if (state->count == state->capacity) {
        int capacity = state->capacity > 0 ? state->capacity * 2 : 32;
        AppRecord *grown = realloc(state->records, (size_t) capacity * sizeof(AppRecord));
        if (grown == NULL)
            return false;
        state->records = grown;
        state->capacity = capacity;
    }
    char *t = clean_copy(title);
    char *c = clean_copy(cmd);
    if (t == NULL || c == NULL) {
        free(t);
        free(c);
        return false;
    }
    state->records[state->count++] = (AppRecord) { t, c, seq, when };
    if (seq >= state->next_seq)
        state->next_seq = seq + 1;
    return true;
}

AppsState *applist_load(const char *path)
{
    AppsState *state = calloc(1, sizeof(AppsState));
    if (state == NULL)
        return NULL;
    state->sort = APPS_SORT_ALPHA;
    state->next_seq = 1;
    FILE *file = path != NULL ? fopen(path, "r") : NULL;
    if (file == NULL)
        return state;
    char line[MAX_LINE];
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t length = strlen(line);
        if (length == 0 || line[length - 1] != '\n') {
            if (length == sizeof(line) - 1) {               // a line that is far too long: skip the rest of it
                int c;
                while ((c = fgetc(file)) != EOF && c != '\n')
                    ;
                continue;
            }
        }
        while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r'))
            line[--length] = '\0';
        if (!strncmp(line, "sort=", 5)) {
            if (!strcmp(line + 5, "alpha"))
                state->sort = APPS_SORT_ALPHA;
            else if (!strcmp(line + 5, "newest"))
                state->sort = APPS_SORT_NEWEST;
            else if (!strcmp(line + 5, "oldest"))
                state->sort = APPS_SORT_OLDEST;
        }
        else if (!strncmp(line, "app=", 4)) {                 // app=<number>\t<time>\t<title>\t<command>
            char *seq_end = NULL;
            long seq = strtol(line + 4, &seq_end, 10);
            if (seq_end == line + 4 || *seq_end != '\t' || seq < 1)
                continue;
            char *when_end = NULL;
            long when = strtol(seq_end + 1, &when_end, 10);
            if (*when_end != '\t')
                continue;
            char *title = when_end + 1;
            char *tab = strchr(title, '\t');
            if (tab == NULL)
                continue;
            *tab = '\0';
            if (!add_record(state, title, tab + 1, seq, when))
                break;
        }
    }
    fclose(file);
    return state;
}

void applist_free(AppsState *state)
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

long applist_seq(AppsState *state, const char *title, const char *cmd, long now)
{
    char *t = clean_copy(title);
    char *c = clean_copy(cmd);
    long found = 0;
    if (t != NULL && c != NULL) {
        for (int i = 0; i < state->count && found == 0; i++) {
            if (!strcmp(state->records[i].title, t) && !strcmp(state->records[i].cmd, c))
                found = state->records[i].seq;
        }
        if (found == 0) {
            long seq = state->next_seq;
            if (add_record(state, t, c, seq, now)) {
                state->dirty = true;
                found = seq;
            }
        }
    }
    free(t);
    free(c);
    return found;
}

bool applist_save(const char *path, AppsState *state)
{
    if (path == NULL || !state->dirty)
        return path != NULL;
    size_t size = 256;
    for (int i = 0; i < state->count; i++)
        size += strlen(state->records[i].title) + strlen(state->records[i].cmd) + 64;
    char *text = malloc(size);
    if (text == NULL)
        return false;
    static const char *const names[APPS_NUM_SORTS] = { "alpha", "newest", "oldest" };
    int used = snprintf(text, size, "# Your list of apps: the sort you chose and when each app was first seen.\n"
                                    "# Written by the program. Safe to delete.\nsort=%s\n", names[state->sort]);
    for (int i = 0; i < state->count && used > 0 && (size_t) used < size; i++) {
        used += snprintf(text + used, size - (size_t) used, "app=%ld\t%ld\t%s\t%s\n", state->records[i].seq,
                         state->records[i].when, state->records[i].title, state->records[i].cmd);
    }
    bool ok = used > 0 && (size_t) used < size && layout_write_text(path, text);
    free(text);
    if (ok)
        state->dirty = false;
    return ok;
}

// ---- sorting ----

typedef struct {
    const char *const *titles;
    const long        *seqs;
    AppsSort          mode;
} SortContext;

static SortContext sort_context;

static int compare_titles(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = tolower((unsigned char) *a);
        int y = tolower((unsigned char) *b);
        if (x != y)
            return x < y ? -1 : 1;
        if (x == 0)
            return 0;
    }
}

static int compare_apps(const void *left, const void *right)
{
    int a = *(const int *) left;
    int b = *(const int *) right;
    int result = 0;
    if (sort_context.mode == APPS_SORT_ALPHA)
        result = compare_titles(sort_context.titles[a] != NULL ? sort_context.titles[a] : "",
                                sort_context.titles[b] != NULL ? sort_context.titles[b] : "");
    else if (sort_context.mode == APPS_SORT_NEWEST)
        result = (sort_context.seqs[a] < sort_context.seqs[b]) - (sort_context.seqs[a] > sort_context.seqs[b]);
    else
        result = (sort_context.seqs[a] > sort_context.seqs[b]) - (sort_context.seqs[a] < sort_context.seqs[b]);
    if (result != 0)
        return result;
    return (a > b) - (a < b);                               // the same title or number: keep the original order
}

void applist_sort(const char *const *titles, const long *seqs, int n, AppsSort mode, int *order)
{
    for (int i = 0; i < n; i++)
        order[i] = i;
    sort_context = (SortContext) { titles, seqs, mode };
    qsort(order, (size_t) n, sizeof(int), compare_apps);
}

// ---- searching ----

// Does hay contain needle? Upper and lower case letters count as the same. If at_start, it must be at the start.
static bool contains_ci(const char *hay, const char *needle, size_t needle_length, bool at_start)
{
    if (needle_length == 0)
        return true;
    for (; *hay != '\0'; hay++) {
        size_t i = 0;
        while (i < needle_length && hay[i] != '\0' && tolower((unsigned char) hay[i]) == tolower((unsigned char) needle[i]))
            i++;
        if (i == needle_length)
            return true;
        if (at_start)
            return false;
    }
    return false;
}

int applist_match(const char *title, const char *subtitle, const char *query)
{
    if (title == NULL)
        title = "";
    if (subtitle == NULL)
        subtitle = "";
    if (query == NULL)
        return 0;
    while (*query == ' ')
        query++;
    size_t length = strlen(query);
    while (length > 0 && query[length - 1] == ' ')
        length--;
    if (length == 0)
        return 0;
    if (contains_ci(title, query, length, true))
        return 1;
    if (contains_ci(title, query, length, false))
        return 2;
    size_t position = 0;
    while (position < length) {                         // every word has to be found in the name or the subtitle
        while (position < length && query[position] == ' ')
            position++;
        size_t end = position;
        while (end < length && query[end] != ' ')
            end++;
        if (end > position && !contains_ci(title, query + position, end - position, false) &&
            !contains_ci(subtitle, query + position, end - position, false))
            return 0;
        position = end;
    }
    return 3;
}

static const char *const *search_titles;
static const int *search_scores;

static int compare_matches(const void *left, const void *right)
{
    int a = *(const int *) left;
    int b = *(const int *) right;
    if (search_scores[a] != search_scores[b])
        return search_scores[a] < search_scores[b] ? -1 : 1;
    int result = compare_titles(search_titles[a] != NULL ? search_titles[a] : "", search_titles[b] != NULL ? search_titles[b] : "");
    if (result != 0)
        return result;
    return (a > b) - (a < b);
}

int applist_search(const char *const *titles, const char *const *subtitles, int n, const char *query, int *order)
{
    if (n <= 0)
        return 0;
    int *scores = calloc((size_t) n, sizeof(int));
    if (scores == NULL)
        return 0;
    int count = 0;
    for (int i = 0; i < n; i++) {
        scores[i] = applist_match(titles[i], subtitles != NULL ? subtitles[i] : NULL, query);
        if (scores[i] > 0)
            order[count++] = i;
    }
    search_titles = titles;
    search_scores = scores;
    qsort(order, (size_t) count, sizeof(int), compare_matches);
    free(scores);
    return count;
}

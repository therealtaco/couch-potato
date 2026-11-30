// Translations: see lang.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>
#include <strings.h>
#include <dirent.h>
#include <launcher_config.h>
#include "lang.h"

#define MAX_DIRS   3
#define HINT_SLOTS 8
#define HINT_SIZE  512
#define HINT_GAP   "          "

typedef struct {
    char *key;
    char *value;
} Entry;

static Entry *entries = NULL;
static int num_entries = 0;
static char current_code[24] = "en";
static char *weekdays[7], *weekdays_short[7], *months[12], *months_short[12];
static LangInfo *found = NULL;
static int num_found = 0;

static char dirs[MAX_DIRS][1024];
static int num_dirs = 0;

static char *trim(char *s)
{
    while (*s != '\0' && isspace((unsigned char) *s))
        s++;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char) end[-1]))
        *--end = '\0';
    return s;
}

static void clear_names(void)
{
    for (int i = 0; i < 7; i++) {
        free(weekdays[i]);
        free(weekdays_short[i]);
        weekdays[i] = weekdays_short[i] = NULL;
    }
    for (int i = 0; i < 12; i++) {
        free(months[i]);
        free(months_short[i]);
        months[i] = months_short[i] = NULL;
    }
}

void lang_free(void)
{
    for (int i = 0; i < num_entries; i++) {
        free(entries[i].key);
        free(entries[i].value);
    }
    free(entries);
    entries = NULL;
    num_entries = 0;
    clear_names();
    strcpy(current_code, "en");
}

// Split "a,b,c" into exactly count pieces. Nothing is stored unless all of them are there.
static void parse_names(const char *value, char **out, int count)
{
    char *copy = strdup(value);
    char *pieces[12];
    int n = 0;
    char *p = copy;
    while (copy != NULL && n < count) {
        char *comma = strchr(p, ',');
        if (comma != NULL)
            *comma = '\0';
        pieces[n++] = trim(p);
        if (comma == NULL)
            break;
        p = comma + 1;
    }
    if (copy != NULL && n == count) {
        for (int i = 0; i < count; i++) {
            free(out[i]);
            out[i] = strdup(pieces[i]);
        }
    }
    free(copy);
}

static int compare_entries(const void *a, const void *b)
{
    return strcmp(((const Entry *) a)->key, ((const Entry *) b)->key);
}

// Read one line "key=value" from a language file. Returns false when it is not one.
static bool split_line(char *line, char **key, char **value)
{
    char *start = trim(line);
    if (*start == '\0' || *start == '#' || *start == ';')
        return false;
    char *eq = strchr(start, '=');
    if (eq == NULL)
        return false;
    *eq = '\0';
    *key = trim(start);
    *value = trim(eq + 1);
    return **key != '\0';
}

// Load a language file. With name_only, just read the @name line.
static bool read_file(const char *path, char *name, size_t name_size, bool name_only)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return false;
    char line[2048];
    bool first = true;
    bool got_name = false;
    while (fgets(line, sizeof(line), file) != NULL) {
        char *text = line;
        if (first && (unsigned char) text[0] == 0xEF && (unsigned char) text[1] == 0xBB && (unsigned char) text[2] == 0xBF)
            text += 3;                      // a byte order mark
        first = false;
        char *key, *value;
        if (!split_line(text, &key, &value))
            continue;
        if (!strcmp(key, "@name")) {
            if (name != NULL && value[0] != '\0') {
                snprintf(name, name_size, "%s", value);
                got_name = true;
            }
            if (name_only)
                break;
            continue;
        }
        if (name_only)
            continue;
        if (!strcmp(key, "@weekdays"))            parse_names(value, weekdays, 7);
        else if (!strcmp(key, "@weekdays_short")) parse_names(value, weekdays_short, 7);
        else if (!strcmp(key, "@months"))         parse_names(value, months, 12);
        else if (!strcmp(key, "@months_short"))   parse_names(value, months_short, 12);
        else if (key[0] == '@' || value[0] == '\0')
            continue;
        else {
            Entry *grown = realloc(entries, (num_entries + 1) * sizeof(Entry));
            if (grown == NULL)
                break;
            entries = grown;
            entries[num_entries].key = strdup(key);
            entries[num_entries].value = strdup(value);
            num_entries++;
        }
    }
    fclose(file);
    if (name_only)
        return got_name;
    if (num_entries > 1)
        qsort(entries, num_entries, sizeof(Entry), compare_entries);
    return true;
}

static void find_dirs(const char *exe_path)
{
    num_dirs = 0;
    const char *home = getenv("HOME");
    if (home != NULL && home[0] != '\0')
        snprintf(dirs[num_dirs++], sizeof(dirs[0]), "%s/.config/%s/lang", home, EXECUTABLE_TITLE);
    if (exe_path != NULL && exe_path[0] != '\0')
        snprintf(dirs[num_dirs++], sizeof(dirs[0]), "%s/assets/lang", exe_path);
#ifdef __unix__
    snprintf(dirs[num_dirs++], sizeof(dirs[0]), "%slang", PATH_ASSETS_SYSTEM);
#endif
    // A trailing slash on exe_path gives "//": harmless
}

static bool find_language_file(const char *code, char *path, size_t size)
{
    for (int i = 0; i < num_dirs; i++) {
        snprintf(path, size, "%s/%s.ini", dirs[i], code);
        FILE *f = fopen(path, "rb");
        if (f != NULL) {
            fclose(f);
            return true;
        }
    }
    return false;
}

// "es_MX.UTF-8" -> "es_MX" and "es"
static int candidates_from(const char *setting, char out[2][24])
{
    char base[24];
    snprintf(base, sizeof(base), "%s", setting);
    char *cut = strpbrk(base, ".@");
    if (cut != NULL)
        *cut = '\0';
    for (char *c = base; *c; c++) {
        if (*c == '-')
            *c = '_';
    }
    // Only letters and underscores make a safe file name
    for (char *c = base; *c; c++) {
        if (!isalpha((unsigned char) *c) && *c != '_')
            return 0;
    }
    if (base[0] == '\0' || !strcmp(base, "C") || !strcmp(base, "POSIX"))
        return 0;
    int n = 0;
    snprintf(out[n++], 24, "%s", base);
    char *underscore = strchr(base, '_');
    if (underscore != NULL) {
        *underscore = '\0';
        snprintf(out[n++], 24, "%s", base);
    }
    return n;
}

void lang_init(const char *setting, const char *exe_path)
{
    lang_free();
    find_dirs(exe_path);

    const char *wanted = setting;
    if (wanted == NULL || wanted[0] == '\0' || !strcasecmp(wanted, "system")) {
        wanted = getenv("LC_ALL");
        if (wanted == NULL || wanted[0] == '\0')
            wanted = getenv("LC_MESSAGES");
        if (wanted == NULL || wanted[0] == '\0')
            wanted = getenv("LANG");
        if (wanted == NULL)
            wanted = "";
    }
    char candidates[2][24];
    int n = candidates_from(wanted, candidates);
    for (int i = 0; i < n; i++) {
        char path[1024];
        if (find_language_file(candidates[i], path, sizeof(path))) {
            if (read_file(path, NULL, 0, false))
                snprintf(current_code, sizeof(current_code), "%s", candidates[i]);
            return;
        }
    }
}

const char *tr(const char *english)
{
    if (english == NULL || num_entries == 0)
        return english;
    Entry key = { (char *) english, NULL };
    Entry *hit = bsearch(&key, entries, num_entries, sizeof(Entry), compare_entries);
    return hit != NULL ? hit->value : english;
}

const char *tr_hint(const char *english)
{
    if (english == NULL || num_entries == 0)
        return english;
    static char slots[HINT_SLOTS][HINT_SIZE];
    static int next = 0;
    char *out = slots[next];
    next = (next + 1) % HINT_SLOTS;
    out[0] = '\0';
    size_t used = 0;

    const char *p = english;
    while (*p != '\0') {
        // One piece: up to the next run of 5 or more spaces
        const char *q = p;
        while (*q != '\0') {
            if (*q == ' ' && !strncmp(q, "     ", 5))
                break;
            q++;
        }
        char piece[256];
        size_t len = (size_t) (q - p);
        if (len >= sizeof(piece))
            len = sizeof(piece) - 1;
        memcpy(piece, p, len);
        piece[len] = '\0';
        const char *translated = tr(piece);
        size_t add = strlen(translated);
        if (used + add + sizeof(HINT_GAP) < HINT_SIZE) {
            memcpy(out + used, translated, add);
            used += add;
            out[used] = '\0';
        }
        while (*q == ' ')
            q++;
        if (*q != '\0' && used + sizeof(HINT_GAP) < HINT_SIZE) {
            memcpy(out + used, HINT_GAP, sizeof(HINT_GAP));
            used += sizeof(HINT_GAP) - 1;
        }
        p = q;
    }
    return out;
}

// ---- the list of languages ----

static int compare_infos(const void *a, const void *b)
{
    return strcmp(((const LangInfo *) a)->name, ((const LangInfo *) b)->name);
}

static void scan(void)
{
    free(found);
    found = calloc(1, sizeof(LangInfo));
    num_found = 0;
    if (found == NULL)
        return;
    snprintf(found[0].code, sizeof(found[0].code), "en");
    snprintf(found[0].name, sizeof(found[0].name), "English");
    num_found = 1;

    for (int d = 0; d < num_dirs; d++) {
        DIR *dir = opendir(dirs[d]);
        if (dir == NULL)
            continue;
        struct dirent *item;
        while ((item = readdir(dir)) != NULL) {
            size_t len = strlen(item->d_name);
            if (len < 5 || len - 4 >= sizeof(found[0].code) || strcmp(item->d_name + len - 4, ".ini") != 0)
                continue;
            char code[24];
            memcpy(code, item->d_name, len - 4);
            code[len - 4] = '\0';
            bool ok = true;
            for (char *c = code; *c; c++) {
                if (!isalpha((unsigned char) *c) && *c != '_')
                    ok = false;
            }
            bool duplicate = false;
            for (int i = 0; i < num_found; i++) {
                if (!strcmp(found[i].code, code))
                    duplicate = true;
            }
            if (!ok || duplicate)
                continue;
            char path[1400];
            snprintf(path, sizeof(path), "%s/%s", dirs[d], item->d_name);
            char name[64];
            snprintf(name, sizeof(name), "%s", code);
            read_file(path, name, sizeof(name), true);
            LangInfo *grown = realloc(found, (num_found + 1) * sizeof(LangInfo));
            if (grown == NULL)
                continue;
            found = grown;
            snprintf(found[num_found].code, sizeof(found[0].code), "%s", code);
            snprintf(found[num_found].name, sizeof(found[0].name), "%s", name);
            num_found++;
        }
        closedir(dir);
    }
    if (num_found > 2)
        qsort(found + 1, num_found - 1, sizeof(LangInfo), compare_infos);
}

const LangInfo *lang_list(int *count)
{
    if (num_dirs == 0)
        find_dirs(NULL);
    scan();
    if (count != NULL)
        *count = num_found;
    return found;
}

const char *lang_name(const char *code)
{
    if (code == NULL)
        return NULL;
    int n;
    const LangInfo *list = lang_list(&n);
    for (int i = 0; i < n; i++) {
        if (!strcmp(list[i].code, code))
            return list[i].name;
    }
    return NULL;
}

const char *lang_system_name(void)
{
    const char *wanted = getenv("LC_ALL");
    if (wanted == NULL || wanted[0] == '\0')
        wanted = getenv("LC_MESSAGES");
    if (wanted == NULL || wanted[0] == '\0')
        wanted = getenv("LANG");
    char candidates[2][24];
    int n = candidates_from(wanted != NULL ? wanted : "", candidates);
    for (int i = 0; i < n; i++) {
        const char *name = lang_name(candidates[i]);
        if (name != NULL)
            return name;
    }
    const char *english = lang_name("en");
    return english != NULL ? english : "English";
}

const char *lang_current(void)
{
    return current_code;
}

// ---- dates ----

size_t lang_strftime(char *out, size_t size, const char *format, const struct tm *info)
{
    char expanded[256];
    size_t used = 0;
    for (const char *p = format; *p != '\0' && used + 2 < sizeof(expanded); p++) {
        const char *name = NULL;
        if (p[0] == '%' && info != NULL) {
            int wd = info->tm_wday, mo = info->tm_mon;
            if (p[1] == 'A' && wd >= 0 && wd < 7)       name = weekdays[wd];
            else if (p[1] == 'a' && wd >= 0 && wd < 7)  name = weekdays_short[wd];
            else if (p[1] == 'B' && mo >= 0 && mo < 12) name = months[mo];
            else if (p[1] == 'b' && mo >= 0 && mo < 12) name = months_short[mo];
            else if (p[1] == '%') {                     // "%%" stays "%%"
                expanded[used++] = *p++;
                expanded[used++] = *p;
                continue;
            }
        }
        if (name != NULL) {
            for (const char *c = name; *c != '\0' && used + 3 < sizeof(expanded); c++) {
                if (*c == '%')
                    expanded[used++] = '%';
                expanded[used++] = *c;
            }
            p++;                                        // skip the letter after the %
        }
        else
            expanded[used++] = *p;
    }
    expanded[used] = '\0';
    return strftime(out, size, expanded, info);
}

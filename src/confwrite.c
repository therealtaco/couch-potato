// Writes the order of rows and tiles back into the config file: see confwrite.h
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <limits.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "layout.h"
#include "confwrite.h"

typedef enum { LINE_OTHER, LINE_SECTION, LINE_KEY } LineKind;

typedef struct {
    size_t   start;         // where the line starts in the text
    size_t   length;        // its length, including the line ending
    LineKind kind;
    int      section;       // index into the list of section names (for every line after the first header)
    size_t   key_start;
    size_t   key_length;
    size_t   value_start;
    size_t   value_length;
    char     *replacement;  // the new text of the line, if it changes
} Line;

typedef struct {
    int    first_line;      // the entry line
    int    *lines;          // the entry line and its option lines
    int    num_lines;
    char   *title;
    int    number;          // the N of "EntryN", or -1
} Block;

static bool is_blank(char c) { return c == ' ' || c == '\t'; }

// Split the text into lines and find the key and value of each key line
static Line *parse_lines(const char *text, int *count, char ***sections, int *num_sections)
{
    int capacity = 64;
    Line *lines = malloc((size_t) capacity * sizeof(Line));
    *sections = NULL;
    *num_sections = 0;
    if (lines == NULL)
        return NULL;
    int n = 0;
    int section = -1;
    size_t position = 0;
    size_t total = strlen(text);
    while (position < total) {
        const char *eol = memchr(text + position, '\n', total - position);
        size_t length = eol != NULL ? (size_t) (eol - (text + position)) + 1 : total - position;
        if (n == capacity) {
            capacity *= 2;
            Line *grown = realloc(lines, (size_t) capacity * sizeof(Line));
            if (grown == NULL) {
                free(lines);
                return NULL;
            }
            lines = grown;
        }
        Line *line = &lines[n++];
        *line = (Line) { .start = position, .length = length, .kind = LINE_OTHER, .section = section };

        // the line without its ending
        size_t end = length;
        while (end > 0 && (text[position + end - 1] == '\n' || text[position + end - 1] == '\r'))
            end--;
        size_t begin = 0;
        while (begin < end && is_blank(text[position + begin]))
            begin++;
        const char *content = text + position + begin;
        size_t content_length = end - begin;

        if (content_length == 0 || content[0] == ';' || content[0] == '#') {
            position += length;
            continue;
        }
        if (content[0] == '[') {
            const char *close = memchr(content, ']', content_length);
            if (close != NULL) {
                size_t name_length = (size_t) (close - content) - 1;
                char **grown = realloc(*sections, (size_t) (*num_sections + 1) * sizeof(char *));
                if (grown != NULL) {
                    *sections = grown;
                    char *name = malloc(name_length + 1);
                    if (name != NULL) {
                        memcpy(name, content + 1, name_length);
                        name[name_length] = '\0';
                        (*sections)[*num_sections] = name;
                        section = (*num_sections)++;
                        line->kind = LINE_SECTION;
                        line->section = section;
                    }
                }
            }
            position += length;
            continue;
        }
        // key = value  (like the ini reader, the first '=' or ':' ends the key)
        size_t separator = 0;
        while (separator < content_length && content[separator] != '=' && content[separator] != ':')
            separator++;
        if (separator < content_length) {
            size_t key_end = separator;
            while (key_end > 0 && is_blank(content[key_end - 1]))
                key_end--;
            size_t value_begin = separator + 1;
            while (value_begin < content_length && is_blank(content[value_begin]))
                value_begin++;
            size_t value_end = content_length;
            for (size_t i = value_begin + 1; i < content_length; i++) {       // an inline comment: " ;" 
                if (content[i] == ';' && is_blank(content[i - 1])) {
                    value_end = i;
                    break;
                }
            }
            while (value_end > value_begin && is_blank(content[value_end - 1]))
                value_end--;
            line->kind = LINE_KEY;
            line->key_start = begin;
            line->key_length = key_end;
            line->value_start = begin + value_begin;
            line->value_length = value_end - value_begin;
        }
        position += length;
    }
    *count = n;
    return lines;
}

static bool key_is(const char *text, const Line *line, const char *name)
{
    return line->key_length == strlen(name) && !strncmp(text + line->start + line->key_start, name, line->key_length);
}

static bool key_has_dot(const char *text, const Line *line)
{
    return memchr(text + line->start + line->key_start, '.', line->key_length) != NULL;
}

// "Entry12" -> 12, anything else -> -1
static int entry_number(const char *text, const Line *line)
{
    const char *key = text + line->start + line->key_start;
    if (line->key_length < 6 || strncmp(key, "Entry", 5) != 0)
        return -1;
    int number = 0;
    size_t i = 5;
    for (; i < line->key_length && isdigit((unsigned char) key[i]); i++)
        number = number * 10 + (key[i] - '0');
    if (i == 5 || (i < line->key_length && key[i] != '.'))
        return -1;
    return number;
}

// An entry line needs a title, an icon and a command ("Title;icon;command"), and the command is not ":select"
static bool valid_entry(const char *value, size_t length, char **title)
{
    char *copy = malloc(length + 1);
    if (copy == NULL)
        return false;
    memcpy(copy, value, length);
    copy[length] = '\0';
    char *first = strchr(copy, ';');
    bool ok = false;
    if (first != NULL && first != copy) {
        char *icon = first + 1;
        while (*icon == ';')
            icon++;
        char *second = strchr(icon, ';');
        if (second != NULL && second != icon) {
            char *command = second + 1;
            ok = *command != '\0' && strcmp(command, ":select") != 0;
        }
    }
    if (ok) {
        *first = '\0';
        *title = copy;
        return true;
    }
    free(copy);
    return false;
}

// Make the text of a line again with a new value
static char *line_with_value(const char *text, const Line *line, const char *value)
{
    size_t before = line->value_start;
    size_t after_start = line->value_start + line->value_length;
    size_t after = line->length - after_start;
    char *out = malloc(before + strlen(value) + after + 1);
    if (out == NULL)
        return NULL;
    memcpy(out, text + line->start, before);
    strcpy(out + before, value);
    memcpy(out + before + strlen(value), text + line->start + after_start, after);
    out[before + strlen(value) + after] = '\0';
    return out;
}

// A copy of a line, with "EntryN" changed to "Entry<number>" when number >= 0
static char *line_renumbered(const char *text, const Line *line, int number)
{
    char *out = malloc(line->length + 16);
    if (out == NULL)
        return NULL;
    if (number < 0) {
        memcpy(out, text + line->start, line->length);
        out[line->length] = '\0';
        return out;
    }
    const char *key = text + line->start + line->key_start;
    size_t digits = 5;
    while (digits < line->key_length && isdigit((unsigned char) key[digits]))
        digits++;
    size_t prefix = line->key_start + 5;                      // up to and including "Entry"
    size_t suffix_start = line->key_start + digits;
    int written = snprintf(out, line->length + 16, "%.*s%d%.*s", (int) prefix, text + line->start, number,
                           (int) (line->length - suffix_start), text + line->start + suffix_start);
    if (written < 0) {
        free(out);
        return NULL;
    }
    return out;
}

static void free_blocks(Block *blocks, int count)
{
    for (int i = 0; i < count; i++) {
        free(blocks[i].lines);
        free(blocks[i].title);
    }
    free(blocks);
}

// The entries of the menu section called name, in file order. Returns the number found, or -1 on error.
static int find_blocks(const char *text, const Line *lines, int num_lines, char **sections, int num_sections,
                       const char *name, Block **out)
{
    *out = NULL;
    Block *blocks = NULL;
    int count = 0;
    Block *current = NULL;
    for (int i = 0; i < num_lines; i++) {
        const Line *line = &lines[i];
        if (line->kind == LINE_SECTION) {
            current = NULL;
            continue;
        }
        if (line->kind != LINE_KEY || line->section < 0 || line->section >= num_sections || strcmp(sections[line->section], name) != 0)
            continue;
        if (key_is(text, line, "Title"))
            continue;
        if (key_has_dot(text, line)) {                // an option of the most recent entry
            if (current != NULL) {
                int *grown = realloc(current->lines, (size_t) (current->num_lines + 1) * sizeof(int));
                if (grown == NULL) {
                    free_blocks(blocks, count);
                    return -1;
                }
                current->lines = grown;
                current->lines[current->num_lines++] = i;
            }
            continue;
        }
        char *title = NULL;
        if (!valid_entry(text + line->start + line->value_start, line->value_length, &title))
            continue;                                  // the program skips such a line: so do we (it stays where it is)
        Block *grown = realloc(blocks, (size_t) (count + 1) * sizeof(Block));
        if (grown == NULL) {
            free(title);
            free_blocks(blocks, count);
            return -1;
        }
        blocks = grown;
        current = &blocks[count++];
        *current = (Block) { .first_line = i, .title = title, .number = entry_number(text, line) };
        current->lines = malloc(sizeof(int));
        if (current->lines == NULL) {
            free_blocks(blocks, count - 1);
            free(title);
            return -1;
        }
        current->lines[0] = i;
        current->num_lines = 1;
    }
    *out = blocks;
    return count;
}

// The line ending (nothing, "\n" or "\r\n") of a piece of text
static size_t ending_length(const char *s, size_t length)
{
    if (length >= 2 && s[length - 2] == '\r' && s[length - 1] == '\n')
        return 2;
    return length >= 1 && s[length - 1] == '\n' ? 1 : 0;
}

// Give a moved line the line ending of the place it moves to (the last line of a file may have none)
static char *with_ending_of(char *line, const char *place, size_t place_length)
{
    if (line == NULL)
        return NULL;
    size_t length = strlen(line);
    size_t old_ending = ending_length(line, length);
    size_t new_ending = ending_length(place, place_length);
    char *out = malloc(length - old_ending + new_ending + 1);
    if (out == NULL) {
        free(line);
        return NULL;
    }
    memcpy(out, line, length - old_ending);
    memcpy(out + length - old_ending, place + place_length - new_ending, new_ending);
    out[length - old_ending + new_ending] = '\0';
    free(line);
    return out;
}

static int compare_ints(const void *a, const void *b)
{
    int x = *(const int *) a;
    int y = *(const int *) b;
    return (x > y) - (x < y);
}

// Reorder the entries of one menu section. Returns false on an error (out of memory).
static bool reorder_entries(const char *text, Line *lines, int num_lines, char **sections, int num_sections,
                            const char *menu, const char *const *titles, int num_titles)
{
    Block *blocks = NULL;
    int count = find_blocks(text, lines, num_lines, sections, num_sections, menu, &blocks);
    if (count < 0)
        return false;
    bool ok = true;
    if (count != num_titles || count < 2) {
        free_blocks(blocks, count);
        return true;                                    // does not fit what is on screen: leave this section alone
    }
    const char **block_titles = calloc((size_t) count, sizeof(char *));
    int *order = calloc((size_t) count, sizeof(int));
    int total = 0;
    for (int b = 0; b < count; b++)
        total += blocks[b].num_lines;
    int *slots = malloc((size_t) total * sizeof(int));
    if (block_titles == NULL || order == NULL || slots == NULL) {
        ok = false;
        goto done;
    }
    for (int b = 0; b < count; b++)
        block_titles[b] = blocks[b].title;
    layout_order(block_titles, count, titles, num_titles, order);

    bool changed = false;
    for (int k = 0; k < count; k++) {
        if (order[k] != k)
            changed = true;
    }
    if (!changed)
        goto done;

    // The lines of all blocks, in file order, are the places the reordered lines go to
    int s = 0;
    for (int b = 0; b < count; b++) {
        for (int l = 0; l < blocks[b].num_lines; l++)
            slots[s++] = blocks[b].lines[l];
    }
    qsort(slots, (size_t) total, sizeof(int), compare_ints);

    // If the entries are numbered 1, 2, 3 ... in file order, they are numbered again in the new order
    bool renumber = true;
    for (int b = 0; b < count; b++) {
        if (blocks[b].number != b + 1)
            renumber = false;
        for (int l = 1; l < blocks[b].num_lines; l++) {
            if (entry_number(text, &lines[blocks[b].lines[l]]) != b + 1)
                renumber = false;
        }
    }
    s = 0;
    for (int k = 0; k < count && ok; k++) {
        const Block *block = &blocks[order[k]];
        for (int l = 0; l < block->num_lines; l++) {
            Line *target = &lines[slots[s++]];
            free(target->replacement);
            target->replacement = with_ending_of(line_renumbered(text, &lines[block->lines[l]], renumber ? k + 1 : -1),
                                                 text + target->start, target->length);
            if (target->replacement == NULL)
                ok = false;
        }
    }
done:
    free(block_titles);
    free(order);
    free(slots);
    free_blocks(blocks, count);
    return ok;
}

// Make the Title= line of a menu section say `title`: change the value of the first Title= line, or add the
// line right under the first [section] header when there is none.
static bool set_title(const char *text, Line *lines, int num_lines, char **sections, int num_sections,
                      const char *menu, const char *title)
{
    for (int i = 0; i < num_lines; i++) {
        Line *line = &lines[i];
        if (line->kind != LINE_KEY || line->section < 0 || line->section >= num_sections ||
            strcmp(sections[line->section], menu) != 0 || !key_is(text, line, "Title"))
            continue;
        if (line->value_length == strlen(title) && !strncmp(text + line->start + line->value_start, title, line->value_length))
            return true;                                // already says this
        free(line->replacement);
        line->replacement = line_with_value(text, line, title);
        return line->replacement != NULL;
    }
    for (int i = 0; i < num_lines; i++) {
        Line *line = &lines[i];
        if (line->kind != LINE_SECTION || line->section < 0 || line->section >= num_sections ||
            strcmp(sections[line->section], menu) != 0)
            continue;
        size_t ending = ending_length(text + line->start, line->length);
        size_t body = line->length - ending;
        const char *newline = ending == 2 ? "\r\n" : "\n";
        size_t size = body + strlen(newline) + 6 + strlen(title) + (ending != 0 ? ending : 0) + 1;
        char *out = malloc(size);
        if (out == NULL)
            return false;
        int written = snprintf(out, size, "%.*s%sTitle=%s%s", (int) body, text + line->start, newline, title,
                               ending != 0 ? newline : "");
        if (written < 0) {
            free(out);
            return false;
        }
        free(line->replacement);
        line->replacement = out;
        return true;
    }
    return true;                                        // no such section: nothing to do
}

char *confwrite_transform(const char *text, int num_rows, const char *const *menu_names,
                          const char *const *const *tiles, const int *num_tiles, const char *const *titles)
{
    int num_lines = 0;
    int num_sections = 0;
    char **sections = NULL;
    Line *lines = parse_lines(text, &num_lines, &sections, &num_sections);
    if (lines == NULL)
        return NULL;
    char *result = NULL;
    bool ok = true;

    // The Row lines of the [Rows] section: the menus of the rows on screen go in the new order into the places
    // of those Row lines (a Row line that names a menu the program doesn't show stays as it is)
    int *slots = calloc((size_t) (num_rows > 0 ? num_rows : 1), sizeof(int));
    bool *used = calloc((size_t) (num_lines > 0 ? num_lines : 1), sizeof(bool));
    if (slots == NULL || used == NULL)
        ok = false;
    int found = 0;
    for (int r = 0; r < num_rows && ok; r++) {
        int slot = -1;
        for (int i = 0; i < num_lines && slot < 0; i++) {
            const Line *line = &lines[i];
            if (line->kind != LINE_KEY || used[i] || line->section < 0 || strcmp(sections[line->section], "Rows") != 0)
                continue;
            const char *key = text + line->start + line->key_start;
            if (line->key_length < 4 || strncmp(key, "Row", 3) != 0 || !isdigit((unsigned char) key[3]))
                continue;
            if (line->value_length == strlen(menu_names[r]) && !strncmp(text + line->start + line->value_start, menu_names[r], line->value_length))
                slot = i;
        }
        if (slot < 0) {
            ok = false;                         // a row on screen that is not in the file: the file is not what we expect
            break;
        }
        used[slot] = true;
        slots[found++] = slot;
    }
    if (ok) {
        // the places in file order, the names in screen order
        for (int a = 0; a < found; a++) {
            for (int b = a + 1; b < found; b++) {
                if (slots[b] < slots[a]) {
                    int t = slots[a];
                    slots[a] = slots[b];
                    slots[b] = t;
                }
            }
        }
        for (int r = 0; r < found && ok; r++) {
            lines[slots[r]].replacement = line_with_value(text, &lines[slots[r]], menu_names[r]);
            if (lines[slots[r]].replacement == NULL)
                ok = false;
        }
    }
    for (int r = 0; r < num_rows && ok; r++)
        ok = reorder_entries(text, lines, num_lines, sections, num_sections, menu_names[r], tiles[r], num_tiles[r]);
    for (int r = 0; r < num_rows && ok && titles != NULL; r++) {
        if (titles[r] != NULL)
            ok = set_title(text, lines, num_lines, sections, num_sections, menu_names[r], titles[r]);
    }

    if (ok) {
        size_t size = 1;
        for (int i = 0; i < num_lines; i++)
            size += lines[i].replacement != NULL ? strlen(lines[i].replacement) : lines[i].length;
        result = malloc(size);
        if (result != NULL) {
            char *write = result;
            for (int i = 0; i < num_lines; i++) {
                if (lines[i].replacement != NULL) {
                    size_t length = strlen(lines[i].replacement);
                    memcpy(write, lines[i].replacement, length);
                    write += length;
                }
                else {
                    memcpy(write, text + lines[i].start, lines[i].length);
                    write += lines[i].length;
                }
            }
            *write = '\0';
        }
    }
    for (int i = 0; i < num_lines; i++)
        free(lines[i].replacement);
    for (int i = 0; i < num_sections; i++)
        free(sections[i]);
    free(sections);
    free(lines);
    free(slots);
    free(used);
    return result;
}

// ---- files ----

static char *read_whole_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return NULL;
    size_t capacity = 8192;
    size_t length = 0;
    char *buffer = malloc(capacity);
    while (buffer != NULL) {
        size_t got = fread(buffer + length, 1, capacity - length - 1, file);
        length += got;
        if (got == 0 || ferror(file))
            break;
        if (length + 1 >= capacity) {
            char *grown = realloc(buffer, capacity * 2);
            if (grown == NULL) {
                free(buffer);
                buffer = NULL;
                break;
            }
            buffer = grown;
            capacity *= 2;
        }
    }
    bool bad = ferror(file) != 0;
    fclose(file);
    if (buffer == NULL || bad) {
        free(buffer);
        return NULL;
    }
    buffer[length] = '\0';
    *size = length;
    return buffer;
}

static bool write_whole_file(const char *path, const char *data, size_t size, bool must_be_new)
{
    FILE *file = fopen(path, must_be_new ? "wbx" : "wb");
    if (file == NULL)
        return false;
    bool ok = fwrite(data, 1, size, file) == size;
    if (fclose(file) != 0)
        ok = false;
    if (!ok)
        remove(path);
    return ok;
}

// Replace the file `target` (whose current text is `original`) by `updated`, safely:
// a copy of the original is kept as <file>.bak (the first time only), and the new text is written to a
// temporary file that then replaces the real one in a single step.
static bool replace_file(const char *target, const char *original, size_t size, const char *updated)
{
    if (strcmp(original, updated) == 0)
        return true;
    char backup[PATH_MAX + 8];
    char temporary[PATH_MAX + 8];
    if (snprintf(backup, sizeof(backup), "%s.bak", target) >= (int) sizeof(backup) ||
        snprintf(temporary, sizeof(temporary), "%s.tmp", target) >= (int) sizeof(temporary))
        return false;
    struct stat info;
    bool have_mode = stat(target, &info) == 0;
    write_whole_file(backup, original, size, true);   // only the first time: an existing .bak is kept
    bool ok = write_whole_file(temporary, updated, strlen(updated), false);
    if (ok && have_mode)
        chmod(temporary, info.st_mode & 07777);
#ifdef _WIN32
    if (ok)
        remove(target);
#endif
    if (ok && rename(temporary, target) != 0) {
        remove(temporary);
        ok = false;
    }
    return ok;
}

// Read a config file (following a link to where it really is). Returns the text (free it), or NULL.
static char *read_config_text(const char *path, char *resolved, const char **target, size_t *size)
{
    *target = path;
#ifndef _WIN32
    if (realpath(path, resolved) != NULL)               // a config file that is a link is changed where it really is
        *target = resolved;
#else
    (void) resolved;
#endif
    char *text = read_whole_file(*target, size);
    if (text != NULL && memchr(text, '\0', *size) != NULL) {        // not a text file
        free(text);
        return NULL;
    }
    return text;
}

bool confwrite_save(const char *path, int num_rows, const char *const *menu_names,
                    const char *const *const *tiles, const int *num_tiles, const char *const *titles)
{
    char resolved[PATH_MAX];
    const char *target = path;
    size_t size = 0;
    char *original = read_config_text(path, resolved, &target, &size);
    if (original == NULL)
        return false;
    char *updated = confwrite_transform(original, num_rows, menu_names, tiles, num_tiles, titles);
    bool ok = updated != NULL && replace_file(target, original, size, updated);
    free(original);
    free(updated);
    return ok;
}

// ---- Changing one setting ----

static bool same_name(const char *a, size_t a_length, const char *b)
{
    if (a_length != strlen(b))
        return false;
    for (size_t i = 0; i < a_length; i++) {
        if (tolower((unsigned char) a[i]) != tolower((unsigned char) b[i]))
            return false;
    }
    return true;
}

char *confwrite_set_transform(const char *text, const char *section, const char *key, const char *value)
{
    if (text == NULL || section == NULL || key == NULL || value == NULL || key[0] == '\0' || section[0] == '\0')
        return NULL;
    if (strpbrk(section, "\r\n[]") || strpbrk(key, "\r\n=") || strpbrk(value, "\r\n"))
        return NULL;
    size_t length = strlen(text);
    const char *eol = strstr(text, "\r\n") != NULL ? "\r\n" : "\n";

    bool in_section = false;
    bool found_section = false;
    long insert_at = -1;                // where a new line goes: just after the last setting of the section
    long key_start = -1, key_end = -1;  // the line to replace (its text, without the line break)
    size_t key_next = 0;                // where the line after it begins

    size_t pos = 0;
    while (pos < length) {
        size_t line_start = pos;
        size_t line_end = pos;
        while (line_end < length && text[line_end] != '\n')
            line_end++;
        size_t next = line_end < length ? line_end + 1 : line_end;
        size_t text_end = line_end;
        if (text_end > line_start && text[text_end - 1] == '\r')
            text_end--;
        size_t a = line_start;
        while (a < text_end && is_blank(text[a]))
            a++;
        size_t b = text_end;
        while (b > a && is_blank(text[b - 1]))
            b--;

        if (a < b && text[a] == '[') {
            const char *close = memchr(text + a, ']', b - a);
            if (close != NULL) {
                size_t name_start = a + 1;
                size_t name_end = (size_t) (close - text);
                while (name_start < name_end && is_blank(text[name_start]))
                    name_start++;
                while (name_end > name_start && is_blank(text[name_end - 1]))
                    name_end--;
                in_section = same_name(text + name_start, name_end - name_start, section);
                if (in_section) {
                    found_section = true;
                    insert_at = (long) next;
                }
            }
        }
        else if (in_section && a < b && text[a] != '#' && text[a] != ';') {
            insert_at = (long) next;
            const char *equals = memchr(text + a, '=', b - a);
            if (equals != NULL) {
                size_t name_end = (size_t) (equals - text);
                while (name_end > a && is_blank(text[name_end - 1]))
                    name_end--;
                if (same_name(text + a, name_end - a, key)) {
                    key_start = (long) a;
                    key_end = (long) text_end;
                    key_next = next;
                }
            }
        }
        pos = next;
    }

    size_t line_length = strlen(key) + 1 + strlen(value);
    char *out = malloc(length + line_length + strlen(section) + 16);
    if (out == NULL)
        return NULL;
    if (key_start >= 0) {                                               // change the value on its line
        size_t used = (size_t) key_start;
        memcpy(out, text, used);
        used += (size_t) sprintf(out + used, "%s=%s", key, value);
        memcpy(out + used, text + key_end, length - (size_t) key_end);
        used += length - (size_t) key_end;
        out[used] = '\0';
        (void) key_next;
    }
    else if (found_section) {                                           // add it at the end of the section
        size_t at = (size_t) insert_at;
        memcpy(out, text, at);
        size_t used = at;
        if (at > 0 && text[at - 1] != '\n')
            used += (size_t) sprintf(out + used, "%s", eol);
        used += (size_t) sprintf(out + used, "%s=%s%s", key, value, eol);
        memcpy(out + used, text + at, length - at);
        used += length - at;
        out[used] = '\0';
    }
    else {                                                              // a new section at the end of the file
        memcpy(out, text, length);
        size_t used = length;
        if (length > 0 && text[length - 1] != '\n')
            used += (size_t) sprintf(out + used, "%s", eol);
        if (length > 0)
            used += (size_t) sprintf(out + used, "%s", eol);
        used += (size_t) sprintf(out + used, "[%s]%s%s=%s%s", section, eol, key, value, eol);
        out[used] = '\0';
    }
    return out;
}

bool confwrite_set(const char *path, const char *section, const char *key, const char *value)
{
    char resolved[PATH_MAX];
    const char *target = path;
    size_t size = 0;
    char *original = path != NULL ? read_config_text(path, resolved, &target, &size) : NULL;
    if (original == NULL)
        return false;
    char *updated = confwrite_set_transform(original, section, key, value);
    bool ok = updated != NULL && replace_file(target, original, size, updated);
    free(original);
    free(updated);
    return ok;
}

// The value on a line "Key = Value" starting at pos (the text after the =), without the blanks around it
static void copy_value(const char *text, size_t eq, size_t end, char *out, size_t size)
{
    if (out == NULL || size == 0)
        return;
    size_t a = eq + 1;
    while (a < end && is_blank(text[a]))
        a++;
    size_t b = end;
    while (b > a && is_blank(text[b - 1]))
        b--;
    size_t n = b - a;
    if (n >= size)
        n = size - 1;
    memcpy(out, text + a, n);
    out[n] = '\0';
}

char *confwrite_comment_transform(const char *text, const char *section, const char *key, bool commented,
                                  const char *fallback, char *value_out, size_t value_size)
{
    if (text == NULL || section == NULL || key == NULL || fallback == NULL || key[0] == '\0' || section[0] == '\0')
        return NULL;
    if (strpbrk(section, "\r\n[]") || strpbrk(key, "\r\n=") || strpbrk(fallback, "\r\n"))
        return NULL;
    if (value_out != NULL && value_size > 0)
        value_out[0] = '\0';
    size_t length = strlen(text);
    const char *eol = strstr(text, "\r\n") != NULL ? "\r\n" : "\n";

    bool in_section = false, found_section = false;
    long insert_at = -1;
    long active_a = -1;                         // where the active line begins (-1: none)
    long commented_a = -1, commented_key = -1;  // the commented line: where its # begins, and where the key begins
    char active_value[512] = "", commented_value[512] = "";

    size_t pos = 0;
    while (pos < length) {
        size_t line_start = pos, line_end = pos;
        while (line_end < length && text[line_end] != '\n')
            line_end++;
        size_t next = line_end < length ? line_end + 1 : line_end;
        size_t text_end = line_end;
        if (text_end > line_start && text[text_end - 1] == '\r')
            text_end--;
        size_t a = line_start;
        while (a < text_end && is_blank(text[a]))
            a++;
        size_t b = text_end;
        while (b > a && is_blank(text[b - 1]))
            b--;

        if (a < b && text[a] == '[') {
            const char *close = memchr(text + a, ']', b - a);
            if (close != NULL) {
                size_t name_start = a + 1, name_end = (size_t) (close - text);
                while (name_start < name_end && is_blank(text[name_start]))
                    name_start++;
                while (name_end > name_start && is_blank(text[name_end - 1]))
                    name_end--;
                in_section = same_name(text + name_start, name_end - name_start, section);
                if (in_section) {
                    found_section = true;
                    insert_at = (long) next;
                }
            }
        }
        else if (in_section && a < b) {
            bool is_comment = text[a] == '#' || text[a] == ';';
            size_t c = a;
            if (is_comment) {
                while (c < b && (text[c] == '#' || text[c] == ';' || is_blank(text[c])))
                    c++;
            }
            const char *equals = c < b ? memchr(text + c, '=', b - c) : NULL;
            if (equals != NULL) {
                size_t name_end = (size_t) (equals - text);
                while (name_end > c && is_blank(text[name_end - 1]))
                    name_end--;
                if (same_name(text + c, name_end - c, key)) {
                    size_t eq = (size_t) (equals - text);
                    if (is_comment) {
                        commented_a = (long) a;
                        commented_key = (long) c;
                        copy_value(text, eq, b, commented_value, sizeof(commented_value));
                    }
                    else {
                        active_a = (long) a;
                        copy_value(text, eq, b, active_value, sizeof(active_value));
                    }
                }
            }
            if (!is_comment)
                insert_at = (long) next;
        }
        pos = next;
    }

    char *out = malloc(length + strlen(key) + strlen(fallback) + strlen(section) + 32);
    if (out == NULL)
        return NULL;
    const char *shown = "";
    if (active_a >= 0) {                                    // the line is on
        shown = active_value;
        if (commented) {                                    // switch it off: a # in front of it
            size_t at = (size_t) active_a;
            memcpy(out, text, at);
            out[at] = '#';
            memcpy(out + at + 1, text + at, length - at);
            out[length + 1] = '\0';
        }
        else
            memcpy(out, text, length + 1);
    }
    else if (commented_a >= 0) {                            // the line is off
        shown = commented_value;
        if (!commented) {                                   // switch it on: take the # (and the blanks after it) away
            size_t at = (size_t) commented_a, key_at = (size_t) commented_key;
            memcpy(out, text, at);
            memcpy(out + at, text + key_at, length - key_at + 1);
        }
        else
            memcpy(out, text, length + 1);
    }
    else if (!commented) {                                  // no such line: add it
        shown = fallback;
        if (found_section) {
            size_t at = (size_t) insert_at;
            memcpy(out, text, at);
            size_t used = at;
            if (at > 0 && text[at - 1] != '\n')
                used += (size_t) sprintf(out + used, "%s", eol);
            used += (size_t) sprintf(out + used, "%s=%s%s", key, fallback, eol);
            memcpy(out + used, text + at, length - at);
            used += length - at;
            out[used] = '\0';
        }
        else {
            memcpy(out, text, length);
            size_t used = length;
            if (length > 0 && text[length - 1] != '\n')
                used += (size_t) sprintf(out + used, "%s", eol);
            if (length > 0)
                used += (size_t) sprintf(out + used, "%s", eol);
            used += (size_t) sprintf(out + used, "[%s]%s%s=%s%s", section, eol, key, fallback, eol);
            out[used] = '\0';
        }
    }
    else
        memcpy(out, text, length + 1);
    if (value_out != NULL && value_size > 0)
        snprintf(value_out, value_size, "%s", shown);
    return out;
}

bool confwrite_set_commented(const char *path, const char *section, const char *key, bool commented,
                             const char *fallback, char *value_out, size_t value_size)
{
    char resolved[PATH_MAX];
    const char *target = path;
    size_t size = 0;
    char *original = path != NULL ? read_config_text(path, resolved, &target, &size) : NULL;
    if (original == NULL)
        return false;
    char *updated = confwrite_comment_transform(original, section, key, commented, fallback, value_out, value_size);
    bool ok = updated != NULL && replace_file(target, original, size, updated);
    free(original);
    free(updated);
    return ok;
}

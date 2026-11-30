// Translations: the program's text is written in English in the code, and a language file
// (lang/es.ini, lang/fr.ini ...) gives the same text in another language.
// Include this header anywhere text is shown.
#ifndef LANG_H
#define LANG_H

#include <stddef.h>
#include <time.h>

typedef struct {
    char code[24];      // "es", "fr", "pt_BR" (the file name without .ini)
    char name[64];      // "Español" (from the file's @name= line)
} LangInfo;

// Load a language. setting is a code like "es", or NULL / "" / "System" to follow the computer's language.
// Anything that cannot be found falls back to English. Call again to switch.
void lang_init(const char *setting, const char *exe_path);
void lang_free(void);

// The translation of an English text (the same text comes back when there is none)
const char *tr(const char *english);

// Like tr(), for hint lines made of pieces separated by wide gaps ("Enter: Select          Back: Cancel"):
// each piece is translated on its own. The result stays valid for the next few calls.
const char *tr_hint(const char *english);

// All languages found (English first, then the others by name). Fills *count.
const LangInfo *lang_list(int *count);
// The name of a language code, or NULL if there is no such language
const char *lang_name(const char *code);
// The name of the language the computer itself uses (what "System Default" gives), "English" if there is no translation for it
const char *lang_system_name(void);
// The code of the language in use now
const char *lang_current(void);

// strftime, with the weekday and month names (%A %a %B %b) written in the language in use
size_t lang_strftime(char *out, size_t size, const char *format, const struct tm *info);

#endif

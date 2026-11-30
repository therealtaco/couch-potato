// Audio: reads and changes the volume of the default output by running wpctl or pactl.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <SDL.h>
#include "launcher.h"
#include <launcher_config.h>
#include "debug.h"
#include "audio.h"

#ifdef __unix__

typedef enum { BACKEND_UNKNOWN, BACKEND_NONE, BACKEND_WPCTL, BACKEND_PACTL } Backend;
static Backend backend = BACKEND_UNKNOWN;

// Run a shell command. Its output (stdout and stderr) goes into out, if given.
// Returns true if the command exited with status 0.
static bool run(const char *command, char *out, size_t size)
{
    if (out != NULL && size > 0)
        out[0] = '\0';
    FILE *pipe = popen(command, "r");
    if (pipe == NULL)
        return false;
    char buffer[256];
    size_t used = 0;
    while (fgets(buffer, sizeof(buffer), pipe) != NULL) {
        size_t length = strlen(buffer);
        if (out != NULL && used + length < size) {
            memcpy(out + used, buffer, length + 1);
            used += length;
        }
    }
    int status = pclose(pipe);
    return status == 0;
}

static void detect(void)
{
    if (backend != BACKEND_UNKNOWN)
        return;
    if (run("command -v wpctl >/dev/null 2>&1", NULL, 0))
        backend = BACKEND_WPCTL;
    else if (run("command -v pactl >/dev/null 2>&1", NULL, 0))
        backend = BACKEND_PACTL;
    else
        backend = BACKEND_NONE;
    log_debug("Audio backend: %s", backend == BACKEND_WPCTL ? "wpctl" : backend == BACKEND_PACTL ? "pactl" : "none found");
}

bool audio_available(void)
{
    detect();
    return backend == BACKEND_WPCTL || backend == BACKEND_PACTL;
}

static int clamp_percent(long value)
{
    return value < 0 ? 0 : value > 100 ? 100 : (int) value;
}

bool audio_get(int *percent, bool *muted)
{
    if (!audio_available())
        return false;
    char out[512];

    if (backend == BACKEND_WPCTL) {
        // "Volume: 0.45"  or  "Volume: 0.45 [MUTED]"
        if (!run("wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>&1", out, sizeof(out)))
            return false;
        char *start = strstr(out, "Volume:");
        if (start == NULL)
            return false;
        char *end = NULL;
        double value = strtod(start + strlen("Volume:"), &end);
        if (end == start + strlen("Volume:"))
            return false;
        *percent = clamp_percent((long) (value * 100.0 + 0.5));
        *muted = strstr(out, "[MUTED]") != NULL;
        return true;
    }

    // pactl: "Volume: front-left: 29491 /  45% / -20.00 dB, front-right: ..."
    if (!run("pactl get-sink-volume @DEFAULT_SINK@ 2>&1", out, sizeof(out)))
        return false;
    char *sign = strchr(out, '%');
    if (sign == NULL)
        return false;
    char *digits = sign;
    while (digits > out && isdigit((unsigned char) digits[-1]))
        digits--;
    if (digits == sign)
        return false;
    *percent = clamp_percent(strtol(digits, NULL, 10));

    // "Mute: yes" or "Mute: no"
    if (!run("pactl get-sink-mute @DEFAULT_SINK@ 2>&1", out, sizeof(out)))
        return false;
    *muted = strstr(out, "yes") != NULL;
    return true;
}

bool audio_set_volume(int percent)
{
    if (!audio_available())
        return false;
    char command[128];
    snprintf(command, sizeof(command),
        backend == BACKEND_WPCTL ? "wpctl set-volume @DEFAULT_AUDIO_SINK@ %d%% >/dev/null 2>&1"
                                 : "pactl set-sink-volume @DEFAULT_SINK@ %d%% >/dev/null 2>&1",
        clamp_percent(percent));
    return run(command, NULL, 0);
}

bool audio_toggle_mute(void)
{
    if (!audio_available())
        return false;
    return run(backend == BACKEND_WPCTL ? "wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle >/dev/null 2>&1"
                                        : "pactl set-sink-mute @DEFAULT_SINK@ toggle >/dev/null 2>&1", NULL, 0);
}

// Only plain characters are put into a shell command
static bool safe_id(const char *id)
{
    if (id == NULL || *id == '\0')
        return false;
    for (const char *c = id; *c != '\0'; c++) {
        if (!isalnum((unsigned char) *c) && *c != '_' && *c != '-' && *c != '.' && *c != ':' && *c != '+')
            return false;
    }
    return true;
}

static void trim_end(char *text)
{
    size_t length = strlen(text);
    while (length > 0 && isspace((unsigned char) text[length - 1]))
        text[--length] = '\0';
}

// wpctl status lists the outputs like this (the one that is used has a star in front):
//  ├─ Sinks:
//  │  *   52. Built-in Audio Analog Stereo        [vol: 0.40]
//  │      53. HDMI / DisplayPort                  [vol: 1.00]
//  │
//  ├─ Sink endpoints:
static int devices_wpctl(AudioDevice *out, int max)
{
    static char text[16384];
    if (!run("wpctl status 2>/dev/null", text, sizeof(text)))
        return 0;
    int count = 0;
    bool in_sinks = false;
    for (char *line = strtok(text, "\n"); line != NULL; line = strtok(NULL, "\n")) {
        if (!in_sinks) {
            in_sinks = strstr(line, "Sinks:") != NULL;
            continue;
        }
        if (strstr(line, "\xE2\x94\x9C\xE2\x94\x80") != NULL || strstr(line, "\xE2\x94\x94\xE2\x94\x80") != NULL)
            break;                                          // the next heading
        const char *p = line;
        while (*p != '\0' && !isalnum((unsigned char) *p) && *p != '*')
            p++;
        bool is_default = false;
        if (*p == '*') {
            is_default = true;
            p++;
        }
        while (*p == ' ')
            p++;
        if (!isdigit((unsigned char) *p))
            continue;
        char id[16];
        size_t n = 0;
        while (isdigit((unsigned char) *p) && n < sizeof(id) - 1)
            id[n++] = *p++;
        id[n] = '\0';
        if (*p != '.')
            continue;
        p++;
        while (*p == ' ')
            p++;
        char name[96];
        snprintf(name, sizeof(name), "%s", p);
        char *cut = strstr(name, " [vol");
        if (cut != NULL)
            *cut = '\0';
        trim_end(name);
        if (count < max) {
            snprintf(out[count].id, sizeof(out[count].id), "%s", id);
            snprintf(out[count].name, sizeof(out[count].name), "%s", name);
            out[count].is_default = is_default;
            count++;
        }
    }
    return count;
}

static int devices_pactl(AudioDevice *out, int max)
{
    static char text[16384];
    char default_name[96] = "";
    char buffer[96];
    if (run("pactl get-default-sink 2>/dev/null", buffer, sizeof(buffer))) {
        trim_end(buffer);
        snprintf(default_name, sizeof(default_name), "%s", buffer);
    }
    if (!run("pactl list sinks 2>/dev/null", text, sizeof(text)))
        return 0;
    int count = 0;
    for (char *line = strtok(text, "\n"); line != NULL; line = strtok(NULL, "\n")) {
        while (*line == ' ' || *line == '\t')
            line++;
        if (!strncmp(line, "Name: ", 6) && count < max) {
            out[count] = (AudioDevice) { { 0 }, { 0 }, false };
            snprintf(out[count].id, sizeof(out[count].id), "%s", line + 6);
            snprintf(out[count].name, sizeof(out[count].name), "%s", line + 6);
            out[count].is_default = !strcmp(out[count].id, default_name);
            count++;
        }
        else if (!strncmp(line, "Description: ", 13) && count > 0)
            snprintf(out[count - 1].name, sizeof(out[count - 1].name), "%s", line + 13);
    }
    return count;
}

int audio_devices(AudioDevice *out, int max)
{
    if (!audio_available() || max <= 0)
        return 0;
    return backend == BACKEND_WPCTL ? devices_wpctl(out, max) : devices_pactl(out, max);
}

bool audio_set_default(const char *id)
{
    if (!audio_available() || !safe_id(id))
        return false;
    char command[160];
    snprintf(command, sizeof(command),
        backend == BACKEND_WPCTL ? "wpctl set-default %s >/dev/null 2>&1" : "pactl set-default-sink '%s' >/dev/null 2>&1", id);
    return run(command, NULL, 0);
}

#else   // not Linux: the volume panel just reports that there is no audio control

bool audio_available(void) { return false; }
bool audio_get(int *percent, bool *muted) { (void) percent; (void) muted; return false; }
bool audio_set_volume(int percent) { (void) percent; return false; }
bool audio_toggle_mute(void) { return false; }
int audio_devices(AudioDevice *out, int max) { (void) out; (void) max; return 0; }
bool audio_set_default(const char *id) { (void) id; return false; }

#endif

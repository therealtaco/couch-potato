// NordVPN: runs the "nordvpn" program in the background and reads its answers.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <strings.h>
#include <SDL.h>
#include "sound.h"
#include "launcher.h"
#include <launcher_config.h>
#include "debug.h"
#include "nord.h"

extern Config config;

#ifdef __unix__

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#ifndef NORD_STATUS_TIMEOUT_MS
#define NORD_STATUS_TIMEOUT_MS 10000     // a command that takes longer than this is stopped
#endif
#ifndef NORD_ACTION_TIMEOUT_MS
#define NORD_ACTION_TIMEOUT_MS 60000
#endif
#ifndef NORD_ERROR_SHOWN_MS
#define NORD_ERROR_SHOWN_MS 8000        // how long an error stays on screen
#endif
#define OUTPUT_SIZE 4096

typedef enum { JOB_NONE, JOB_STATUS, JOB_CONNECT, JOB_DISCONNECT } JobKind;

typedef struct {
    JobKind kind;
    pid_t pid;
    int fd;                     // where the program's output comes from
    bool eof;
    Uint32 started;
    char output[OUTPUT_SIZE];
    size_t used;
} Job;

static Job job = { .kind = JOB_NONE, .pid = -1, .fd = -1 };
static NordState state = NORD_UNKNOWN;
static char error_text[96] = "";
static Uint32 error_since = 0;
static bool changed = false;
static bool refresh_after = false;      // a connect/disconnect just finished, so read the status next
static JobKind pending = JOB_NONE;      // a connect/disconnect asked for while another command was still running

// ---- The VPN programs we know. Each one is a few shell commands, run with "sh -c" in the background. ----
typedef struct {
    const char *id;             // what [Network] Vpn= calls it
    const char *name;           // what the screen calls it
    const char *detect;         // succeeds if it is installed
    const char *status;
    const char *connect;
    const char *disconnect;
} Provider;

// NetworkManager (nmcli): any VPN or WireGuard connection saved there. The name of the one to use comes from
// [Network] VpnConnection (the first one if it is not set) and arrives in $COUCH_VPN_CONNECTION.
#define NM_LIST "nmcli -t -f NAME,TYPE connection show | awk -F: '$2==\"vpn\"||$2==\"wireguard\"{print $1}'"
static const Provider providers[] = {
    { "nordvpn", "NordVPN",
      "command -v nordvpn",
      "nordvpn status",
      "nordvpn connect",
      "nordvpn disconnect" },
    { "expressvpn", "ExpressVPN",
      "command -v expressvpnctl || command -v expressvpn",
      "if command -v expressvpnctl >/dev/null 2>&1; then expressvpnctl get connectionstate; else expressvpn status; fi",
      "if command -v expressvpnctl >/dev/null 2>&1; then expressvpnctl connect; else expressvpn connect; fi",
      "if command -v expressvpnctl >/dev/null 2>&1; then expressvpnctl disconnect; else expressvpn disconnect; fi" },
    { "protonvpn", "Proton VPN",
      "command -v protonvpn || command -v protonvpn-cli",
      "if command -v protonvpn >/dev/null 2>&1; then protonvpn status; else protonvpn-cli status; fi",
      "if command -v protonvpn >/dev/null 2>&1; then protonvpn connect --fastest || protonvpn connect; else protonvpn-cli connect --fastest; fi",
      "if command -v protonvpn >/dev/null 2>&1; then protonvpn disconnect; else protonvpn-cli disconnect; fi" },
    { "networkmanager", "VPN",
      "command -v nmcli && [ -n \"$(" NM_LIST ")\" ]",
      "if nmcli -t -f TYPE connection show --active | grep -qE '^(vpn|wireguard)$'; then echo 'Status: Connected'; "
      "else echo 'Status: Disconnected'; fi",
      "n=\"$COUCH_VPN_CONNECTION\"; [ -n \"$n\" ] || n=$(" NM_LIST " | head -n 1); nmcli connection up id \"$n\"",
      "nmcli -t -f NAME,TYPE,STATE connection show --active | awk -F: '$2==\"vpn\"||$2==\"wireguard\"{print $1}' | "
      "while IFS= read -r n; do nmcli connection down id \"$n\"; done" },
};
#define NUM_PROVIDERS ((int) (sizeof(providers) / sizeof(providers[0])))

#define PROVIDER_UNCHECKED (-2)
#define PROVIDER_NONE      (-1)
static int provider = PROVIDER_UNCHECKED;          // which of the above is used

static bool provider_present(int i)
{
    char command[1200];
    snprintf(command, sizeof(command), "(%s) >/dev/null 2>&1", providers[i].detect);
    return system(command) == 0;
}

static int pick_provider(void)
{
    const char *mode = config.vpn_mode;
    if (mode != NULL && mode[0] != '\0' && strcasecmp(mode, "auto") != 0) {
        if (!strcasecmp(mode, "off") || !strcasecmp(mode, "none") || !strcasecmp(mode, "false") || !strcasecmp(mode, "no") ||
            !strcasecmp(mode, "disabled"))
            return PROVIDER_NONE;
        for (int i = 0; i < NUM_PROVIDERS; i++) {
            if (!strcasecmp(mode, providers[i].id) || (!strcasecmp(mode, "nm") && !strcmp(providers[i].id, "networkmanager")))
                return provider_present(i) ? i : PROVIDER_NONE;
        }
        log_error("Unknown [Network] Vpn '%s': use Auto, Off, NordVPN, ExpressVPN, ProtonVPN or NetworkManager", mode);
    }
    for (int i = 0; i < NUM_PROVIDERS; i++) {
        if (provider_present(i))
            return i;
    }
    return PROVIDER_NONE;
}

bool nord_installed(void)
{
    if (provider == PROVIDER_UNCHECKED)
        provider = pick_provider();
    return provider >= 0;
}

// Look again (the network panel just opened): a VPN may have been installed since the launcher started
void nord_recheck(void)
{
    if (job.kind == JOB_NONE && pending == JOB_NONE) {
        int before = provider;
        provider = PROVIDER_UNCHECKED;
        nord_installed();
        if (provider != before) {
            state = NORD_UNKNOWN;
            changed = true;
        }
    }
}

const char *nord_name(void)
{
    if (config.vpn_name != NULL && config.vpn_name[0] != '\0')
        return config.vpn_name;
    return nord_installed() ? providers[provider].name : "VPN";
}

static const char *command_for(JobKind kind)
{
    if (!nord_installed())
        return "false";
    return kind == JOB_STATUS ? providers[provider].status :
           kind == JOB_CONNECT ? providers[provider].connect : providers[provider].disconnect;
}

// Start a program in the background. Its output (stdout and stderr) can be read from job.fd later.
static bool start_job(JobKind kind, const char *command)
{
    if (job.kind != JOB_NONE)
        return false;
    int fds[2];
    if (pipe(fds) != 0)
        return false;
    setenv("COUCH_VPN_CONNECTION", config.vpn_connection != NULL ? config.vpn_connection : "", 1);     // for NetworkManager

    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return false;
    }
    if (pid == 0) {
        // Child: only simple calls are safe here, then become "sh -c command"
        setpgid(0, 0);
        int null = open("/dev/null", O_RDONLY);
        if (null >= 0)
            dup2(null, STDIN_FILENO);
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        execl("/bin/sh", "sh", "-c", command, (char *) NULL);
        _exit(127);
    }
    setpgid(pid, pid);                  // (also done in the child, in case this runs first)
    close(fds[1]);
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL, 0) | O_NONBLOCK);
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);

    job = (Job) { .kind = kind, .pid = pid, .fd = fds[0], .started = SDL_GetTicks() };
    changed = true;                     // "busy" just changed
    log_debug("NordVPN: started '%s'", command);
    return true;
}

// The program prints spinners, colors and carriage returns. Keep only plain text, one line per line.
static void clean_output(char *text)
{
    char *out = text;
    for (const char *in = text; *in != '\0'; in++) {
        if (*in == '\033') {                                // skip a color code: ESC [ ... letter
            in++;
            if (*in == '[') {
                in++;
                while (*in != '\0' && !isalpha((unsigned char) *in))
                    in++;
            }
            if (*in == '\0')
                break;
            continue;
        }
        if (*in == '\r' || *in == '\n')
            *out++ = '\n';
        else if (*in >= ' ' && *in <= '~')
            *out++ = *in;
    }
    *out = '\0';
}

// The last line that has something on it, without leading spinner characters or spaces
static void last_line(const char *text, char *out, size_t size)
{
    out[0] = '\0';
    const char *end = text + strlen(text);
    while (end > text) {
        const char *start = end;
        while (start > text && start[-1] != '\n')
            start--;
        while (start < end && (*start == ' ' || *start == '-' || *start == '\\' || *start == '|' || *start == '/'))
            start++;
        const char *stop = end;
        while (stop > start && stop[-1] == ' ')
            stop--;
        if (stop > start) {
            size_t length = (size_t) (stop - start);
            if (length >= size)
                length = size - 1;
            memcpy(out, start, length);
            out[length] = '\0';
            return;
        }
        end = start > text ? start - 1 : text;
    }
}

static bool contains_nocase(const char *text, const char *word)
{
    size_t length = strlen(word);
    for (const char *p = text; *p != '\0'; p++) {
        if (strncasecmp(p, word, length) == 0)
            return true;
    }
    return false;
}

// What the status command said. NordVPN, Proton VPN and the NetworkManager one print "Status: Connected" (or
// Disconnected); ExpressVPN prints just "Connected", "Not connected", "Connecting" and so on, or
// "You are not logged in." / "Not activated" when you have not signed in.
static NordState parse_status(const char *text)
{
    for (const char *p = text; *p != '\0'; p++) {
        if (strncasecmp(p, "status:", 7) != 0)
            continue;
        p += 7;
        while (*p == ' ')
            p++;
        if (strncasecmp(p, "connected", 9) == 0)
            return NORD_CONNECTED;
        if (strncasecmp(p, "disconnected", 12) == 0)
            return NORD_DISCONNECTED;
        if (strncasecmp(p, "connecting", 10) == 0 || strncasecmp(p, "reconnecting", 12) == 0)
            return NORD_CONNECTING;
        return NORD_UNKNOWN;
    }
    if (contains_nocase(text, "not logged in") || contains_nocase(text, "log in") || contains_nocase(text, "sign in") ||
        contains_nocase(text, "not activated") || contains_nocase(text, "not signed in"))
        return NORD_LOGGED_OUT;
    if (contains_nocase(text, "not connected") || contains_nocase(text, "disconnected") || contains_nocase(text, "no active"))
        return NORD_DISCONNECTED;
    if (contains_nocase(text, "connecting"))
        return NORD_CONNECTING;
    if (contains_nocase(text, "connected"))
        return NORD_CONNECTED;
    return NORD_UNKNOWN;
}

static void set_state(NordState new_state)
{
    if (state != new_state) {
        state = new_state;
        changed = true;
    }
}

static void set_error(const char *text)
{
    snprintf(error_text, sizeof(error_text), "%s", text);
    error_since = SDL_GetTicks();
    changed = true;
    sound_error();
}

// The command has ended: understand what it said
static void finish_job(int wait_status, bool timed_out)
{
    JobKind kind = job.kind;
    clean_output(job.output);
    close(job.fd);
    char line[96];
    last_line(job.output, line, sizeof(line));
    bool failed = timed_out || !WIFEXITED(wait_status) || WEXITSTATUS(wait_status) != 0;
    NordState parsed = parse_status(job.output);
    job = (Job) { .kind = JOB_NONE, .pid = -1, .fd = -1 };
    changed = true;                     // "busy" just changed

    if (kind == JOB_STATUS) {
        if (timed_out)
            set_state(NORD_UNKNOWN);
        else if (parsed != NORD_UNKNOWN)
            set_state(parsed);
        else
            set_state(NORD_UNKNOWN);
        return;
    }

    // Connect / disconnect: show why it failed, then read the real status
    if (failed)
    {
        char message[96];
        snprintf(message, sizeof(message), timed_out ? "%s took too long" : "%s reported an error", nord_name());
        set_error(line[0] != '\0' && !timed_out ? line : message);
    }
    refresh_after = true;
}

void nord_refresh(void)
{
    if (!nord_installed())
        return;
    start_job(JOB_STATUS, command_for(JOB_STATUS));
}

// Connect or disconnect. If a status check is still running, this waits for it to finish first.
static void request_action(JobKind kind)
{
    if (!nord_installed() || pending != JOB_NONE || (job.kind != JOB_NONE && job.kind != JOB_STATUS))
        return;                         // already busy with a connect or disconnect
    error_text[0] = '\0';
    if (job.kind == JOB_STATUS) {
        pending = kind;
        changed = true;
        return;
    }
    start_job(kind, command_for(kind));
    if (kind == JOB_CONNECT)
        set_state(NORD_CONNECTING);
}

void nord_connect(void)
{
    request_action(JOB_CONNECT);
}

void nord_disconnect(void)
{
    request_action(JOB_DISCONNECT);
}

bool nord_poll(void)
{
    if (job.kind != JOB_NONE) {
        // Read whatever the program has printed so far (never waits)
        while (!job.eof) {
            char buffer[512];
            ssize_t count = read(job.fd, buffer, sizeof(buffer));
            if (count > 0) {
                size_t room = OUTPUT_SIZE - 1 - job.used;
                size_t take = (size_t) count < room ? (size_t) count : room;
                memcpy(job.output + job.used, buffer, take);
                job.used += take;
                job.output[job.used] = '\0';
            }
            else if (count == 0)
                job.eof = true;
            else if (errno == EINTR)
                continue;
            else if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            else
                job.eof = true;
        }

        int wait_status = 0;
        Uint32 limit = job.kind == JOB_STATUS ? NORD_STATUS_TIMEOUT_MS : NORD_ACTION_TIMEOUT_MS;
        if (job.eof && waitpid(job.pid, &wait_status, WNOHANG) == job.pid)
            finish_job(wait_status, false);
        else if (SDL_GetTicks() - job.started > limit) {
            kill(-job.pid, SIGKILL);            // stop the program and anything it started
            waitpid(job.pid, &wait_status, 0);
            finish_job(wait_status, true);
        }
    }

    if (job.kind == JOB_NONE && pending != JOB_NONE) {
        JobKind kind = pending;
        pending = JOB_NONE;
        start_job(kind, command_for(kind));
        if (kind == JOB_CONNECT)
            set_state(NORD_CONNECTING);
    }
    if (job.kind == JOB_NONE && refresh_after) {
        refresh_after = false;
        start_job(JOB_STATUS, command_for(JOB_STATUS));
    }

    if (error_text[0] != '\0' && SDL_GetTicks() - error_since > NORD_ERROR_SHOWN_MS) {
        error_text[0] = '\0';
        changed = true;
    }

    bool result = changed;
    changed = false;
    return result;
}

NordState nord_state(void)
{
    return state;
}

const char *nord_busy(void)
{
    if (pending != JOB_NONE)
        return pending == JOB_CONNECT ? "Connecting" : "Disconnecting";
    switch (job.kind) {
        case JOB_STATUS: return "Checking";
        case JOB_CONNECT: return "Connecting";
        case JOB_DISCONNECT: return "Disconnecting";
        default: return NULL;
    }
}

const char *nord_error(void)
{
    return error_text[0] != '\0' ? error_text : NULL;
}

#else   // not Linux: NordVPN control is not available

bool nord_installed(void) { return false; }
const char *nord_name(void) { return "VPN"; }
void nord_recheck(void) {}
void nord_refresh(void) {}
void nord_connect(void) {}
void nord_disconnect(void) {}
bool nord_poll(void) { return false; }
NordState nord_state(void) { return NORD_UNKNOWN; }
const char *nord_busy(void) { return NULL; }
const char *nord_error(void) { return NULL; }

#endif

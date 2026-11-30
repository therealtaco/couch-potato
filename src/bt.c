// Bluetooth: runs "bluetoothctl" in the background and reads its answers.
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
#include "bt.h"

#ifdef __unix__

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#define BT_STATUS_TIMEOUT_MS  10000      // a command that takes longer than this is stopped
#define BT_ACTION_TIMEOUT_MS  60000
#define BT_SCAN_TIMEOUT_MS    30000
#define BT_ERROR_SHOWN_MS     8000
#define SCAN_SECONDS          10
#define MAX_DEVICES           24
#define OUTPUT_SIZE           8192

typedef enum { JOB_NONE, JOB_STATUS, JOB_POWER, JOB_SCAN, JOB_PAIR, JOB_CONNECT, JOB_DISCONNECT } JobKind;

typedef struct {
    JobKind kind;
    pid_t pid;
    int fd;
    bool eof;
    Uint32 started;
    char output[OUTPUT_SIZE];
    size_t used;
} Job;

static Job job = { .kind = JOB_NONE, .pid = -1, .fd = -1 };
static BtState state = BT_UNKNOWN;
static BtDevice devices[MAX_DEVICES];
static int num_devices = 0;
static char error_text[96] = "";
static Uint32 error_since = 0;
static bool changed = false;
static int available = -1;                  // -1 not checked yet

// What was asked for while another command was still running (only the last request is kept)
static struct {
    JobKind kind;
    bool power_on;
    char mac[18];
} pending = { .kind = JOB_NONE };
static char busy_mac[18] = "";

// Every command ends by printing the state, so the answer to "connect" is the new state as well:
//   ADAPTER|yes or ADAPTER|no     a Bluetooth adapter and whether it is switched on
//   NOADAPTER                     no adapter
//   DEV|mac|paired|connected|name one line per known device
//   RESULT|text                   the action failed
#define STATUS_SCRIPT \
    "if bluetoothctl show 2>/dev/null | grep -q '^Controller'; then " \
      "powered=$(bluetoothctl show 2>/dev/null | sed -n 's/^[[:space:]]*Powered: //p'); echo \"ADAPTER|$powered\"; " \
      "bluetoothctl devices 2>/dev/null | while read -r _ mac name; do " \
        "[ -n \"$mac\" ] || continue; " \
        "info=$(bluetoothctl info \"$mac\" 2>/dev/null); " \
        "paired=no; connected=no; " \
        "echo \"$info\" | grep -q 'Paired: yes' && paired=yes; " \
        "echo \"$info\" | grep -q 'Connected: yes' && connected=yes; " \
        "echo \"DEV|$mac|$paired|$connected|$name\"; " \
      "done; " \
    "else echo NOADAPTER; fi"

// Run an action, report a failure, then print the state. %s is the action.
#define WITH_RESULT(action) \
    "out=$( " action " 2>&1 ); " \
    "if echo \"$out\" | grep -qiE 'fail|error|not available|no default'; then " \
      "echo \"RESULT|$(echo \"$out\" | grep -iE 'fail|error|not available|no default' | tail -n 1)\"; fi; "

static const char *command_for(JobKind kind, bool power_on)
{
    switch (kind) {
        case JOB_POWER:
            return power_on ? WITH_RESULT("bluetoothctl power on") STATUS_SCRIPT
                            : WITH_RESULT("bluetoothctl power off") STATUS_SCRIPT;
        case JOB_SCAN:
            return "bluetoothctl power on >/dev/null 2>&1; bluetoothctl --timeout 10 scan on >/dev/null 2>&1; " STATUS_SCRIPT;
        case JOB_PAIR:
            return WITH_RESULT("{ bluetoothctl --agent NoInputNoOutput pair \"$COUCH_BT_MAC\" "
                               "&& bluetoothctl trust \"$COUCH_BT_MAC\" && bluetoothctl connect \"$COUCH_BT_MAC\"; }") STATUS_SCRIPT;
        case JOB_CONNECT:
            return WITH_RESULT("bluetoothctl connect \"$COUCH_BT_MAC\"") STATUS_SCRIPT;
        case JOB_DISCONNECT:
            return WITH_RESULT("bluetoothctl disconnect \"$COUCH_BT_MAC\"") STATUS_SCRIPT;
        case JOB_STATUS:
        default:
            return STATUS_SCRIPT;
    }
}

bool bt_available(void)
{
    if (available < 0)
        available = system("command -v bluetoothctl >/dev/null 2>&1") == 0 ? 1 : 0;
    return available == 1;
}

// A MAC address like AA:BB:CC:DD:EE:FF (nothing else is ever passed to the shell)
static bool valid_mac(const char *mac)
{
    if (mac == NULL || strlen(mac) != 17)
        return false;
    for (int i = 0; i < 17; i++) {
        if (i % 3 == 2) {
            if (mac[i] != ':')
                return false;
        }
        else if (!isxdigit((unsigned char) mac[i]))
            return false;
    }
    return true;
}

static bool start_job(JobKind kind, bool power_on, const char *mac)
{
    if (job.kind != JOB_NONE || !bt_available())
        return false;
    int fds[2];
    if (pipe(fds) != 0)
        return false;
    setenv("COUCH_BT_MAC", valid_mac(mac) ? mac : "", 1);
    const char *command = command_for(kind, power_on);

    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return false;
    }
    if (pid == 0) {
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
    setpgid(pid, pid);
    close(fds[1]);
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL, 0) | O_NONBLOCK);
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);

    job = (Job) { .kind = kind, .pid = pid, .fd = fds[0], .started = SDL_GetTicks() };
    snprintf(busy_mac, sizeof(busy_mac), "%s", (kind == JOB_PAIR || kind == JOB_CONNECT || kind == JOB_DISCONNECT) && valid_mac(mac) ? mac : "");
    if (kind != JOB_STATUS)
        changed = true;                         // "busy" changed (a status check is not shown, so it is not a change)
    log_debug("Bluetooth: started job %d", (int) kind);
    return true;
}

static void clean_output(char *text)
{
    char *out = text;
    for (const char *in = text; *in != '\0'; in++) {
        if (*in == '\033') {                    // skip a color code: ESC [ ... letter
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
        else if ((unsigned char) *in >= 0x80)       // keep UTF-8 (device names)
            *out++ = *in;
    }
    *out = '\0';
}

// Order: connected, then paired, then the others (the order the program gave them is kept inside each group)
static void sort_devices(void)
{
    BtDevice sorted[MAX_DEVICES];
    int n = 0;
    for (int rank = 0; rank < 3; rank++) {
        for (int i = 0; i < num_devices; i++) {
            int r = devices[i].connected ? 0 : devices[i].paired ? 1 : 2;
            if (r == rank)
                sorted[n++] = devices[i];
        }
    }
    memcpy(devices, sorted, sizeof(BtDevice) * (size_t) n);
}

// Nearby gadgets that have no name are reported with their address as the name ("AA-BB-CC-DD-EE-FF"): not worth showing
static bool name_is_address(const char *name, const char *mac)
{
    for (int i = 0; i < 17; i++) {
        char a = name[i];
        char b = mac[i] == ':' ? '-' : mac[i];
        if (a == '\0' || toupper((unsigned char) a) != toupper((unsigned char) b))
            return false;
    }
    return name[17] == '\0';
}

static void set_state(BtState new_state)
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

// Understand what the command printed
static void parse_output(const char *text, bool timed_out)
{
    BtDevice found[MAX_DEVICES];
    int count = 0;
    BtState parsed = BT_UNKNOWN;
    char failure[96] = "";

    char *copy = strdup(text);
    if (copy == NULL)
        return;
    for (char *line = strtok(copy, "\n"); line != NULL; line = strtok(NULL, "\n")) {
        if (!strncmp(line, "ADAPTER|", 8))
            parsed = !strncasecmp(line + 8, "yes", 3) ? BT_ON : BT_OFF;
        else if (!strcmp(line, "NOADAPTER"))
            parsed = BT_NO_ADAPTER;
        else if (!strncmp(line, "RESULT|", 7))
            snprintf(failure, sizeof(failure), "%s", line + 7);
        else if (!strncmp(line, "DEV|", 4) && count < MAX_DEVICES) {
            // DEV|mac|paired|connected|name
            char *fields[4];
            char *p = line + 4;
            int n = 0;
            while (n < 4) {
                fields[n++] = p;
                char *bar = strchr(p, '|');
                if (bar == NULL)
                    break;
                *bar = '\0';
                p = bar + 1;
            }
            if (n < 4 || !valid_mac(fields[0]))
                continue;
            BtDevice device = { .paired = !strcmp(fields[1], "yes"), .connected = !strcmp(fields[2], "yes") };
            snprintf(device.mac, sizeof(device.mac), "%s", fields[0]);
            snprintf(device.name, sizeof(device.name), "%s", p);            // the rest of the line is the name (it may contain "|")
            if (device.name[0] == '\0' || (!device.paired && !device.connected && name_is_address(device.name, device.mac)))
                continue;
            found[count++] = device;
        }
    }
    free(copy);

    if (failure[0] != '\0')
        set_error(failure);
    if (timed_out || parsed == BT_UNKNOWN)
        return;                                 // keep what we knew
    set_state(parsed);
    if (count != num_devices || memcmp(found, devices, sizeof(BtDevice) * (size_t) count) != 0) {
        memcpy(devices, found, sizeof(BtDevice) * (size_t) count);
        num_devices = count;
        sort_devices();
        changed = true;
    }
}

static void finish_job(bool timed_out)
{
    clean_output(job.output);
    close(job.fd);
    JobKind kind = job.kind;
    char *output = strdup(job.output);
    job = (Job) { .kind = JOB_NONE, .pid = -1, .fd = -1 };
    busy_mac[0] = '\0';
    if (kind != JOB_STATUS)
        changed = true;                         // "busy" just changed
    if (output != NULL) {
        parse_output(output, timed_out);
        free(output);
    }
    if (timed_out && kind != JOB_STATUS && kind != JOB_SCAN)
        set_error("Bluetooth took too long");
}

void bt_refresh(void)
{
    if (state == BT_UNKNOWN || job.kind == JOB_NONE)
        start_job(JOB_STATUS, false, NULL);
}

static void request(JobKind kind, bool power_on, const char *mac)
{
    if (!bt_available())
        return;
    error_text[0] = '\0';
    if (job.kind != JOB_NONE && job.kind != JOB_STATUS) {
        changed = true;
        return;                                 // busy with an action already
    }
    if (job.kind == JOB_STATUS) {
        pending.kind = kind;
        pending.power_on = power_on;
        snprintf(pending.mac, sizeof(pending.mac), "%s", mac != NULL ? mac : "");
        changed = true;
        return;
    }
    start_job(kind, power_on, mac);
}

void bt_power(bool on)
{
    request(JOB_POWER, on, NULL);
}

void bt_scan(void)
{
    request(JOB_SCAN, false, NULL);
}

void bt_connect(const char *mac, bool paired)
{
    if (valid_mac(mac))
        request(paired ? JOB_CONNECT : JOB_PAIR, false, mac);
}

void bt_disconnect(const char *mac)
{
    if (valid_mac(mac))
        request(JOB_DISCONNECT, false, mac);
}

bool bt_poll(void)
{
    if (job.kind != JOB_NONE) {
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
        Uint32 limit = job.kind == JOB_STATUS ? BT_STATUS_TIMEOUT_MS : job.kind == JOB_SCAN ? BT_SCAN_TIMEOUT_MS : BT_ACTION_TIMEOUT_MS;
        if (job.eof && waitpid(job.pid, &wait_status, WNOHANG) == job.pid)
            finish_job(false);
        else if (SDL_GetTicks() - job.started > limit) {
            kill(-job.pid, SIGKILL);
            waitpid(job.pid, &wait_status, 0);
            finish_job(true);
        }
    }
    if (job.kind == JOB_NONE && pending.kind != JOB_NONE) {
        JobKind kind = pending.kind;
        pending.kind = JOB_NONE;
        start_job(kind, pending.power_on, pending.mac);
    }
    if (error_text[0] != '\0' && SDL_GetTicks() - error_since > BT_ERROR_SHOWN_MS) {
        error_text[0] = '\0';
        changed = true;
    }
    bool result = changed;
    changed = false;
    return result;
}

BtState bt_state(void)
{
    return state;
}

int bt_count(void)
{
    return num_devices;
}

const BtDevice *bt_device(int index)
{
    return index >= 0 && index < num_devices ? &devices[index] : NULL;
}

const char *bt_busy(void)
{
    JobKind kind = pending.kind != JOB_NONE ? pending.kind : job.kind;
    switch (kind) {
        case JOB_STATUS: return "Checking";
        case JOB_POWER: return "Switching";
        case JOB_SCAN: return "Scanning";
        case JOB_PAIR: return "Pairing";
        case JOB_CONNECT: return "Connecting";
        case JOB_DISCONNECT: return "Disconnecting";
        default: return NULL;
    }
}

const char *bt_busy_mac(void)
{
    if (pending.kind != JOB_NONE && valid_mac(pending.mac))
        return pending.mac;
    return busy_mac[0] != '\0' ? busy_mac : NULL;
}

const char *bt_error(void)
{
    return error_text[0] != '\0' ? error_text : NULL;
}

#else   // not Linux: Bluetooth control is not available

bool bt_available(void) { return false; }
void bt_refresh(void) {}
void bt_power(bool on) { (void) on; }
void bt_scan(void) {}
void bt_connect(const char *mac, bool paired) { (void) mac; (void) paired; }
void bt_disconnect(const char *mac) { (void) mac; }
bool bt_poll(void) { return false; }
BtState bt_state(void) { return BT_UNKNOWN; }
int bt_count(void) { return 0; }
const BtDevice *bt_device(int index) { (void) index; return NULL; }
const char *bt_busy(void) { return NULL; }
const char *bt_busy_mac(void) { return NULL; }
const char *bt_error(void) { return NULL; }

#endif

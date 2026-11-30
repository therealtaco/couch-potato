// Network: reads information about the current connection (read-only).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <SDL.h>
#include "launcher.h"
#include <launcher_config.h>
#include "debug.h"
#include "net.h"

// Where the system keeps its network files (the test programs point these somewhere else)
#ifndef NET_SYS_ROOT
#define NET_SYS_ROOT "/sys/class/net"
#endif
#ifndef NET_PROC_WIRELESS
#define NET_PROC_WIRELESS "/proc/net/wireless"
#endif

void net_format_bytes(unsigned long long bytes, char *out, size_t size)
{
    static const char *units[] = { "B", "KB", "MB", "GB", "TB" };
    double value = (double) bytes;
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        unit++;
    }
    if (unit == 0)
        snprintf(out, size, "%llu B", bytes);
    else
        snprintf(out, size, "%.1f %s", value, units[unit]);
}

#ifdef __unix__

// Run a shell command and collect what it prints. Returns true if it exited with status 0.
static bool run(const char *command, char *out, size_t size)
{
    if (size > 0)
        out[0] = '\0';
    FILE *pipe = popen(command, "r");
    if (pipe == NULL)
        return false;
    char buffer[256];
    size_t used = 0;
    while (fgets(buffer, sizeof(buffer), pipe) != NULL) {
        size_t length = strlen(buffer);
        if (used + length < size) {
            memcpy(out + used, buffer, length + 1);
            used += length;
        }
    }
    return pclose(pipe) == 0;
}

static void copy_text(char *dest, size_t size, const char *source)
{
    snprintf(dest, size, "%s", source);
}

// Device names come from the kernel, but they are put into a shell command, so only allow safe characters
static bool safe_name(const char *name)
{
    if (*name == '\0')
        return false;
    for (const char *c = name; *c != '\0'; c++) {
        if (!isalnum((unsigned char) *c) && *c != '_' && *c != '-' && *c != '.')
            return false;
    }
    return true;
}

static bool read_number(const char *path, unsigned long long *value)
{
    FILE *file = fopen(path, "r");
    if (file == NULL)
        return false;
    bool ok = fscanf(file, "%llu", value) == 1;
    fclose(file);
    return ok;
}

// Wi-Fi signal from /proc/net/wireless. "link" is the quality, normally out of 70.
static int read_signal(const char *device)
{
    FILE *file = fopen(NET_PROC_WIRELESS, "r");
    if (file == NULL)
        return -1;
    char line[256];
    int signal = -1;
    size_t length = strlen(device);
    while (fgets(line, sizeof(line), file) != NULL) {
        char *start = line;
        while (*start == ' ')
            start++;
        if (strncmp(start, device, length) != 0 || start[length] != ':')
            continue;
        char *end = NULL;
        strtol(start + length + 1, &end, 16);               // status column
        double link = strtod(end, NULL);                    // quality column
        double percent = link / 70.0 * 100.0;
        signal = percent < 0.0 ? 0 : percent > 100.0 ? 100 : (int) (percent + 0.5);
        break;
    }
    fclose(file);
    return signal;
}

// The name of the connection (the Wi-Fi name for Wi-Fi), if nmcli or iwgetid can tell
static void read_name(const char *device, char *name, size_t size)
{
    char command[160];
    char out[256];
    name[0] = '\0';

    snprintf(command, sizeof(command), "nmcli -t -g GENERAL.CONNECTION device show %s 2>/dev/null", device);
    if (run(command, out, sizeof(out))) {
        out[strcspn(out, "\r\n")] = '\0';
        if (out[0] != '\0' && strcmp(out, "--") != 0) {
            copy_text(name, size, out);
            return;
        }
    }
    snprintf(command, sizeof(command), "iwgetid -r %s 2>/dev/null", device);
    if (run(command, out, sizeof(out))) {
        out[strcspn(out, "\r\n")] = '\0';
        copy_text(name, size, out);
    }
}

// Total bytes received and sent by a device since boot (cheap: it just reads two small files)
bool net_counters(const char *device, unsigned long long *rx, unsigned long long *tx)
{
    if (!safe_name(device))
        return false;
    char path[256];
    snprintf(path, sizeof(path), NET_SYS_ROOT "/%s/statistics/rx_bytes", device);
    if (!read_number(path, rx))
        return false;
    snprintf(path, sizeof(path), NET_SYS_ROOT "/%s/statistics/tx_bytes", device);
    return read_number(path, tx);
}

// Virtual interfaces (VPNs like nordlynx or wireguard, docker, bridges) live under /sys/devices/virtual
static bool is_virtual(const char *device)
{
    char path[256];
    char resolved[PATH_MAX];
    snprintf(path, sizeof(path), NET_SYS_ROOT "/%s", device);
    if (realpath(path, resolved) == NULL)
        return true;                        // not a real device
    return strstr(resolved, "/virtual/") != NULL;
}

// Find the default route of the real (physical) network. With a VPN on, "ip route get" answers with
// the VPN, so this looks at the list of default routes instead and picks the physical one with the lowest metric.
static bool find_physical_default(NetInfo *info)
{
    char out[2048];
    if (!run("ip -o route show default 2>/dev/null", out, sizeof(out)) || out[0] == '\0')
        return false;

    long best_metric = -1;
    char *line_save = NULL;
    for (char *line = strtok_r(out, "\r\n", &line_save); line != NULL; line = strtok_r(NULL, "\r\n", &line_save)) {
        char device[32] = "";
        char gateway[48] = "";
        long metric = 0;
        char *save = NULL;
        for (char *token = strtok_r(line, " \t", &save); token != NULL; token = strtok_r(NULL, " \t", &save)) {
            char *value = NULL;
            if (!strcmp(token, "dev") || !strcmp(token, "via") || !strcmp(token, "metric")) {
                value = strtok_r(NULL, " \t", &save);
                if (value == NULL)
                    break;
            }
            if (!strcmp(token, "dev"))
                copy_text(device, sizeof(device), value);
            else if (!strcmp(token, "via"))
                copy_text(gateway, sizeof(gateway), value);
            else if (!strcmp(token, "metric"))
                metric = strtol(value, NULL, 10);
        }
        if (!safe_name(device) || is_virtual(device))
            continue;
        if (best_metric < 0 || metric < best_metric) {
            best_metric = metric;
            copy_text(info->device, sizeof(info->device), device);
            copy_text(info->gateway, sizeof(info->gateway), gateway);
        }
    }
    return best_metric >= 0;
}

// The IPv4 address of a device: "2: enp3s0    inet 192.168.1.20/24 brd ... scope global ..."
static void read_ip(const char *device, char *ip, size_t size)
{
    char command[160];
    char out[512];
    ip[0] = '\0';
    snprintf(command, sizeof(command), "ip -o -4 addr show dev %s scope global 2>/dev/null", device);
    if (!run(command, out, sizeof(out)))
        return;
    char *inet = strstr(out, "inet ");
    if (inet == NULL)
        return;
    inet += strlen("inet ");
    size_t length = strcspn(inet, "/ \t\r\n");
    if (length >= size)
        length = size - 1;
    memcpy(ip, inet, length);
    ip[length] = '\0';
}

// Fallback when there is no physical default route: use whatever route leads to the internet.
// "1.1.1.1 via 192.168.1.1 dev wlan0 src 192.168.1.50 uid 1000"  (no internet needed, only a route)
static bool read_route_to_internet(NetInfo *info)
{
    char out[512];
    if (!run("ip -o route get 1.1.1.1 2>/dev/null", out, sizeof(out)) || out[0] == '\0')
        return false;

    char *save = NULL;
    for (char *token = strtok_r(out, " \t\r\n", &save); token != NULL; token = strtok_r(NULL, " \t\r\n", &save)) {
        char *target = NULL;
        size_t size = 0;
        if (!strcmp(token, "dev")) {
            target = info->device;
            size = sizeof(info->device);
        }
        else if (!strcmp(token, "src")) {
            target = info->ip;
            size = sizeof(info->ip);
        }
        else if (!strcmp(token, "via")) {
            target = info->gateway;
            size = sizeof(info->gateway);
        }
        if (target != NULL) {
            char *value = strtok_r(NULL, " \t\r\n", &save);
            if (value == NULL)
                break;
            copy_text(target, size, value);
        }
    }
    return true;
}

bool net_read(NetInfo *info)
{
    *info = (NetInfo) { .signal = -1 };

    if (find_physical_default(info))
        read_ip(info->device, info->ip, sizeof(info->ip));
    else if (!read_route_to_internet(info))
        return true;                       // read fine, but there is no connection

    if (!safe_name(info->device))
        return true;
    info->connected = true;

    char path[256];
    snprintf(path, sizeof(path), NET_SYS_ROOT "/%s/wireless", info->device);
    FILE *wireless = fopen(path, "r");
    if (wireless != NULL) {                // a directory can be opened for reading on Linux
        fclose(wireless);
        info->wifi = true;
    }
    else if (!strncmp(info->device, "en", 2) || !strncmp(info->device, "eth", 3))
        info->ethernet = true;

    if (info->wifi)
        info->signal = read_signal(info->device);
    read_name(info->device, info->name, sizeof(info->name));

    info->has_bytes = net_counters(info->device, &info->rx_bytes, &info->tx_bytes);
    return true;
}

#else   // not Linux

bool net_read(NetInfo *info)
{
    *info = (NetInfo) { .signal = -1 };
    return false;
}

bool net_counters(const char *device, unsigned long long *rx, unsigned long long *tx)
{
    (void) device;
    (void) rx;
    (void) tx;
    return false;
}

#endif

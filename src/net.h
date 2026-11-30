// Network: reads information about the current connection (read-only).
// Uses "ip" (always there on Linux), files in /sys and /proc, and nmcli for the connection name if it is installed.
// Include this header after launcher.h.
#ifndef NET_H
#define NET_H

#include <stdbool.h>

typedef struct {
    bool connected;
    bool wifi;
    bool ethernet;
    char device[32];            // for example wlan0 or enp3s0
    char name[96];              // the Wi-Fi name or connection name, empty if unknown
    int signal;                 // Wi-Fi signal in percent, -1 if unknown
    char ip[48];
    char gateway[48];
    unsigned long long rx_bytes;    // downloaded since boot
    unsigned long long tx_bytes;    // uploaded since boot
    bool has_bytes;
} NetInfo;

bool net_read(NetInfo *info);       // false if the information could not be read at all
void net_format_bytes(unsigned long long bytes, char *out, size_t size);
bool net_counters(const char *device, unsigned long long *rx, unsigned long long *tx);   // total bytes received / sent since boot

#endif

// Bluetooth: shows the adapter and the known devices, and lets you turn it on or off, scan, pair, connect and
// disconnect. It runs "bluetoothctl" (BlueZ) in the background, so the screen never freezes while it works.
// Include this header after launcher.h.
#ifndef BT_H
#define BT_H

#include <stdbool.h>

typedef enum {
    BT_UNKNOWN,         // no answer yet
    BT_NO_ADAPTER,      // bluetoothctl found no Bluetooth adapter (or the Bluetooth service is not running)
    BT_OFF,
    BT_ON
} BtState;

typedef struct {
    char mac[18];       // "AA:BB:CC:DD:EE:FF"
    char name[64];
    bool paired;
    bool connected;
} BtDevice;

bool bt_available(void);                    // is "bluetoothctl" installed?
void bt_refresh(void);                      // ask for the current state (the answer arrives later)
void bt_power(bool on);
void bt_scan(void);                         // look for new devices for a few seconds
void bt_connect(const char *mac, bool paired);      // connect; a device that is not paired yet is paired first
void bt_disconnect(const char *mac);
bool bt_poll(void);                         // call every frame. Returns true when something changed.
BtState bt_state(void);
int bt_count(void);                         // devices, connected ones first, then paired, then the others
const BtDevice *bt_device(int index);
const char *bt_busy(void);                  // "Checking", "Switching", "Scanning", "Pairing", "Connecting", "Disconnecting", or NULL
const char *bt_busy_mac(void);              // the device a connect/pair/disconnect is working on, else NULL
const char *bt_error(void);                 // the last error line, for a few seconds after a failure, else NULL

#endif

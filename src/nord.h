// VPN: shows whether you are connected and lets you connect or disconnect.
// It works with NordVPN, ExpressVPN and Proton VPN (their command-line programs) and with any VPN set up in
// NetworkManager (which is how Surfshark, Mullvad and plain WireGuard/OpenVPN work). It runs the program in the
// background, so the screen never freezes while it works (connecting can take several seconds).
// (The functions are still called nord_... from the time when it was only NordVPN.)
// Include this header after launcher.h.
#ifndef NORD_H
#define NORD_H

#include <stdbool.h>

typedef enum {
    NORD_UNKNOWN,           // no answer yet, or the answer wasn't understood
    NORD_CONNECTED,
    NORD_DISCONNECTED,
    NORD_CONNECTING,
    NORD_LOGGED_OUT
} NordState;

bool nord_installed(void);              // is there a VPN to control (and has [Network] Vpn=Off not been set)?
const char *nord_name(void);            // what to call it: "NordVPN", "ExpressVPN", "Proton VPN", or "VPN"
void nord_recheck(void);                // look again for installed VPNs (when the network panel opens)
void nord_refresh(void);                // ask for the current status (answer arrives later)
void nord_connect(void);                // quick connect, the same as "nordvpn connect"
void nord_disconnect(void);
bool nord_poll(void);                   // call every frame. Returns true when something changed.
NordState nord_state(void);
const char *nord_busy(void);            // "Checking" / "Connecting" / "Disconnecting" while a command runs, else NULL
const char *nord_error(void);           // the last error line, for a few seconds after a failure, else NULL

#endif

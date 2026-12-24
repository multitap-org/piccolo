#pragma once

// piccolo's NETWORK tab in SETTINGS (CONFIG > NETWORK opens SETTINGS on
// it), the listener's settings and this device's key. It was a window of its own until 2026-11-19
// (Andrés: network settings belong in SETTINGS).
//
//   +- NETWORK (tab) ----------------------------------------------+
//   |   [x] ENABLE NETWORKING                                       |
//   |   DEVICE NAME        [LIVING ROOM                           ] |
//   |   PORT               [- 25601 +]                              |
//   | v INTERNET                                                    |
//   |   [x] ENABLE CONNECTIONS OVER INTERNET                        |
//   |   BEACON SERVER      [beacon.get-piccolo.app                ] |
//   |   DEVICE ID          [3fa2-91c0-7d4e-b815                   ] |
//   |   STATUS             * READY: PAIRED DEVICES CAN CONNECT      |
//   +--------------------------------------------------------------+
//
// and TOOLS > DEVICES, a window of its own (net_window_draw_devices; Andrés,
// 2026-12-20: not part of NETWORK's settings):
//
//   +- DEVICES ----------------------------------------------------+
//   |   CONNECTED NOW        PAIRED DEVICES                         |
//   |   (a card each)        (a card each: both directions)         |
//   +--------------------------------------------------------------+
//
// The settings rows edit piccolo's global settings; app_net.cpp restarts the
// listener when ENABLE NETWORKING or PORT change. Pairing isn't here
// (Andrés, 2026-11-22: SETTINGS holds configuration, not actions): TOOLS >
// PAIR... (pair_window.h) does it.
//
// DEVICES (Andrés, 2026-11-25: one record per device, pairing v3 page):
// CONNECTED NOW lists the connections, ours to a device (FILE MANAGER's)
// and theirs to us; PAIRED DEVICES has one card per paired device with both
// directions: PERMISSIONS GRANTED HERE (checkboxes, only what that device
// uses; FILE TRANSFER and SETTINGS for an unsigned build only after the red
// question, net_caps_ui.h) and PERMISSIONS GRANTED ON <NAME> (read only, the
// other device decides; the last it said). CONNECT opens FILE MANAGER
// connected to it; FORGET unpairs. Every action names its device by key.
// No PAIR button here (Andrés, 2026-12-15): pairing is an action, TOOLS >
// PAIR A DEVICE does it.
//
// Split like every window: *_state fills what it shows (no GUI), *_draw
// draws it and records what was done in an action, and *_apply acts on it
// (no GUI). Both share them. The tab is drawn inside SETTINGS' tab (settings_window.cpp);
// app_settings.cpp fills its state and applies its action around SETTINGS' drawing.

#include <cstdint>
#include <string>
#include <vector>

#include "localization.h"
#include "net_access.h"
#include "net_caps_ui.h"
#include "net_share_link.h"
#include "piccolo_text.h"
#include "settings.h"
#include "settings_ui.h"
#include "speed_summary.h"

#include "retro_ui_controls.h"
#include "retro_ui_font.h"

// What the tab keeps between frames: the red question asked for a card's
// checkbox, and FORGET's (the device by key: the list may change meanwhile).
struct NetWindow
{
    NetCapsUnsignedAsk ask;
    bool        forget_asking = false;   // FORGET pressed: its NO / YES question is up
    std::string forget_name;
    uint8_t     forget_key[NET_KEY_SIZE] = {};
    bool        regenerate_asking = false;   // DEVICE ID's REGENERATE pressed: its NO / YES question is up
    bool        beacon_custom = false;   // BEACON SERVER at CUSTOM, its ADDRESS shown (the default typed or not)
    bool        devices_open = false;    // TOOLS > DEVICES is up
};

// One connection, for CONNECTED NOW.
struct NetWindowPeer
{
    bool     connected = false;    // authorized, with a paired device
    uint8_t  key[NET_KEY_SIZE] = {};
    std::string name;
    NetCaps  caps = 0;             // what it uses here now
    bool     has_address = false;
    char     address[64] = {};
    bool     has_stats = false;
    NetLinkStats stats;
    const NetSpeedSummary* speed = nullptr;   // its last speed test, nullptr = none
};

// One paired device's card.
struct NetWindowDevice
{
    NetTrustedDevice record;       // both directions, as last saved
    bool             connected = false;   // connected now, either way (GRANTED ON is current)
    int32_t          online = -1;  // on the beacon now: 1 / 0, -1 unknown
};

struct NetWindowState
{
    const Settings*     settings = nullptr;   // the rows (global settings)
    const Localization* strings = nullptr;
    bool                network = false;      // the NetAccess runs
    uint16_t            listen_failed_port = 0;   // on, but this port couldn't be opened (0: no failure)
    uint16_t            discovery_failed_port = 0;   // running, but LAN discovery's port couldn't be opened (0: it's open)
    const char*         this_device = "";     // our key's fingerprint
    bool                internet = false;     // INTERNET is on (the beacon status row shows)
    NetBeaconStatus     beacon = NetBeaconStatus::off;   // INTERNET STATUS
    NetCaps             offers = 0;           // what this device offers (GRANTED HERE's choices)
    NetCaps             uses = 0;             // what it uses (CONNECT greyed without any there)
    bool                devices_known = false;   // the list below means something (NetAccess or FILE MANAGER runs)
    // The paired devices' file couldn't be read (multitap-net's trust_readable:
    // the NetAccess's, or FILE MANAGER's connection's when networking is off):
    // pairings and changes stay in memory only.
    bool                devices_unreadable = false;
    // This device's key file is there but couldn't be read (multitap-net's
    // NetIdentityLoad::unreadable): networking can't start (a new key would
    // undo every pairing) until its permissions are fixed or it is deleted.
    bool                identity_unreadable = false;
    bool                link_known = false;   // FILE MANAGER's connection runs (CONNECT works)
    std::vector<NetWindowDevice> devices;     // copied: drawn without the network lock
    NetWindowPeer       peers[NET_MAX_PEERS]; // their connections to us
    // Ours (FILE MANAGER's), when ready.
    bool                link_connected = false;
    std::string         link_name;
    NetCaps             link_caps = 0;
};

struct NetWindowAction
{
    SettingsUiEdit setting;              // a settings row changed
    bool           set_grants = false;   // GRANTED HERE: `grants` for the device with `key`
    NetCaps        grants = 0;
    bool           forget = false;       // FORGET the device with `key`
    bool           connect = false;      // CONNECT to the device with `key` (app_settings.cpp: FILE MANAGER)
    uint8_t        key[NET_KEY_SIZE] = {};
    bool           disconnect = false;   // DISCONNECT connection `disconnect_peer`, if it's still the
    uint32_t       disconnect_peer = 0;  // device with `disconnect_key`
    uint8_t        disconnect_key[NET_KEY_SIZE] = {};
    bool           disconnect_link = false;   // DISCONNECT our own (FILE MANAGER's)
    bool           regenerate_identity = false;   // DEVICE ID's REGENERATE, answered YES
};

// What a network screen says while the NetAccess doesn't run: NETWORKING IS
// OFF, or, networking on (`enabled`), LISTEN FAILED ON PORT `port` (it is
// taken: the port is what the player can change). Never just OFF when it's on.
void net_window_off_text(const Localization* strings, bool enabled, uint16_t port, char* out, size_t capacity);

// FORGET's question (W29: it unpaired at once): NO / YES, NO first, as FILE
// MANAGER's DELETE. Call it every frame.
RetroUiAnswer net_window_forget_question(const Localization* strings, const char* device, bool asking);

// INTERNET's STATUS line, in words (the window and the web page).
Str net_window_beacon_text(NetBeaconStatus status);

// The tab's state. `access` nullptr while networking is off; `link`
// FILE MANAGER's connection's status, nullptr when it doesn't run; `speed`:
// the speed test results, by device key. Under the network lock.
void net_window_state(NetWindowState* state, const Settings* settings, const Localization* strings,
                      const NetAccess* access, const NetShareLinkStatus* link, uint16_t listen_failed_port,
                      uint16_t discovery_failed_port,
                      const char* this_device, const std::vector<NetSpeedSummary>* speed, bool internet,
                      NetCaps offers, NetCaps uses);
// The tab's contents, inside SETTINGS' tab. The rows always edit the global
// settings (networking isn't per core or game), with labels `label_width`
// wide like the other tabs'.
void net_window_draw_tab(NetWindow* window, const NetWindowState* state, float label_width,
                         NetWindowAction* action);
// The settings row's edit, GRANTED HERE, FORGET and DISCONNECT: on `access`
// (under the network lock) while networking is on, else through FILE
// MANAGER's connection `link` (its status `link_status`; either may be
// nullptr). True when the settings changed (save_changed_settings saves them).
// CONNECT is app_settings.cpp's (it opens FILE MANAGER).
bool net_window_apply(const NetWindowAction* action, Settings* settings, NetAccess* access, NetShareLink* link,
                      const NetShareLinkStatus* link_status);
// TOOLS > DEVICES: the devices connected now and the paired ones, a window
// of its own while `window->devices_open`. Its presses go into `action`, as
// the NETWORK tab's (net_window_apply).
void net_window_draw_devices(NetWindow* window, const NetWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                             NetWindowAction* action);

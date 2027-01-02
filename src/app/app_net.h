#pragma once

// The network service: starting and stopping it, and the loop that follows
// its events (devices arriving and leaving, pairing, what they ask to load).
// (app_net.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "input_net.h"
#include "libretro.h"
#include "net_content.h"
#include "net_games.h"
#include "net_host.h"
#include "net_noise.h"
#include "net_remote.h"
#include "session_switch.h"

struct App;
struct NetAccess;
struct NetShareLinkStatus;
struct NetWindowState;

// The network service: what app_net.cpp keeps between frames (app->net).
struct AppNet
{
    // Network (SETTINGS > NETWORK): the listener with access control and
    // pairing, while net_enabled. The device key and the paired devices live
    // in <settings>/net_identity.cfg and net_devices.cfg.
    bool       ready = false;        // net_init() succeeded
    bool       running = false;      // `net` is listening
    bool       listen_failed = false;    // on, but `port` couldn't be opened (tried again only on another port)
    bool       discovery_failed = false; // running, but LAN discovery's port (NET_DISCOVERY_PORT) couldn't be opened
    bool       has_identity = false;
    bool       identity_unreadable = false;   // the key file is there but can't be read: networking stays off (NETWORK says so)
    NetKeypair identity = {};
    char       fingerprint[32] = "";
    uint16_t   port = 0;             // what `net` listens on
    std::string beacon_applied;      // the beacon server handed to the service ("" = INTERNET off)
    std::string share_applied;     // the shared folders the service has (piccolo-share), as one text
    uint32_t    share_revision = 0;   // the settings' revision they were looked at for
    bool        share_set = false;    // the service has them
    InputNet   input_net = {};           // paired devices' pads, in the input router
    NetGames   games = {};           // games from devices with SETTINGS (net_games.h)
    bool       load_waiting = false; // a load_request is in pending_start: answered once it ran
    uint32_t   load_peer = NET_NO_PEER;
    uint32_t   load_id = 0;
    bool       load_refused = false; // SAFE START was closed (maybe under the lock): the main loop answers the load
    NetRemote  net_remote = {};          // settings and actions from devices (net_remote.h)
    bool       net_remote_ready = false;
    // ENABLE NETWORK / ENABLE INTERNET DISCOVERY (PAIR, NETPLAY): ENABLE
    // NETWORKING and INTERNET on for this run only, never saved; changing
    // the setting in SETTINGS ends them (session_switch.h).
    SessionSwitch network_switch;
    SessionSwitch internet_switch;
};

// Starting and stopping
bool net_prepare(App* app);
void net_shutdown_all(App* app);
// SETTINGS > NETWORK > DEVICE ID's REGENERATE: the network stops, the key file
// is kept aside as net_identity.cfg.old, and the next start makes a new key
// (net_prepare). Paired devices no longer know this one.
void net_regenerate_identity(App* app);

// A device asked for a game
void net_answer_load(App* app, NetContentStatus status);
void net_answer_load_refused(App* app);

// ENABLE NETWORK / ENABLE INTERNET DISCOVERY, and what is on now
void net_enable_for_session(App* app);
void net_internet_for_session(App* app);
bool net_enabled_now(const App* app);
bool net_internet_now(const App* app);
uint16_t net_listen_failed_port(const App* app);
uint16_t net_discovery_failed_port(const App* app);
// What NETWORK and PAIR show of it, in SETTINGS, the QUICK MENU and the browser's
// page. `access` (nullptr: off) is read, so the network lock is held; `link`:
// another piccolo's devices (nullptr: none).
void net_shown(const App* app, const NetAccess* access, const NetShareLinkStatus* link, NetWindowState* state);

// Once per loop
void net_update(App* app);

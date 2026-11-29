#pragma once

// The network service: starting and stopping it, and the loop that follows
// its events (devices arriving and leaving, pairing, what they ask to load).
// (app_net.cpp; each function's comment is at its definition.)

#include "app_types.h"

struct App;

// The network service: what app_net.cpp keeps between frames (app->net).
struct AppNet
{
    // Network (CONFIG > NETWORK): the listener with access control and
    // pairing, while net_enabled. The device key and the paired devices live
    // in <settings>/net_identity.cfg and net_devices.cfg.
    bool       net_ready = false;        // net_init() succeeded
    bool       net_running = false;      // `net` is listening
    bool       net_listen_failed = false;
    bool       net_has_identity = false;
    NetKeypair net_identity = {};
    char       net_fingerprint[32] = "";
    uint16_t   net_port = 0;             // what `net` listens on
    std::string net_beacon_applied;      // the beacon server handed to the service ("" = INTERNET off)
    std::string net_share_applied;     // the shared folders the service has (piccolo-share), as one text
    uint32_t    net_share_revision = 0;   // the settings' revision they were looked at for
    bool        net_share_set = false;    // the service has them
    InputNet   input_net = {};           // paired devices' pads, in the input router
    NetGames   net_games = {};           // games from devices with SETTINGS (net_games.h)
    bool       net_load_waiting = false; // a load_request is in pending_start: answered once it ran
    uint32_t   net_load_peer = NET_NO_PEER;
    uint32_t   net_load_id = 0;
    bool       net_load_refused = false; // SAFE START was closed (maybe under the lock): the main loop answers the load
    NetRemote  net_remote = {};          // settings and actions from devices (net_remote.h)
    bool       net_remote_ready = false;
};

// Starting and stopping
bool net_prepare(App* app);
void net_shutdown_all(App* app);

// A device asked for a game
void net_answer_load(App* app, NetContentStatus status);
void net_answer_load_refused(App* app);

// Once per loop
void net_update(App* app);

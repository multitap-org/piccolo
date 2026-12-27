#pragma once

// What connected devices are told and what they ask for: the game's state,
// the actions, controllers and devices, the speed test, the stream, the
// games list.
// (app_net_remote.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>
#include <vector>

#include "app_second.h"
#include "frame_delay.h"
#include "device_name.h"
#include "headless.h"
#include "libretro.h"
#include "net_access.h"
#include "net_host.h"
#include "net_remote.h"
#include "net_service.h"
#include "net_speed.h"
#include "net_stream.h"
#include "net_trust.h"
#include "net_window.h"
#include "session_widget.h"

struct App;

// Connected devices: what app_net_remote.cpp keeps between frames (app->remote).
struct AppRemote
{
    bool       streaming = false;    // a device is streaming (remote play): frames and audio are handed over
    // stream_tuning (net_stream.h): what streaming devices asked for, kept only
    // here (never in the settings or the files: a crash leaves nothing changed).
    bool            stream_tuning_set[NET_MAX_PEERS] = {};
    NetStreamTuning stream_tuning_asked[NET_MAX_PEERS];
    uint64_t        stream_tuning_order[NET_MAX_PEERS] = {};   // the newest request wins
    uint64_t        stream_tuning_count = 0;
    bool            stream_tuning_on = false;   // one applies now (`stream_tuning`)
    NetStreamTuning stream_tuning;
    int32_t         stream_tuning_from = -1;    // the peer whose request applies
    AutoFrameDelay  stream_auto_delay = {};     // AUTO for the stream: its own, never saved
    uint64_t        stream_delay_last_ns = 0;
    NetStreamTuning stream_tuning_sent[NET_MAX_PEERS];   // the result each was last told
    bool            stream_tuning_told[NET_MAX_PEERS] = {};
    uint32_t   stream_loop = 0;          // the loop number the stream carries
    uint64_t   stream_serial = 0;        // the core frame last handed over (a repeat isn't sent again)
    bool       stream_frame_owed = false;   // a stream started or asked for a keyframe: the shown frame goes again
                                            // even if no core frame runs (paused), or that device gets nothing
    // Each device streams the console of its port (net_follow_stream_sources,
    // under the lock): which sources someone watches, for net_stream_frame
    // (outside it). Source 0 is console 1 (the game), N console N + 1.
    bool       source_watched[NET_SERVICE_MAX_SOURCES] = {};
    bool       source_played[NET_SERVICE_MAX_SOURCES] = {};   // ...by a device whose port plays that console
    uint64_t   console_serial[APP_LINK_FOLLOWERS_MAX] = {};   // a link console's frame last handed over
    AppConsoleStream console_stream;                          // a link console's take (reused)
    std::vector<int16_t> console_slowed;                      // ... its sound in slow motion (reused)
    uint32_t   console_offer_sent[NET_MAX_PEERS] = {};   // the console each streaming device was last offered (0 = none)
    Headless   headless;                      // HEADLESS MODE: piccolo's window away (headless.h)
    bool       headless_asked[NET_MAX_PEERS] = {};   // GO HEADLESS from this device: its console leaves piccolo's screen
    uint64_t   headless_pad_ms[NET_MAX_PEERS] = {};   // ...it stopped its stream then, its pad still on a port (0: no)
    bool       headless_given_back = false;   // one of them just gave its console back: the window returns
    SessionWidgetPeople people;               // who plays and who watches from another device (the session widget)
    char       user_name[NET_MAX_PEERS][NET_USER_NAME_SIZE] = {};   // each device's NICKNAME (user_name; "": it said none)
    bool       headless_noise = false;        // every console is away and MINIMIZE TO TRAY is off: white noise
    char       peer_language[NET_MAX_PEERS][8] = {};   // what each device asked for ("" = English)
    bool       fast_forward[NET_MAX_PEERS] = {};   // FAST FORWARD held, per peer
    bool       slow_motion[NET_MAX_PEERS] = {};    // ... and SLOW MOTION
    NetRemoteGame actions_sent;      // what the action lists last said (sent again when it changes)
    uint64_t   controllers_sent[NET_MAX_PEERS] = {};   // a summary of the controllers each device was last sent
    bool       devices_wanted[NET_MAX_PEERS] = {};     // asked for `devices` once: gets it again on changes
    uint64_t   devices_sent[NET_MAX_PEERS] = {};       // a summary of the `devices` each was last sent
    NetSpeedSender   speed_sender;     // a speed test, down (one at a time)
    NetSpeedReceiver speed_receiver;   // a speed test, up
    bool             speed_reporting = false;   // the sender finished: its report goes out
    std::vector<NetSpeedSummary> speed_results;  // what devices' speed tests found (SETTINGS > NETWORK)
    NetCaps          actions_caps[NET_MAX_PEERS] = {};    // what each device's action list was made for
    // What the devices were last told runs (game_state): sent again when it changes.
    std::string sent_core;           // "" = nothing runs
    std::string sent_content;
};

// The game's state
void net_send_game_state(App* app, uint32_t peer);
void net_follow_game_state(App* app);

// HEADLESS MODE
void headless_tell(App* app);
void headless_back(App* app, bool pause);
// The game is played elsewhere only, with piccolo's window away or on white
// noise: no sound here, and its menus don't pause the game.
bool headless_game_away(const App* app);
// This device no longer sees the game (it left, or, still `connected`, it
// stopped its stream or lost STREAM): its GO HEADLESS ends. A game alone
// pauses, since nobody plays it, unless the device goes on with its pad
// (GAMEPAD, on piccolo's screen).
void headless_peer_gone(App* app, uint32_t peer, bool connected);
// Every loop: who plays and who watches from another device (AppRemote::people).
void net_follow_people(App* app);
// Every loop, after net_follow_stream_sources: GO HEADLESS takes the asking
// device's console off piccolo's screen (Andrés, 2026-12-25); once they are
// all away, the window goes to the tray, or shows white noise with MINIMIZE
// TO TRAY off (SETTINGS > NETWORK > STREAMING). It comes back when asked
// here, when a device gives its console back, and, with RESTORE
// AUTOMATICALLY, when the device that used GO HEADLESS disconnects.
void headless_follow(App* app);

// Actions
void net_send_actions(App* app, uint32_t peer, uint32_t id);

// Controllers
void net_send_controllers(App* app, uint32_t peer, uint32_t id);

// Following changes, and the remote's messages
void net_follow_remote(App* app);
void net_remote_message(App* app, const NetAccessEvent* event, const char* device);

// Speed test
void net_speed_request(App* app, const NetAccessEvent* event);
void net_speed_result(App* app, const NetAccessEvent* event, int32_t device_now);
void net_speed_update(App* app);

// The stream
void net_follow_stream_tuning(App* app);
void net_stream_message(App* app, const NetAccessEvent* event, const char* device);
void net_follow_join(App* app);
// A device silent for NET_SESSION_SILENT_MS (multitap-net's net_timing.h;
// Andrés, 2026-12-17) keeps its session, pads and ports up to
// NET_SESSION_HOLD_MS; meanwhile its pads give neutral input. Each frame,
// under the service's lock.
void net_follow_silence(App* app);
void net_follow_stream_sources(App* app);
// Each loop, after this machine's own cursors: a device's finger or mouse on
// the picture it is streamed is the cursor of the port its pad plays on (the
// DS's touch screen), on the console that port plays. One with no port moves
// nothing.
void net_apply_pointers(App* app);
// Each streaming device's ▶ GBA N: the console it may start on its port (console_offer).
void net_follow_console_offers(App* app);
void net_stream_frame(App* app);

// Games
void net_games_message(App* app, const NetAccessEvent* event, const char* device);

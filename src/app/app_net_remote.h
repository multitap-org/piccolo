#pragma once

// What connected devices are told and what they ask for: the game's state,
// the actions, controllers and devices, the speed test, the stream, the
// games list.
// (app_net_remote.cpp; each function's comment is at its definition.)

#include "app_types.h"

struct App;

// Connected devices: what app_net_remote.cpp keeps between frames (app->remote).
struct AppRemote
{
    bool       net_streaming = false;    // a device is streaming (remote play): frames and audio are handed over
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
    Headless   headless;                      // GO HEADLESS: a streaming device has the game (headless.h)
    char       net_peer_language[NET_MAX_PEERS][8] = {};   // what each device asked for ("" = English)
    bool       net_fast_forward[NET_MAX_PEERS] = {};   // FAST FORWARD held, per peer
    NetRemoteGame net_actions_sent;      // what the action lists last said (sent again when it changes)
    uint64_t   net_controllers_sent[NET_MAX_PEERS] = {};   // a summary of the controllers each device was last sent
    bool       net_devices_wanted[NET_MAX_PEERS] = {};     // asked for `devices` once: gets it again on changes
    uint64_t   net_devices_sent[NET_MAX_PEERS] = {};       // a summary of the `devices` each was last sent
    NetSpeedSender   net_speed_sender;     // a speed test, down (one at a time)
    NetSpeedReceiver net_speed_receiver;   // a speed test, up
    bool             net_speed_reporting = false;   // the sender finished: its report goes out
    std::vector<NetSpeedSummary> net_speed_results;  // what devices' speed tests found (SETTINGS > NETWORK)
    NetCaps          net_actions_caps[NET_MAX_PEERS] = {};    // what each device's action list was made for
    // What the devices were last told runs (game_state): sent again when it changes.
    std::string net_sent_core;           // "" = nothing runs
    std::string net_sent_content;
};

// The game's state
void net_send_game_state(App* app, uint32_t peer);
void net_follow_game_state(App* app);

// GO HEADLESS
void headless_tell(App* app);
void headless_back(App* app, bool pause);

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
void net_stream_frame(App* app);

// Games
void net_games_message(App* app, const NetAccessEvent* event, const char* device);

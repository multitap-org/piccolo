#pragma once

// Games that live on another device (Andrés, 2027-01-01): a start whose
// content is a device's address (device_address.h) waits here while
// device_game.h brings its files to the cache, then starts from there like any
// other. LOAD GAME's listings of a device's folders come from here too.
// (app_devices.cpp; each function's comment is at its definition.)
//
// The address stays the game's name everywhere: RECENT, CONTINUE, the running
// marker. Only app_devices_file turns it into the file here.

#include <cstdint>
#include <string>

#include "device_browse.h"
#include "device_game.h"
#include "device_game_link.h"
#include "device_game_window.h"
#include "game_choice.h"

struct App;

struct AppDevices
{
    DeviceGame       game;     // the worker that brings a game
    DeviceBrowse     browse;   // the one that lists LOAD GAME's folder
    DeviceGameLink   link;     // FILE MANAGER's connection, for either (one at a time)
    DeviceGameStatus status;   // the worker's, read once per loop

    std::string      browsed;              // the folder `browse` was asked for ("": none)
    bool             picker_seen = false;  // LOAD GAME is open, and the paired devices were looked for
    bool             waiting = false;      // `choice` waits for its files, or for an answer to why they can't come
    FilePickerChoice choice = {};
    std::string      device_name;
    bool             file_only = false;    // LOAD GAME looks inside an archive: nothing starts
    bool             to_load = false;      // `file_only` is for FILE MANAGER's LOAD (app_load.h), not LOAD GAME
    bool             resume_skip = false;  // `choice` was asked with RESTART (AppSavestates::resume_skip)
    bool             link_busy = false;    // FILE MANAGER was copying: the other device wasn't asked
    uint64_t         free_bytes = 0;       // the failure was no_space: what this device has
    uint64_t         began_ms = 0;
    // The rate shown, over about a second.
    uint64_t         rate_ms = 0;
    uint64_t         rate_bytes = 0;
    uint32_t         rate_kbps = 0;

    // The last one that came whole: what its address is here.
    std::string      here_address;
    std::string      here_core;            // the core it came for: its save and own folder are this one's
    std::string      here_path;
    std::string      here_folder;          // its own folder for saves and states ("": none)
    std::string      here_device_name;
    bool             here_fresh = false;   // it just came: the start that waited takes it as it is
};

// Starting
bool app_devices_take_start(App* app, const FilePickerChoice* choice);
void app_devices_update(App* app);
void app_devices_cancel(App* app);
std::string app_devices_file(const App* app, const char* content_path);
const char* app_devices_own_folder(const App* app, const char* content_path);

// LOAD GAME
void app_devices_picker(App* app);
std::string app_devices_open_folder(const App* app, const char* folder);
void app_devices_bring_archive(App* app, const char* address, bool to_load);

// The connection: who uses it now, and letting it go
bool app_devices_busy(const App* app);
void app_devices_stop(App* app);

// Its window (device_game_window.h)
bool app_devices_window_open(const App* app);
void app_devices_window_state(const App* app, DeviceGameWindowState* state);
void app_devices_window_apply(App* app, const DeviceGameWindowAction* action);

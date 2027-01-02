#pragma once

// TOOLS > NETPLAY (windows/netplay_window.h, and netplay_panel.h where it is
// pages of the one panel), the app's part of it: the lists
// of GAME ROOMS while they are on screen, the core a room needs, what the
// window shows and what was pressed there. The room this device hosts is
// app_guest.h, the one it joins app_join.h. (app_netplay.cpp; each function's
// comment is at its definition.)

#include <cstdint>
#include <vector>

#include "game_rooms.h"
#include "lan_rooms.h"
#include "link_join.h"
#include "netplay_window.h"
#include "public_rooms.h"
#include "session_widget.h"

struct App;

// JOINING's core and the downloader (settings_state.core_updater).
enum class NetplayCoreGet
{
    idle,
    asked,        // its list was asked for (once per join), to know whether it has the core
    installing,   // INSTALL or UPDATE is on its way
    failed,       // that, or its list, didn't come: INSTALL or UPDATE tries again
};

struct AppNetplay
{
    NetplayWindow window;
    LanRoomScan   lan;                              // LOCAL GAME ROOMS, while on screen
    PublicRooms   public_rooms;                     // PUBLIC GAME ROOMS, while on screen
    std::vector<LinkJoinInstalled> installed;       // the cores here, read when the lists open and on REFRESH
    std::vector<GameRoom>          rooms;           // both lists' rows
    uint64_t       rows_ms = 0;                     // when they were last gathered
    uint64_t       lan_retry_ms = 0;                // the local network couldn't be asked: not again before this
    NetplayCoreGet core_get = NetplayCoreGet::idle;
    bool           tab_seen = false;                // the QUICK MENU is on its NETPLAY tab, since an earlier loop
};

void open_netplay_window(App* app);
void app_open_netplay(App* app, NetplayPage page);
bool app_netplay_panel_up(const App* app);
bool netplay_lists_offered(const App* app);
void app_netplay_room_name(const App* app, const char** mode, char* out, size_t out_size);
void app_netplay_update(App* app);
void app_netplay_fill(App* app, NetplayWindowState* state);
void app_netplay_apply(App* app, const NetplayWindowAction* action);
void app_netplay_closed(App* app);
void app_netplay_follow_players(App* app, SessionWidgetPeople* people);
void app_netplay_shutdown(App* app);

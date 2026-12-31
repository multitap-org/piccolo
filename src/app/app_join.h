#pragma once

// A netplay room joined (Andrés, 2026-12-28 and 29): picked from NETPLAY's
// GAME ROOMS (app_join_prepare: this device gets ready, then asks its host) or
// by its invite link, which app_join_handle_links hands to
// app_join_link (no EXPERIMENTAL check needed). The connection is a guest
// NetClientService (frontends-common), its process net/link_join.h; NETPLAY
// shows it (app_netplay.h). Once our game runs with the room's core, it goes
// over the connection as the client of our seat (net/netplay_link.h, or
// app_rollback.h for a ROLLBACK or a LINK CABLE one). (app_join.cpp; each function's comment
// is at its definition.)

#include <string>
#include <vector>

#include "file_picker.h"
#include "game_finder.h"
#include "game_rooms.h"
#include "link_join.h"
#include "net_client_service.h"
#include "net_guest.h"

struct App;

struct AppJoin
{
    LinkJoin         join;
    GameRoom         room;                   // the one picked from GAME ROOMS (join.prepared, or it was)
    char             host[NET_GUEST_MAX_NAME + 1] = {};   // its host's name, "" until it is known
    NetClientService service;                // the connection to the room's host, while service_running
    bool             service_running = false;
    bool             netpacket_net = false;  // our game is on the network (app_netplay_on as the seat's guest)
    bool             picking = false;        // LOAD GAME is open for SELECT GAME
    bool             picking_host_game = false;   // ...of HOST'S GAME
    GameFinder       host_game;              // LINK CABLE: the host's game on this device, until the join is over
    bool             other_host_game = false;     // what was picked for it isn't it: JOINING says so
    bool             other_game = false;     // ...and what was picked isn't the ROLLBACK room's game: JOINING says so
    uint64_t         checked_ms = 0;         // when the room's core was last looked for (again while it's missing)
    uint32_t         running_seen = 0;       // AppFiles::game_starts of the running game already offered (0: none)
    uint32_t         pressed_starts = 0;     // AppFiles::game_starts when JOIN ROOM started our game
    uint32_t         game_starts = 0;        // ...and the start that is the room's game (from `checking` on)
    bool             take_running = false;   // the browser's join panel: join with the game that runs (app_join_link_running)
};

// piccolo:// links handed to piccolo, once per loop: an invite link among them.
void app_join_handle_links(App* app);
bool app_join_link(App* app, const NetGuestLink* link, const char* beacon);
bool app_join_link_running(App* app, const NetGuestLink* link, const char* beacon);
void app_join_prepare(App* app, const GameRoom* room);
void app_join_installed_cores(App* app, const char* name, std::vector<LinkJoinInstalled>* installed);
void app_join_check_core_now(App* app);
void app_join_update(App* app);
void app_join_pick_game(App* app, bool host_game);
void app_join_press(App* app);
void app_join_cancel(App* app);
void app_join_leave(App* app);
bool app_join_picked(App* app, const FilePickerChoice* picked);
void app_join_game_ending(App* app);
void app_join_shutdown(App* app);

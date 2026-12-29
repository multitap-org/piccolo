#pragma once

// JOIN: this device joins a netplay LINK room by its invite link
// (Andrés, 2026-12-28; no EXPERIMENTAL check needed). handle_links
// (app_guest.cpp) hands a parsed guest link here; the connection is a guest
// NetClientService (frontends-common), its process net/link_join.h, its
// window windows/join_window.h. Once our game runs with the room's core, its
// netpacket goes over the connection as the client of our seat
// (net/netplay_link.h). A room found on the local network (NETPLAY > JOIN
// A ROOM > LOCAL NETWORK, net/lan_rooms.h) is asked instead (app_join_lan):
// connected straight to its host, JOIN waits for the host's user to accept,
// then goes on as a link's join. (app_join.cpp; each function's comment is
// at its definition.)

#include "file_picker.h"
#include "join_window.h"
#include "lan_rooms.h"
#include "link_join.h"
#include "net_client_service.h"
#include "net_guest.h"

struct App;

struct AppJoin
{
    LinkJoin         join;
    JoinWindow       window;
    NetClientService service;                // the connection to the room's host, while service_running
    bool             service_running = false;
    bool             netpacket_net = false;  // our game's netpacket is on the network (netplay_link_on as a client)
    bool             picking = false;        // LOAD GAME is open for PICK GAME
    uint64_t         checked_ms = 0;         // when the room's core was last looked for (again while it's missing)
    uint32_t         pressed_starts = 0;     // AppFiles::game_starts when JOIN was pressed
    uint32_t         game_starts = 0;        // ...and the start that is the room's game (from `checking` on)
    bool             take_running = false;   // the browser's join panel: join with the game that runs (app_join_link_running)
    // LOCAL NETWORK's list, while it's on screen (app_join_rooms).
    LanRoomScan              lan;
    std::vector<std::string> lan_cores;      // the installed cores' library names, read when the list opens and on REFRESH
    std::vector<LanRoomRow>  lan_rows;
};

bool app_join_link(App* app, const NetGuestLink* link, const char* beacon);
bool app_join_link_running(App* app, const NetGuestLink* link, const char* beacon);
bool app_join_lan(App* app, const LanRoomRow* room);
bool app_join_lan_offered(const App* app);
void app_join_rooms(App* app);
void app_join_refresh_rooms(App* app);
void app_join_update(App* app);
void app_join_fill(App* app, JoinWindowState* state);
void app_join_apply(App* app, const JoinWindowAction* action);
void app_join_window_closed(App* app);
bool app_join_picked(App* app, const FilePickerChoice* picked);
void app_join_game_ending(App* app);
void app_join_shutdown(App* app);

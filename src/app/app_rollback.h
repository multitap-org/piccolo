#pragma once

// NETPLAY's ROLLBACK mode in the app (net/rollback_play.h does the playing):
// who turns it on, what it stops meanwhile, and what the player is told.
//
// A netplay room's game goes on the network by app_netplay_on, from the host's
// side (app_guest.cpp) and from the guest's (app_join.cpp) alike: the core's
// netpacket in a PASSTHROUGH room, the rollback in a ROLLBACK or a LINK CABLE one.
//
// While two games are tied (app_rollback_tied): no REWIND, DVR, state loads,
// FAST FORWARD or SLOW MOTION on either device (app_second.cpp's gates, shared
// with LINK). PAUSE and SOFT RESET are the host's and happen on both. The
// guest's game is the host's, so nothing of it is saved on the guest's device.
//
// LINK CABLE: each player keeps their own game and save, SOFT RESET is each
// one's own, and the other player's game is looked for among this device's
// (net/game_finder.h) before the two are joined.

#include <cstdint>
#include <string>
#include <vector>

#include "game_finder.h"
#include "guest_session.h"
#include "net_guest.h"
#include "net_link_pipe.h"
#include "rollback_play.h"

struct App;

struct AppRollback
{
    RollbackPlay     play;
    RollbackPlayStep told_step = RollbackPlayStep::off;   // the step the player was last told about
    uint64_t         step_ms = 0;                         // when it began
    bool             told_paused = false;                 // guest: THE HOST PAUSED THE GAME was said
    bool             told_state = false;                  // the state takes a while: said once a round
    // Whether this game's core can (asking a core its state's size may be
    // slow): by its start, asked again now and then while it can't.
    uint32_t         offered_start = 0;
    uint64_t         offered_ms = 0;
    bool             offered = false;
    uint32_t         cable_start = 0;                     // the same for LINK CABLE
    uint64_t         cable_ms = 0;
    bool             cable_offered = false;
    GameFinder       finder;                              // LINK CABLE, host: the guest's game on this device
};

// The session's frames go through the play from now on (it leaves them alone
// while no ROLLBACK room is on).
void app_rollback_startup(App* app);
// Every loop, after the host's and the guest's side did theirs.
void app_rollback_update(App* app);

// The running game's core can play by ROLLBACK.
bool app_rollback_offered(App* app);
// ...and by LINK CABLE, both consoles on each device (not in the browser: it has one core).
bool app_rollback_cable_offered(App* app);
// Where another player's game is looked for: the game folders, and the running game's.
void app_rollback_search_folders(const App* app, std::vector<std::string>* folders);
bool app_rollback_tied(const App* app);
// Tied as the guest: PAUSE (and ROLLBACK's RESET) isn't ours. Said when `say`.
bool app_rollback_host_decides(App* app, bool say);
// SOFT RESET while tied as the host (LINK CABLE: either player, their own
// console): on both devices at the same frame. False: the app resets the core.
bool app_rollback_reset(App* app);
// What a guest's play that is over says, or nullptr (the host left: the connection tells that).
const char* app_rollback_end_text(const App* app);

// The running game on `pipe`: LINK's netpacket or the rollback, by `room`'s
// mode, as the host (seat 0) or as seat `seat`'s guest. False (logged) if it can't.
bool app_netplay_on(App* app, NetLinkPipe* pipe, const NetGuestNetplayRoom* room, uint8_t seat);
void app_netplay_off(App* app, NetLinkPipe* pipe);
void app_rollback_shutdown(App* app);

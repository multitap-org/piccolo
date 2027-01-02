#pragma once

// TOOLS > NETPLAY (Andrés, 2026-12-29; the mockup docs/mockups/netplay-flow):
// one window, no tabs, made of sections that fold. It is the desktop's: on
// phones, TVs and consoles the same things are pages of the one panel
// (netplay_pages.h), with the same state, actions and texts (netplay_text.h). What this device is doing
// picks the ones that show (netplay_view), and each section only draws itself:
//
//                              GAME ROOMS  HOST THIS GAME  JOINING  ROOM
//   looks around, no game      x
//   looks around, with a game  x           x
//   gets ready, or waits                                   x
//   is in a room                                                    x
//
//   +- NETPLAY -------------------------------------------------------+
//   |  v GAME ROOMS                                                   |
//   |  FILTER [ POKEMON EMERALD               v ]          [ REFRESH ]|
//   |  HOST          GAME             MODE      SEATS   PING  STATUS  |
//   |  PUBLIC GAME ROOMS                                              |
//   |  LIVELY LYNX   POKEMON EMERALD  ROLLBACK  1 FREE  32 MS READY   |
//   |  LOCAL GAME ROOMS                                               |
//   |  --                                                             |
//   |  [ JOIN ROOM                                                  ] |
//   |  v HOST THIS GAME                                               |
//   |  MODE  [ STREAM ][ ROLLBACK ][ LINK CABLE ][ PASSTHROUGH ]      |
//   |  ROOM  [ PRIVATE ][ PUBLIC ]                                    |
//   |  [ CREATE ROOM                                                ] |
//   |  (the focused item's help)                                      |
//   +-----------------------------------------------------------------+
//
// - GAME ROOMS: the rooms on the beacon's list and on the local network
//   (game_rooms.h). JOIN ROOM (or a press on the row already picked) opens
//   JOINING. The FILTER starts on the running game each time the window opens.
// - HOST THIS GAME: what CREATE ROOM makes (netplay_room.h). Every mode shows;
//   the ones the running core can't do are greyed, and their help says why.
// - JOINING: this device gets the core and the game ready, and only then asks
//   the host (link_join.h). The core never changes by itself: a button
//   installs or updates it. A LINK CABLE room needs the host's game here too
//   (HOST'S GAME). An invite link opens this section directly.
// - ROOM: who is in, the host's and the guests' alike. COPY LINK, SHOW QR (a
//   window of its own, INVITE) and CLOSE ROOM for the host; LEAVE ROOM for a guest.
//
// Only JOINING's title says the room's game and mode beside it: the host and
// the players in it know them already (Andrés, 2026-12-31).
//
// Closing the window keeps a room open, and stops a join that isn't in yet.
//
// Split like every window: the app fills NetplayWindowState (app_netplay.cpp),
// netplay_window_draw draws it and records the presses in
// NetplayWindowAction, and the app does what was asked.
//
// FILTER is a field that unfolds its four choices under it, not a list with
// lists inside.

#include <cstdint>
#include <string>
#include <vector>

#include "game_rooms.h"
#include "guest_session.h"
#include "link_join.h"
#include "localization.h"
#include "net_guest.h"
#include "netplay_pages.h"
#include "netplay_room.h"
#include "qr_view.h"
#include "retro_ui_font.h"

struct NetplayWindow
{
    bool open = false;
    NetplayPanel panel;                   // `panel.on`: pages of the one panel, and nothing below but `filter` and its lists
    bool rooms_open = true;               // GAME ROOMS isn't folded (the lists are asked for only then)
    bool filter_open = false;             // FILTER's rows are unfolded under it
    bool qr_open = false;                 // SHOW QR's window
    NetplayView shown = NetplayView::looking;   // drawn last
    bool entering = false;                // the window opened, or `shown` changed: this frame puts the focus where it's of use
    NetplayJoinFocus join_focus = NetplayJoinFocus::none;   // JOINING: the step whose button had the focus last
    QrView qr;
    GameRoomFilter filter;
    bool     picked = false;              // a room is picked
    GameRoom pick;                        // it (kept as it was picked: the lists change under it)
    // What FILTER's lists offer, gathered while its rows are unfolded.
    std::vector<std::string> titles;
    std::vector<std::string> cores;
};

// The core a room needs, on this device.
enum class NetplayCoreStep
{
    checking,        // looked for, or the downloader's list is on its way
    ready,
    unverified,      // it can be used, but a build id is unknown
    missing,         // INSTALL
    different,       // another version or build than the host's: it can be used, with a warning
    outdated,        // ...and there is an update: UPDATE
    host_outdated,   // ...and it is the newest: the host's is older
    running,         // ...and there is an update, but the game that runs uses it
    not_offered,     // missing, and CORE MANAGER doesn't have it
    downloading,
    failed,          // the download didn't work: it can be tried again
};

// The host's game of a LINK CABLE room, on this device.
enum class NetplayHostGame
{
    not_needed,      // another mode: its guests need the one they play
    core_first,      // not looked for until this device has the room's core
    looking,
    here,
    missing,         // SELECT GAME
};

// JOINING.
struct NetplayJoinState
{
    LinkJoinStep     step = LinkJoinStep::idle;
    char             host[NET_GUEST_MAX_NAME + 1] = {};
    bool             room_known = false;      // an invite link's room: not until the host says it
    NetGuestNetplayRoom room;
    uint32_t         seats_free = 0;          // as the list said (0: not known)
    NetplayCoreStep  core = NetplayCoreStep::checking;
    bool             core_here = false;       // installed, but not the host's build: UPDATE, not INSTALL, and a warning
    float            progress = 0.0f;         // downloading: 0..1
    char             game[256] = {};          // the game picked, its file's name ("": none yet)
    bool             other_game = false;      // the one just picked isn't the ROLLBACK room's
    NetplayHostGame  host_game = NetplayHostGame::not_needed;
    bool             other_host_game = false; // the file just picked for it isn't it
    bool             may_pick = false;
    bool             may_join = false;        // JOIN ROOM
    bool             asking = false;          // the host was asked: `seconds_left` to answer
    uint32_t         seconds_left = 0;
    NetClientRefusal refusal = NetClientRefusal::none;   // why the last ask didn't work
    uint32_t         again_seconds = 0;       // ...and how long until it can ask again
};

// ROOM, as its guest.
struct NetplayGuestState
{
    char            host[NET_GUEST_MAX_NAME + 1] = {};
    NetGuestNetplayRoom room;
    uint8_t         seat = 0;                 // ours
    NetGuestPlayers players;                  // the host first; empty until it says so
    bool            ping_known = false;       // to the host
    uint32_t        round_trip_ms = 0;
};

struct NetplayWindowState
{
    const Localization* strings = nullptr;
    NetplayView         view = NetplayView::looking;
    // GAME ROOMS.
    bool                rooms_offered = false;   // EXPERIMENTAL FEATURES > NETPLAY, and not in the browser
    bool                browser = false;
    bool                internet = false;        // the beacon's list is asked for
    bool                public_loaded = false;   // ...and came
    bool                public_failed = false;   // ...or the last ask for it didn't work
    const std::vector<GameRoom>* rooms = nullptr;
    const char*         running_game = "";       // the running game's title, "" none
    const char*         running_core = "";       // ...and its core's library_name
    // HOST THIS GAME and ROOM.
    const GuestSession* session = nullptr;
    NetplayRoomState    room;
    NetplayJoinState    join;
    NetplayGuestState   guest;                   // its seat names are `room`'s
    // The panel's (netplay_panel.h).
    PanelStrip          strip;                   // the QUICK MENU's tabs when it is under it, NETPLAY's lit
    PanelLevel          level = PanelLevel::none;   // the tab lit at the strip's foot: TOOLS without a game
    bool                panel_was_up = false;    // another level was up: it doesn't slide in
};

enum class NetplayWindowPress
{
    none,
    refresh,      // GAME ROOMS' REFRESH
    pick_room,    // JOIN ROOM on `room`: JOINING opens
    get_core,     // INSTALL or UPDATE
    pick_game,    // SELECT GAME
    pick_host_game,   // ...of a LINK CABLE room's HOST'S GAME
    join,         // JOINING's JOIN ROOM
    cancel,       // JOINING's CANCEL
    leave,        // LEAVE ROOM
    closed,       // the window's X, the panel's too
    back,         // the panel's ◀
};

struct NetplayWindowAction
{
    NetplayWindowPress press = NetplayWindowPress::none;
    GameRoom           room;       // pick_room
    NetplayRoomAction  hosted;     // HOST THIS GAME and our ROOM
    PanelLevel         foot = PanelLevel::none;   // the panel: a tab of the strip's foot
    int32_t            level_tab = -1;            // ... a QUICK MENU's tab (QuickMenuPage)
};

// What this device is doing: a join on its way comes first (an invite link
// may be opened while a room of ours is up, which ends once the game joins).
NetplayView netplay_view(const GuestSession* session, LinkJoinStep step);

// Opens it, with FILTER on the running game (`running_game`, "" none, on
// `running_core`) and what may link with it. Already open: nothing changes.
void netplay_window_open(NetplayWindow* window, const char* running_game, const char* running_core);
void netplay_window_draw(NetplayWindow* window, const NetplayWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                         NetplayWindowAction* action);

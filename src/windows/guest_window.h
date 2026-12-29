#pragma once

// TOOLS > NETPLAY (guest links, design-notes "Guest links", Andrés
// 2026-11-22; NETPLAY, the mockup docs/mockups/netplay, Andrés 2026-12-28):
// one window with two tabs, HOST THIS GAME and JOIN A ROOM, like PAIR's two
// modes. It opens on HOST THIS GAME while a game runs, else on JOIN A ROOM.
//
//   +- NETPLAY ----------------------------------------------+
//   |  [ HOST THIS GAME          ][ JOIN A ROOM              ] |
//   |  [ preview  ]  GAME                                       |
//   |  [   16:9   ]  TEENAGE MUTANT NINJA TURTLES IV            |
//   |  MODE   [ STREAM ]     (NETPLAY on, a netpacket core)     |
//   |  INVITE ------------------------------------------------- |
//   |  [QR     ]  [ COPY LINK                                 ] |
//   |  [       ]  [ REFRESH LINK                              ] |
//   |  GUESTS ------------------------------------------------- |
//   |  PLAYERS [- 2 +]                    SPECTATORS [- 2 +]    |
//   |  | IN NOW        PLAYERS 1 OF 2   SPECTATORS 0 OF 2     | |
//   |  | KITCHEN PC    PLAYER, PORT 2     ping  [KICK] [BAN]  | |
//   |  [ STOP NETPLAY              ][ CLOSE                   ] |
//   |  (the focused item's help, with keys or a gamepad)        |
//   +-----------------------------------------------------------+
//
//   +- NETPLAY ----------------------------------------------+
//   |  [ HOST THIS GAME          ][ JOIN A ROOM              ] |
//   |  LINK  [ PICCOLO://JOIN/...                ] [ PASTE ]   |
//   |  [ JOIN                                                 ] |
//   |  [ CLOSE                                                ] |
//   +-----------------------------------------------------------+
//
// HOST THIS GAME: before the link the QR's square says NO LINK YET and the
// first button is CREATE LINK. It makes the link and, once it's ready,
// copies it: the notification cards say LINK COPIED TO THE CLIPBOARD
// (guest_window_add_hud) when the copy worked (a browser refuses one that
// isn't right after a click). With no clipboard (KMSDRM, a console) COPY LINK
// is greyed out and its help says to scan the QR. The host is never counted
// as a guest. Every help (why CREATE LINK is greyed, what MODE does) is the
// item's tooltip, which the help bar shows for the focused item when keys or
// a gamepad drive the UI: no description lines under the controls.
//
// Closing the window keeps the link; STOP NETPLAY, closing the game,
// loading another one, networking stopping, or quitting ends the session
// (guest_session.h: the link, its card, what each guest was told; the app
// decides when, app_guest.cpp). HARD RESET (the same game and core again)
// keeps it (Andrés, 2026-11-25).
//
// MODE (EXPERIMENTAL FEATURES > NETPLAY, only while the running core gave
// netpacket; Andrés, 2026-12-28): STREAM or LINK, under the game, as in the
// mockup's 1A. In LINK the GUESTS part lists the consoles instead of PLAYERS
// and SPECTATORS: CONSOLE 1 is THIS DEVICE, each seat's guest is the next
// console (or FREE), with KICK and BAN. A LINK room is listed on the local
// network too (net/lan_rooms.h), and a device that found it there asks to
// join: under the consoles, ASKING TO JOIN lists each ask with where it came
// from (LOCAL NETWORK), ACCEPT and REFUSE (the mockup's 2B); ACCEPT gives
// it the next free console. Over the game the same ask is a card with HOLD
// START TO ACCEPT (net/join_asks.h, the mockup's 2A).
//
//   |  ASKING TO JOIN                                         |
//   |  BRAVE OTTER    LOCAL NETWORK       [ACCEPT] [REFUSE]   |
//
// JOIN A ROOM has two sections that fold while EXPERIMENTAL FEATURES >
// NETPLAY is on (the mockup's 3A and 3C; PUBLIC ROOMS, 3B, isn't built yet,
// so it isn't shown): LOCAL NETWORK and PASTE LINK, both open at first. Not
// tabs: a tab has none inside, L / R switch the window's (Andrés,
// 2026-12-29). Without NETPLAY, and in the browser (no LAN there), it's the
// link alone, with no header.
//
//   |  v LOCAL NETWORK                                         |
//   |  HOST        GAME          CORE    MODE  SEATS    PING   |
//   |  LIVING ROOM POKEMON EMER. mGBA    LINK  2 FREE   3 MS   |
//   |  [ ASK TO JOIN              ][ REFRESH                 ] |
//   |  v PASTE LINK                                            |
//   |  LINK  [ PICCOLO://JOIN/...                ] [ PASTE ]   |
//   |  [ JOIN                                                ] |
//   |  [ CLOSE                                               ] |
//
// LOCAL NETWORK lists the LINK rooms with a core installed here (the app
// scans while the section is open, app_join.cpp); ASK TO JOIN asks the picked
// room's host, and JOIN's window waits for the answer, then goes on as a
// link's join. The rows' help says how rooms come and that the host accepts
// each guest; a full room says FULL and can't be asked.
//
// PASTE LINK: an invite link typed or pasted, in either case, and JOIN opens
// it as a link opened from outside does (handle_links: app_join_link, JOIN's
// window). It needs no game and no EXPERIMENTAL check.
//
// Split like every window: guest_window_state fills what the window shows
// from the NetAccess (no GUI), guest_window_text.cpp has the texts and rules
// the QUICK MENU and the browser's page share (no GUI), guest_window_draw draws it from the
// GuestSession (without writing it) and records what was pressed, and
// guest_window_apply stores the presses that are the session's (GUESTS, ROLE,
// KICK, the link copied) through guest_session_* under the network lock (no
// GUI). CREATE LINK, REFRESH LINK and STOP NETPLAY need the app: apply hands
// them back to app_guest.cpp. PASTE and JOIN are the app's alone:
// guest_apply takes them before apply is called.
//
// The window keeps only what it shows: whether it is open, its tab, the
// preview, the link's QR and the link being typed.

#include <cstdint>
#include <string>
#include <vector>

#include "guest_session.h"
#include "hud_view.h"
#include "input_net.h"
#include "join_asks.h"
#include "lan_rooms.h"
#include "localization.h"
#include "video_texture.h"
#include "net_access.h"
#include "net_guest.h"
#include "piccolo_text.h"
#include "qr_view.h"

#include "retro_ui_font.h"

// What app_ui.cpp does itself (it needs the frame and the card upload).
enum class GuestWindowPress
{
    none,
    make_link,
    new_link,
    end,
    enable_network,    // ENABLE NETWORK: networking on for this run (app_net.cpp)
    enable_internet,   // ENABLE INTERNET DISCOVERY: the beacon on for this run (app_net.cpp)
    paste,             // JOIN A ROOM's PASTE: the clipboard's text into the link field
    join,              // JOIN A ROOM's JOIN: the link field's room opens (app_join_link)
    ask_room,          // LOCAL NETWORK's ASK TO JOIN: the picked room's host is asked (app_join_lan)
    refresh_rooms,     // LOCAL NETWORK's REFRESH: the LAN is asked again
};

enum class GuestWindowTab
{
    host,   // HOST THIS GAME
    join,   // JOIN A ROOM
};

struct GuestWindow
{
    bool open = false;
    // The card's picture in the window (drawn like QUICK MENU's thumbnails),
    // taken from the same frame as the card's (guest_capture, app_guest.cpp).
    VideoTexture          preview;
    std::vector<uint32_t> preview_pixels;        // XRGB8888, uploaded on the next frame
    uint32_t              preview_width = 0;
    uint32_t              preview_height = 0;
    bool                  preview_pending = false;
    bool                  has_preview = false;
    QrView                qr;                    // INVITE's link
    GuestWindowTab        tab = GuestWindowTab::host;
    bool                  select_tab = false;    // the tab bar takes `tab` on the next frame
    char                  join_link[NET_GUEST_MAX_LINK + 1] = {};   // JOIN A ROOM's field
    bool                  rooms_open = true;     // LOCAL NETWORK's section isn't folded
    NetAddress            room_pick;             // LOCAL NETWORK's picked room, by its host's address
    bool                  room_picked = false;
};

// A device asking to join (ASKING TO JOIN's row).
struct GuestWindowAsk
{
    uint32_t peer = NET_NO_PEER;
    uint8_t  key[NET_KEY_SIZE] = {};             // which asker (ACCEPT checks it's still the same one)
    char     name[NET_GUEST_MAX_NAME + 1] = {};
};

// One guest in the list.
struct GuestWindowGuest
{
    bool     present = false;                    // a guest is on this peer
    uint8_t  key[NET_KEY_SIZE] = {};             // which guest (KICK checks it's still the same one)
    char     name[NET_GUEST_MAX_NAME + 1] = {};  // "" : it gave none
    int32_t  port = INPUT_NO_PORT;               // where it plays (the router)
    bool     ping_known = false;
    uint32_t round_trip_ms = 0;
    uint8_t  netplay_seat = 0;                   // a LINK room's seat (its console is seat + 1), 0: none yet
    bool     netplay_ready = false;              // its game runs our core: linked
    bool     netplay_unverified = false;         // ...with a build id unknown (a warning)
};

struct GuestWindowState
{
    const Localization* strings = nullptr;
    bool             network = false;            // the network runs (else: NETWORK IS OFF)
    bool             network_enabled = false;    // ENABLE NETWORKING (or its switch): else ENABLE NETWORK is offered
    char             listen_failed[128] = {};    // on but not running: LISTEN FAILED ON PORT n (guest_window_state)
    bool             game = false;               // a game runs (a link needs one)
    bool             internet = false;           // the beacon is on (a link needs it)
    bool             clipboard = true;           // there's one to copy the link to
    bool             paste = true;               // JOIN A ROOM's PASTE can read it (not in a browser, guest_window_state)
    GuestSessionOffer offered;                   // MODE shows when it has more than STREAM
    uint32_t         room_seats = NET_GUEST_NETPLAY_SEATS;   // a netplay room's guests: the mode's (guest_window_fill)
    bool             players = false;            // ...are one console's PLAYERS (ROLLBACK), not CONSOLES
    GuestWindowGuest guests[NET_MAX_PEERS];
    uint32_t         failures = 0;               // COULDN'T CONNECT
    GuestWindowAsk   asks[NET_ACCESS_MAX_ASKING];   // ASKING TO JOIN
    uint32_t         ask_count = 0;
    // JOIN A ROOM's LOCAL NETWORK (the app fills them: guest_window_fill).
    bool             lan = false;                // the list exists: NETPLAY is on, not in a browser
    bool             lan_scanning = false;       // its socket opened (else the network couldn't start)
    LanRoomRow       rooms[NET_ROOM_LIST_MAX];
    uint32_t         room_count = 0;
};

struct GuestWindowAction
{
    GuestWindowPress press = GuestWindowPress::none;
    bool     seats_changed = false;              // PLAYERS or SPECTATORS changed (a live link takes them at once)
    int32_t  players = 0;
    int32_t  spectators = 0;
    bool     mode_changed = false;               // MODE was picked (`mode`)
    GuestSessionMode mode = GuestSessionMode::stream;
    bool     copy_link = false;                  // the link field was clicked: it goes to the clipboard
    bool     share_link = false;                 // QUICK MENU's QR: Android's share sheet, else the clipboard
    bool     kick = false;                       // KICK on `kick_peer`, if it's still `kick_key`
    bool     ban = false;                        // BAN on `kick_peer`, if it's still `kick_key`
    uint32_t kick_peer = 0;
    uint8_t  kick_key[NET_KEY_SIZE] = {};
    bool     answer = false;                     // ACCEPT or REFUSE on `answer_peer`, if it's still `answer_key`
    bool     answer_accept = false;
    uint32_t answer_peer = NET_NO_PEER;
    uint8_t  answer_key[NET_KEY_SIZE] = {};
};

// Opens the window (the caller has filled the session's `title` and `frame`
// for the running game): on HOST THIS GAME while `game` runs, else on JOIN A ROOM.
void guest_window_open(GuestWindow* window, bool game);
// JOIN A ROOM's field gets `text` (PASTE), its spaces and line breaks around
// it dropped. Nothing changes when that leaves nothing (an empty clipboard).
void guest_window_set_join_link(GuestWindow* window, const char* text);

// Under the network lock (`access` nullptr: the network is off). `game`: a
// game runs, `network_enabled`: ENABLE NETWORKING is on (its setting or this
// run's switch), `internet`: the beacon is on. `input_net` / `input`: the
// router, for who plays where.
void guest_window_state(GuestWindowState* state, const NetAccess* access, const InputNet* input_net,
                        const InputSystem* input, bool game, bool network_enabled, uint16_t port, bool internet,
                        const Localization* strings);
// LOCAL NETWORK is on screen: the app scans the LAN while it is (`lan`: the list exists).
bool guest_window_shows_rooms(const GuestWindow* window, bool lan);
// LOCAL NETWORK's picked room among `state`'s rows, or nullptr.
const LanRoomRow* guest_window_picked_room(const GuestWindow* window, const GuestWindowState* state);
// Why CREATE LINK is greyed out, or nullptr when it isn't.
const char* guest_window_create_blocked(const GuestSession* session, const GuestWindowState* state);
void guest_window_draw(GuestWindow* window, const GuestSession* session, const GuestWindowState* state,
                       RetroUiFont* pixel_font, int32_t scale, GuestWindowAction* action);
// "PLAYERS 1 OF 2   SPECTATORS 0 OF 2", and FULL when nobody else fits.
void guest_window_count(const GuestWindowState* state, int32_t players, int32_t spectators, char* out, size_t out_size);
// The GUESTS part lists a netplay room's consoles (LINK) or players
// (ROLLBACK): the live link is one, or with none CREATE LINK opens one.
bool guest_window_shows_link(const GuestSession* session, const GuestWindowState* state);
// MODE shows (more than STREAM is offered, or a netplay room is live).
bool guest_window_shows_mode(const GuestSession* session, const GuestWindowState* state);
// MODE's list, for every place that draws it: the offered ones and the one
// it is now, in order. Returns how many of `modes` it filled.
constexpr uint32_t GUEST_WINDOW_MODES = 3;
uint32_t guest_window_modes(const GuestSession* session, const GuestWindowState* state, GuestSessionMode modes[GUEST_WINDOW_MODES]);
Str guest_window_mode_name(GuestSessionMode mode);
Str guest_window_mode_text(GuestSessionMode mode);   // what it does
Str guest_window_link_tip(const GuestSession* session);   // what to do with the live link
// The mode decides a netplay room's `room_seats` and `players` (guest_window_fill, once `offered` is set).
void guest_window_set_room(const GuestSession* session, GuestWindowState* state);
// MODE's value: the live link's, else the one CREATE LINK opens.
GuestSessionMode guest_window_mode(const GuestSession* session, const GuestWindowState* state);
// MODE's help: what the mode does, and with a link live that changing it makes a new one.
void guest_window_mode_help(const GuestSession* session, const GuestWindowState* state, char* out, size_t out_size);
// A netplay room: "GUESTS 1 OF 3", and FULL when every seat is taken.
void guest_window_link_count(const GuestWindowState* state, char* out, size_t out_size);
// A LINK room's guest: "CONSOLE 2 · PLAYING" (or PICKING A GAME); a ROLLBACK
// room's: "PLAYER 2 · PLAYING".
void guest_window_link_role(const GuestWindowState* state, const GuestWindowGuest* guest, char* out, size_t out_size);
// Under the network lock (`access` nullptr: the network is off): guests,
// role, KICK, ACCEPT / REFUSE, and the link copied when its field was clicked (the card says
// so from `now_ms`). Returns what app_ui.cpp does itself.
GuestWindowPress guest_window_apply(GuestSession* session, const GuestWindowAction* action, NetAccess* access,
                                    uint64_t now_ms);

// LINK COPIED TO THE CLIPBOARD, as a notification card for a few seconds
// after the copy (hud_view), like the other HUD widgets' cards.
void guest_window_add_hud(const GuestSession* session, const Localization* strings, HudStack* stack,
                          uint64_t now_ms);
// <NAME> WANTS TO JOIN / o [START] ACCEPT over the game (`in_game`), the bar
// the time its ask has left (`net_now`: net_seconds()); the oldest ask's.
void guest_window_add_ask_hud(const JoinAsks* asks, const Localization* strings, bool in_game, bool touch,
                              double net_now, HudStack* stack, uint64_t now_ms);

// Uploads a new preview. Call after app_shell_acquire, outside rendering
// (where QUICK MENU uploads its thumbnail).
void guest_window_upload(GuestWindow* window, AppShell* shell);
// Frees the preview's texture (waits for the GPU).
void guest_window_destroy(GuestWindow* window, AppShell* shell);

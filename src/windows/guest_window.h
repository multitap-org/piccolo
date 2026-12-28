#pragma once

// TOOLS > REMOTE PLAY (guest links, design-notes "Guest links", Andrés
// 2026-11-22; one layout since testing round 1, item 5): a link friends open
// in piccoletto to watch the game, and play when they have a seat and a port
// is free. No pairing, nothing saved. One width throughout:
//
//   +- REMOTE PLAY ------------------------------------------+
//   |  [ preview  ]  GAME                                       |
//   |  [   16:9   ]  TEENAGE MUTANT NINJA TURTLES IV            |
//   |  INVITE ------------------------------------------------- |
//   |  [QR     ]  [ COPY LINK                                 ] |
//   |  [       ]  [ REFRESH LINK                              ] |
//   |  [       ]  Send the link, or scan the QR with a phone.   |
//   |  GUESTS ------------------------------------------------- |
//   |  PLAYERS [- 2 +]                    SPECTATORS [- 2 +]    |
//   |  | IN NOW        PLAYERS 1 OF 2   SPECTATORS 0 OF 2     | |
//   |  | KITCHEN PC    PLAYER, PORT 2     ping  [KICK] [BAN]  | |
//   |  [ STOP REMOTE PLAY          ][ CLOSE                   ] |
//   +-----------------------------------------------------------+
//
// (Andrés, 2026-12-17: "la ventana es horrible pero funciona"; the mockup is
// docs/mockups/remote-play-desktop.) Before the link the QR's square says NO
// LINK YET and the first button is CREATE LINK. It makes the link and, once
// it's ready, copies it: the notification cards say LINK COPIED TO THE
// CLIPBOARD (guest_window_add_hud) when the copy worked (a browser refuses one
// that isn't right after a click). With no clipboard (KMSDRM, a console) COPY
// LINK is greyed out and the line says to scan the QR. The host is never
// counted as a guest.
//
// Closing the window keeps the link; STOP REMOTE PLAY, closing the game,
// loading another one, networking stopping, or quitting ends the session
// (guest_session.h: the link, its card, what each guest was told; the app
// decides when, app_guest.cpp). HARD RESET (the same game and core again)
// keeps it (Andrés, 2026-11-25).
//
// Split like every window: guest_window_state fills what the window shows
// from the NetAccess (no GUI), guest_window_draw draws it from the
// GuestSession (without writing it) and records what was pressed, and
// guest_window_apply stores the presses that are the session's (GUESTS, ROLE,
// KICK, the link copied) through guest_session_* under the network lock (no
// GUI). CREATE LINK, REFRESH LINK and STOP REMOTE PLAY need the frame and the
// card upload: apply hands them back to app_ui.cpp.
//
// MODE (EXPERIMENTAL FEATURES > NETPLAY, only while the running core gave
// netpacket; Andrés, 2026-12-28): STREAM or LINK, under the game, as in the
// mockup (docs/mockups/netplay, 1A). In LINK the GUESTS part lists the
// consoles instead of PLAYERS and SPECTATORS: CONSOLE 1 is THIS DEVICE, each
// seat's guest is the next console (or FREE), with KICK and BAN.
//
// The window keeps only what it shows: whether it is open, the preview and the
// link's QR.

#include <cstdint>
#include <string>
#include <vector>

#include "guest_session.h"
#include "hud_view.h"
#include "input_net.h"
#include "localization.h"
#include "video_texture.h"
#include "net_access.h"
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
    bool             link_offered = false;       // MODE shows: NETPLAY is on and the core gave netpacket
    GuestWindowGuest guests[NET_MAX_PEERS];
    uint32_t         failures = 0;               // COULDN'T CONNECT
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
};

// Opens the window (the caller has filled the session's `title` and `frame` for the running game).
void guest_window_open(GuestWindow* window);

// Under the network lock (`access` nullptr: the network is off). `game`: a
// game runs, `network_enabled`: ENABLE NETWORKING is on (its setting or this
// run's switch), `internet`: the beacon is on. `input_net` / `input`: the
// router, for who plays where.
void guest_window_state(GuestWindowState* state, const NetAccess* access, const InputNet* input_net,
                        const InputSystem* input, bool game, bool network_enabled, uint16_t port, bool internet,
                        const Localization* strings);
// Why CREATE LINK is greyed out, or nullptr when it isn't.
const char* guest_window_create_blocked(const GuestSession* session, const GuestWindowState* state);
void guest_window_draw(GuestWindow* window, const GuestSession* session, const GuestWindowState* state,
                       RetroUiFont* pixel_font, int32_t scale, GuestWindowAction* action);
// "PLAYERS 1 OF 2   SPECTATORS 0 OF 2", and FULL when nobody else fits.
void guest_window_count(const GuestWindowState* state, int32_t players, int32_t spectators, char* out, size_t out_size);
// The GUESTS part lists a LINK room's consoles: the live link is one, or
// with none LINK is the mode CREATE LINK opens.
bool guest_window_shows_link(const GuestSession* session, const GuestWindowState* state);
// Under the network lock (`access` nullptr: the network is off): guests,
// role, KICK, and the link copied when its field was clicked (the card says
// so from `now_ms`). Returns what app_ui.cpp does itself.
GuestWindowPress guest_window_apply(GuestSession* session, const GuestWindowAction* action, NetAccess* access,
                                    uint64_t now_ms);

// LINK COPIED TO THE CLIPBOARD, as a notification card for a few seconds
// after the copy (hud_view), like the other HUD widgets' cards.
void guest_window_add_hud(const GuestSession* session, const Localization* strings, HudStack* stack,
                          uint64_t now_ms);

// Uploads a new preview. Call after app_shell_acquire, outside rendering
// (where QUICK MENU uploads its thumbnail).
void guest_window_upload(GuestWindow* window, AppShell* shell);
// Frees the preview's texture (waits for the GPU).
void guest_window_destroy(GuestWindow* window, AppShell* shell);

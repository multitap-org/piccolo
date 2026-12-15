#pragma once

// TOOLS > REMOTE PLAY (guest links, design-notes "Guest links", Andrés
// 2026-11-22; one layout since testing round 1, item 5): a link friends open
// in piccoletto to watch the game, and play when they have a seat and a port
// is free. No pairing, nothing saved. One width throughout:
//
//   +- REMOTE PLAY ---------------------------------------------------+
//   |  GAME TEENAGE MUTANT NINJA TURTLES IV: TURTLES IN TIME (USA)     |
//   |       (REV 1)                                                     |
//   |  +---------+  LINK   [https://beacon.get-piccolo.app/j/k3x9][REFRESH LINK]
//   |  | preview |  GUESTS [- 2 +]          ROLE [SPECTATOR ][PLAYER      ]
//   |  +---------+                                                     |
//   |  | KITCHEN PC     PLAYER, PORT 2        ping  [KICK] [BAN] |      |
//   |  | PHONE          SPECTATOR             ping  [KICK] [BAN] |      |
//   |  [ STOP REMOTE PLAY              ][ CLOSE                   ]     |
//   +-----------------------------------------------------------------+
//
// The labels, the link field's right edge and SPECTATOR, and the link's
// button and PLAYER line up (one grid). Before the link the field says NO
// LINK YET, the button is CREATE LINK and STOP REMOTE PLAY is greyed out.
// CREATE LINK makes the link and, once it's ready, copies it: the
// notification cards say LINK COPIED TO THE CLIPBOARD (guest_window_add_hud)
// when the copy worked (a browser refuses one that isn't right after a
// click). Clicking the link field copies it too, with the same card.
// Hovering the link shows it whole, and says a click copies it. GUESTS counts guests only (seats: the
// host is never one of them).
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
// The window keeps only what it shows: whether it is open and the preview.

#include <cstdint>
#include <string>
#include <vector>

#include "guest_session.h"
#include "hud_view.h"
#include "input_net.h"
#include "localization.h"
#include "video_texture.h"
#include "net_access.h"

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
};

struct GuestWindowState
{
    const Localization* strings = nullptr;
    bool             network = false;            // the network runs (else: NETWORK IS OFF)
    bool             network_enabled = false;    // ENABLE NETWORKING (or its switch): else ENABLE NETWORK is offered
    char             listen_failed[128] = {};    // on but not running: LISTEN FAILED ON PORT n (guest_window_state)
    bool             game = false;               // a game runs (a link needs one)
    bool             internet = false;           // the beacon is on (a link needs it)
    GuestWindowGuest guests[NET_MAX_PEERS];
    uint32_t         failures = 0;               // COULDN'T CONNECT
};

struct GuestWindowAction
{
    GuestWindowPress press = GuestWindowPress::none;
    bool     seats_changed = false;              // GUESTS changed: `seats` is the session's now (a live link takes it)
    int32_t  seats = 0;
    bool     level_changed = false;              // ROLE changed: `level` is the session's now (a live link takes it)
    uint32_t level = 0;                          // NetGuestLevel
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
// Its rows inside another window (QUICK MENU's INVITE on the desktop), across
// the width left: LINK, GUESTS and ROLE, the guests, STOP REMOTE PLAY. No preview, no CLOSE.
void guest_window_draw_invite(const GuestSession* session, const GuestWindowState* state, GuestWindowAction* action);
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

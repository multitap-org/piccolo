#pragma once

// TOOLS > PAIR... (one window since testing round 1; pairing v3, Andrés
// 2026-11-25: docs/mockups/pairing-v3, design notes 11.9-11.14). The window's
// skeleton never changes: its width stays the same at every step; only the
// panel's contents and the buttons change.
//
//   +- PAIR -------------------------------------------------+
//   | [ PAIR A DEVICE           ][ GENERATE PAIRING CODE    ] |
//   | +----------------------------------------------------+ |
//   | | (the step: a panel of fixed height)                | |
//   | +----------------------------------------------------+ |
//   |   WAITING FOR ... (blinking, only while waiting)       |
//   | [ PAIR                    ][ CLOSE                    ] |
//   +--------------------------------------------------------+
//
// The steps of both modes, and the process behind them (who has the code, both
// directions, the time-outs), are described in pairing.h (the steps
// themselves are multitap-net's net_pair_flow.h).
//
// PAIR A DEVICE (this piccolo starts; FILE MANAGER's connection):
//   1  DISCOVER DEVICES: the devices on this network that offer something we
//      use (a kind chip each, or PAIRED: picked, PAIR is greyed; none: NO
//      LOCAL DEVICES FOUND), then ENTER A CODE (picking it goes to step 2 at
//      once); PAIR / CLOSE
//   2  TYPE THE CODE SHOWN ON <DEVICE> (the picked device pops its code up), or
//      TYPE THE CODE SHOWN ON THE OTHER DEVICE (ENTER A CODE: across the
//      internet, the other device's GENERATE PAIRING CODE); the boxes typed
//      into; PAIR / CANCEL. A wrong code: WRONG CODE, the device shows a new one.
//   3  PAIRED WITH <DEVICE>, PERMISSIONS GRANTED HERE (ticks), PERMISSIONS
//      GRANTED ON <DEVICE> (what it gave us; not for a piccoletto, which
//      grants nothing back); DONE sends the ticks.
//
// GENERATE PAIRING CODE (a device comes to this one; the NetAccess):
//   the code    our code in three boxes, PERMISSIONS (whoever types it gets
//               them, kept to what it uses), WAITING FOR THE OTHER DEVICE · 5 MIN;
//               CANCEL. It waits on this network and on the beacon. Run out:
//               PAIRING TIMED OUT, NEW CODE / CLOSE.
//   a request   a device on this network picked us in its PAIR A DEVICE: TYPE
//               THIS CODE ON <DEVICE> (kind and UNSIGNED BUILD chips), our code
//               for it, PERMISSIONS (what it uses; FILE TRANSFER and SETTINGS
//               off for an unsigned build), WAITING FOR <DEVICE>; CANCEL. It
//               opens the window on this mode by itself (in the game, a card
//               first: below), the game paused.
//   paired      PAIRED WITH <DEVICE>, PERMISSIONS GRANTED HERE, PERMISSIONS
//               GRANTED ON <DEVICE> (WAITING FOR <DEVICE> until it says; not
//               for a piccoletto, which grants nothing back); CLOSE.
//
// Ticking FILE TRANSFER or SETTINGS for an unsigned build asks first, in a red
// window (net_caps_ui.h). While a step of one mode is in progress the other
// mode is greyed out, so a half-done pairing isn't left behind by switching.
//
// A request while the player is in the game: no window and no pause, a
// notification card instead (pair_window_add_hud):
//
//   +--------------------------------+
//   | <NAME> WANTS TO PAIR           |
//   | o [START] ACCEPT               |
//   +--------------------------------+
//
// START held (as HOLD START TO REMAP's) opens the window on it, and the game
// pauses as before. With the menu or a window up (or no game) the window
// opens at once.
//
// A waiting step that gives up shows a PAIRING TIMED OUT card; PAIR A DEVICE
// refused says why (HOST REFUSED PAIRING REQUEST, IT ISN'T ONLINE...: the same
// words as FILE MANAGER), on a card and on the list until the next try; a
// pairing that fails with no reason PAIRING FAILED.
//
// The window and the pairing are two structs. PairWindow holds the window:
// whether it is open, its tab, the list pick, the code being typed, the red
// question, START held on the card. The Pairing (pairing.h) holds the process
// and needs no window: the network's events and the time-outs change it
// alone, and the window reads it. Split like every window:
// pair_window_update opens the window on what the Pairing says (a request, a
// pairing) and follows FILE MANAGER's connection through it (no GUI),
// pair_window_state fills what the window shows, pair_window_draw draws it
// from the Pairing without writing it and records what was pressed or ticked,
// and the two applies act on it (no GUI): PAIR A DEVICE on the connection,
// GENERATE PAIRING CODE on the NetAccess, both through the pairing_*
// functions.

#include <cstdint>
#include <string>

#include "input_hold.h"
#include "localization.h"
#include "net_access.h"
#include "net_caps_ui.h"
#include "net_service.h"
#include "net_share_link.h"
#include "pairing.h"

#include "retro_ui_font.h"

struct HudStack;

enum class PairMode : uint8_t
{
    device,   // PAIR A DEVICE
    code,     // GENERATE PAIRING CODE
};

struct PairWindow
{
    bool            open = false;
    bool            panel = false;         // QUICK MENU > REMOTE PLAY shows the process instead (never both)
    PairMode        mode = PairMode::device;
    bool            select_mode = false;   // the drawing switches the tabs to `mode` (a request came)
    bool            raise = false;         // a device asks: the app brings the window over every other one

    // PAIR A DEVICE (a device picked on the list is the Pairing's: by address).
    bool            enter_selected = false; // ENTER A CODE is the one picked
    char            typed[NET_PAIR_CODE_DIGITS + 1] = {};
    bool            focus = false;          // the code boxes take the keyboard next frame

    // The red question (FILE TRANSFER / SETTINGS for an unsigned build).
    NetCapsUnsignedAsk ask;
    uint32_t        ask_peer = 0;           // ask.target == request: the peer it was asked about (with ask.name)

    // A request shown as a card in the game: START held on it.
    InputHold       accept_hold;
};

struct PairWindowState
{
    const Localization*       strings = nullptr;
    const NetShareLinkStatus* link = nullptr;   // nullptr: FILE MANAGER's connection couldn't start
    bool                      network = false;  // the NetAccess runs (GENERATE PAIRING CODE works)
    bool                      network_enabled = false;   // ENABLE NETWORKING (or its switch): else ENABLE NETWORK is offered
    uint16_t                  port = 0;         // the port networking listens on, or tried (LISTEN FAILED says it)
    bool                      internet = false; // the beacon is on: our code waits there too (else ENABLE INTERNET DISCOVERY)
    bool                      devices_unreadable = false;   // the paired devices' file couldn't be read: pairings won't be saved
    NetCaps                   offers = NET_CAPS_ALL;   // what this piccolo offers
    NetCaps                   uses = NET_CAP_SHARE | NET_CAP_SETTINGS;   // ...and uses
};

enum class PairWindowPress
{
    none,
    pair,       // PAIR on the list: the device picked (connect, it pops its code up) or ENTER A CODE
    submit,     // PAIR (or Enter) with nine digits typed
    cancel,     // CANCEL: back to the list, or the code / request given up
    done,       // DONE: the ticks for the device just paired
    show,       // GENERATE PAIRING CODE wants a code (its mode is shown without one)
    new_code,   // NEW CODE: the last one went by itself (PAIRING TIMED OUT)
    enable_network,    // ENABLE NETWORK: networking on for this run (app_net.cpp)
    enable_internet,   // ENABLE INTERNET DISCOVERY: the beacon on for this run (app_net.cpp)
    close,      // closed (the title bar, CLOSE)
};

struct PairWindowAction
{
    PairWindowPress press = PairWindowPress::none;
    PairMode        mode = PairMode::device;   // the mode it was pressed in
    bool            pick = false;              // a device on the list was clicked: this one (pairing_pick)
    NetFoundDevice picked;
    bool            on_request = false;        // cancel / close on a request...
    uint32_t        request_peer = 0;          // ...drawn for this device
    // The ticks changed on this frame, with their new values (the drawing
    // never writes the Pairing: the applies store them).
    bool            ticks_changed = false;     // the last screen's ticks of PAIR A DEVICE (Pairing::ticks)
    NetCaps         ticks = 0;
    bool            request_grants = false;    // the request's ticks (offer.request_grants)
    NetCaps         request_grants_value = 0;
    bool            shown_grants = false;      // the shown code's ticks (offer.shown_grants)
    NetCaps         shown_grants_value = 0;
    // GRANT ANYWAY answered after the request's device already paired (it
    // typed the code while the red question was up): what it may use here
    // now, stored on its record (offer.done_key).
    bool            done_grants = false;
    NetCaps         done_grants_value = 0;
};

// Opens on PAIR A DEVICE; already open, it stays as it is. The Pairing
// starts clean too, but for the request and the notice.
void pair_window_open(PairWindow* window, Pairing* pairing);
// The QUICK MENU's panel shows the process, in `mode`. False: the window is open, it stays.
bool pair_window_open_panel(PairWindow* window, Pairing* pairing, PairMode mode);
// Before drawing, every frame, the window open or not: follows FILE
// TRANSFER's connection (`connection`'s events; `link`, its last status, nullptr
// when it doesn't run) through the Pairing, does what the network's events
// asked of the window (Pairing::news), and opens the window on a request,
// unless `in_game` (the player is in the game, no menu or window up: a card
// shows it instead).
void pair_window_update(PairWindow* window, Pairing* pairing, NetShareLink* connection,
                        const NetShareLinkStatus* link, bool in_game, uint64_t now_ms);
// `devices_unreadable`: the NetAccess's paired.readable is false (read under the
// network lock), or with networking off FILE MANAGER's connection's.
// `network_enabled`: ENABLE NETWORKING is on (its setting or this run's
// switch: when off, ENABLE NETWORK is offered); `internet`: the beacon is on.
void pair_window_state(PairWindowState* state, const Localization* strings, const NetShareLinkStatus* link,
                       bool network, bool network_enabled, uint16_t port, bool internet, bool devices_unreadable);

// A device found on this network is in PAIR A DEVICE's list (the window's
// and the quick menu's): it offers something we use, or uses something we
// offer (a piccoletto).
bool pair_window_lists(const PairWindowState* state, const NetFoundDevice* found);

// Draws from the Pairing without writing it: ticks changed in the window
// come back in `action`.
void pair_window_draw(PairWindow* window, const Pairing* pairing, const PairWindowState* state,
                      RetroUiFont* pixel_font, int32_t scale, PairWindowAction* action);
// PAIR A DEVICE's presses, on FILE MANAGER's connection (`link` not started:
// only the state changes). `status`: the connection's last status (the LAN
// list), `beacon`: BEACON SERVER, `share_open`: FILE MANAGER uses the
// connection (closing after pairing keeps it), `now_ms`: the press (PAIR's
// wait counts from it).
void pair_window_apply_device(PairWindow* window, Pairing* pairing, const PairWindowAction* action,
                              NetShareLink* link, const NetShareLinkStatus* status, const char* beacon,
                              bool share_open, uint64_t now_ms);
// GENERATE PAIRING CODE's presses and ticks, on the NetAccess (under the
// network lock; nullptr: networking is off, only the state changes). `now_ms`:
// when a code is shown.
void pair_window_apply_code(PairWindow* window, Pairing* pairing, const PairWindowAction* action, NetAccess* access,
                            uint64_t now_ms);

// Back (Escape, B, Android's back button) is CLOSE: the action the window's
// CLOSE would give now, for the applies (a request shown is refused, as CLOSE does).
void pair_window_back_action(const PairWindow* window, const Pairing* pairing, PairWindowAction* action);

// Every frame, after the presses: PAIR A DEVICE waiting past PAIRING_WAIT_MS
// goes back to its list (pairing_expire: the link closed), and the window
// follows: the list's picks go. (A request or a shown code that runs out is
// the NetAccess's event: a shown code's mode stays, saying PAIRING TIMED OUT
// with NEW CODE.)
void pair_window_expire(PairWindow* window, Pairing* pairing, NetShareLink* link, uint64_t now_ms);
// The request's card in the game (`in_game` as pair_window_update's): START
// (`held`, on any controller) held as long as HOLD START TO REMAP opens the
// window on the request. True when it did.
bool pair_window_hold_accept(PairWindow* window, Pairing* pairing, bool in_game, bool held, uint64_t now_ms);
// Its notification cards: the request in the game (`in_game`), and the
// notice (PAIRING TIMED OUT, a refusal, ...) for a few seconds.
void pair_window_add_hud(const PairWindow* window, const Pairing* pairing, const Localization* strings, bool in_game, bool touch,
                         HudStack* stack, uint64_t now_ms);

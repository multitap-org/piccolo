#pragma once

// JOIN: a netplay LINK room opened by its invite link (EXPERIMENTAL
// FEATURES > NETPLAY; Andrés, 2026-12-28; the mockup's 4A / 4B, kept to what
// this step has). Each device runs its own console with its own game and
// save, so the guest only picks its game:
//
//   +- JOIN ---------------------------------------------+
//   |  ROOM      MELONDS DS 1.4.0                         |
//   |  CORE --------------------------------------------- |
//   |  MELONDS DS IS INSTALLED.                           |
//   |  GAME --------------------------------------------- |
//   |  POKEMON DIAMOND.NDS                  [ PICK GAME ] |
//   |  [ JOIN                  ][ CANCEL                ] |
//   |  (the focused item's help, with keys or a gamepad)  |
//   +----------------------------------------------------+
//
// The room says only its core (name, version, build): the window shows that.
// Before the room comes it says CONNECTING TO THE ROOM. The core line is the
// check on this device (net/link_join.h): installed (the same build, or
// unverified with a warning), missing (TOOLS > CORE MANAGER installs it: the
// help says so), or another version or build. PICK GAME opens LOAD GAME with
// that core locked; JOIN starts the game with it. CANCEL or the X leaves the
// room. Help shows as each item's tooltip, which the help bar at the bottom
// shows for the focused item when keys or a gamepad drive the UI.
//
// Split like every window: the app fills JoinWindowState from its LinkJoin
// (app_join.cpp), join_window_draw draws it and records the presses.

#include <cstdint>

#include "link_join.h"
#include "localization.h"
#include "net_guest.h"
#include "retro_ui_font.h"

struct JoinWindow
{
    bool open = false;
};

struct JoinWindowState
{
    const Localization* strings = nullptr;
    LinkJoinStep step = LinkJoinStep::idle;
    char         core_name[NET_GUEST_MAX_CORE_NAME + 1] = {};   // the room's core
    char         core_version[NET_GUEST_MAX_CORE_VERSION + 1] = {};
    uint8_t      seat = 0;                                      // ours: our console is seat + 1
    bool         rollback = false;                              // a ROLLBACK room: we play the host's game, as player seat + 1
    char         host_game[NET_GUEST_MAX_TITLE + 1] = {};       // ...which is this one
    LinkJoinCore core = LinkJoinCore::unknown;
    char         game[256] = {};                                // the game picked, its file name ("" none)
    bool         may_pick = false;
    bool         may_join = false;
    bool         asking = false;                                // a LAN ask: waiting for the host's user
};

enum class JoinWindowPress
{
    none,
    pick_game,
    join,
    cancel,   // CANCEL, or the window's X
};

struct JoinWindowAction
{
    JoinWindowPress press = JoinWindowPress::none;
};

void join_window_draw(JoinWindow* window, const JoinWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                      JoinWindowAction* action);

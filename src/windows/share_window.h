#pragma once

// TOOLS > FILE TRANSFER: copies games, saves, states and
// screenshots between this piccolo and another one that granted us FILE TRANSFER
// (piccolo-share), in the retro style:
//
//   +- FILE TRANSFER ------------------------------------------------+
//   | THIS PICCOLO                        LIVING ROOM PC *            |
//   | [ roms                        v ]   [ ROMS                  v ] |
//   | roms/gba                            ROMS/gba                    |
//   | +- folders -------------------+     +- folders --------------+  |
//   | | ..                          |     | ..                     |  |
//   | +-----------------------------+ [>] +------------------------+  |
//   | +- files ---------------------+ [<] +- files ----------------+  |
//   | | Metroid Fusion.gba    8 MIB |     | Zero Mission.gba 8 MIB |  |
//   | +-----------------------------+     +------------------------+  |
//   | SENDING METROID FUSION.GBA [####    ] 3.1 / 8.0 MIB   [CANCEL] |
//   +-----------------------------------------------------------------+
//
// Each side: its shared folders in the combo (game folders, SAVES, STATES,
// SCREENSHOTS), where we are, folders on top and files below. The arrows in
// the middle (retro_ui_arrow_button) copy the selected file to the same path
// in the other side's shared folder of its kind (MIRROR FOLDER STRUCTURE, on
// by default: `mirror_folders`), or into the folder open on the other side
// (share_paths.h has the rule). MIRROR FOLDER STRUCTURE is a checkbox above
// the bottom line; it's a global setting (share_mirror_folders) that app_ui.cpp
// hands in and writes back (`mirror_folders_set`). "WITH ITS SAVE AND N
// STATES" (`with_companions`) is a checkbox under the side with the game
// selected. A file in grey is on the other side already; a copy that finds
// another file with its name asks before replacing it. The line at the bottom
// shows the copy running (ShareTransferLine) or what the last one said.
//
// The panes, the saves and states of a game, the grey marks and the queue of
// copies waiting for an answer are the ShareBrowser's (share_browser.h, no
// GUI): the window draws it without writing it, and its apply moves it.
//
// Split like every window: share_window_state fills what the window shows
// from the rest of the program, share_window_draw draws it from the
// ShareBrowser (`const`) and records what was pressed (CONNECT, PAIR,
// DISCONNECT, CANCEL, a folder opened or a file picked on a side, an arrow,
// the answer to REPLACE), and share_window_apply acts on it (no GUI): it
// moves the browser (share_browser_go_to, _select, _copies,
// _answer_conflict) and connects, copies or cancels on the FILE TRANSFER connection.
// PAIR is app_share.cpp's: it opens TOOLS > PAIR.
//
// The window keeps only what it shows: whether it is open, the pick in the
// list of piccolos to connect to (by address or key, device_pick.h), and the
// two checkboxes.

#include <cstdint>
#include <string>
#include <vector>

#include "localization.h"
#include "net_share.h"
#include "net_share_folders.h"
#include "net_share_link.h"
#include "device_pick.h"
#include "share_browser.h"

#include "retro_ui_font.h"

// What the bottom line shows (from the caller: the copy running).
struct ShareTransferLine
{
    bool        active = false;
    bool        sending = true;   // this piccolo sends (or receives)
    bool        paused = false;   // someone plays remotely: copies wait
    std::string name;
    uint64_t    done = 0;
    uint64_t    size = 0;
    uint32_t    rate_kbps = 0;
    uint32_t    queued = 0;       // copies after this one
};

struct ShareWindow
{
    bool      open = false;

    // Connecting (the other side, while no piccolo is connected with FILE
    // TRANSFER granted): a piccolo on this network, a paired one across the
    // internet (through the beacon), or ENTER A CODE (pair across the
    // internet: we type the code the other shows, GENERATE PAIRING CODE).
    // Held by address or key, not by row: the lists change while shown.
    DevicePick pick;

    bool      with_companions = true;      // WITH ITS SAVE AND N STATES
    bool      mirror_folders = true;       // MIRROR FOLDER STRUCTURE (the caller's, from the setting)
};

struct ShareWindowState
{
    const Localization*       strings = nullptr;
    const NetShareLinkStatus* link = nullptr;   // our connection to another piccolo (nullptr: none)
    const ShareTransferLine*  line = nullptr;
    bool                      connected = false;   // ready, FILE TRANSFER granted: the other side shows
};

enum class ShareWindowPress
{
    none,
    connect,         // CONNECT: to the picked piccolo (never one known not to give us FILE TRANSFER)
    pair,            // PAIR on a piccolo we aren't paired with: TOOLS > PAIR on it
    pair_internet,   // PAIR on "another network": TOOLS > PAIR across the internet
    disconnect,      // DISCONNECT
    cancel,          // CANCEL: stop the copy running
};

// Where a side's pane was asked to go.
enum class ShareWindowGo
{
    none,
    to,   // `path`: a folder opened, or a shared folder picked in the combo
    up,   // ".."
};

// What was pressed on one side's pane.
struct ShareWindowPaneAction
{
    ShareWindowGo go = ShareWindowGo::none;
    std::string   path;       // virtual, for `to`
    int32_t       picked = -1;   // a file selected: its index in the pane's `entries` (-1: none)
};

struct ShareWindowAction
{
    ShareWindowPress       press = ShareWindowPress::none;
    ShareWindowPaneAction  local;                   // this side's pane
    ShareWindowPaneAction  remote;                  // the other side's
    bool                   copy_to_remote = false;  // the arrow to the other side
    bool                   copy_to_local = false;   // the arrow to this side
    ShareAnswer            answer = ShareAnswer::none;   // REPLACE, SKIP... to the conflict in front
    bool                   mirror_folders_set = false;   // MIRROR FOLDER STRUCTURE clicked: the setting
    bool                   mirror_folders = true;        // becomes this (app_ui.cpp writes it, global)
};

// What app_ui.cpp does itself after share_window_apply.
enum class ShareWindowRequest
{
    none,
    pair,            // open TOOLS > PAIR on the picked piccolo (on the LAN)
    pair_internet,   // open TOOLS > PAIR across the internet
};

void share_window_state(ShareWindowState* state, const Localization* strings, const NetShareLinkStatus* link,
                        const ShareTransferLine* line);
void share_window_draw(ShareWindow* window, const ShareBrowser* browser, const ShareWindowState* state,
                       RetroUiFont* pixel_font, int32_t scale, ShareWindowAction* action);
// Opens the window; the browser starts over (share_browser_reset).
void share_window_open(ShareWindow* window, ShareBrowser* browser);
// `local_folders`: this piccolo's shared folders; `link` not started: the
// browser and the window change, nothing goes to the connection; `status`:
// the connection's last status (the found list); `beacon`: BEACON SERVER.
ShareWindowRequest share_window_apply(ShareWindow* window, ShareBrowser* browser, const ShareWindowAction* action,
                                      const NetShareFolders* local_folders, NetShareLink* link,
                                      const NetShareLinkStatus* status, const char* beacon);

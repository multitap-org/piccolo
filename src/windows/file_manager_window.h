#pragma once

// TOOLS > FILE MANAGER (Andrés, 2026-12-01; was FILE TRANSFER): a file
// manager for the folders chosen in SETTINGS (game folders, SAVES, STATES,
// SCREENSHOTS) that also copies to and from another piccolo that granted us
// FILE TRANSFER (piccolo-share), in the retro style:
//
//   +- FILE MANAGER --------------------------------------------------+
//   | THIS PICCOLO                     LIVING ROOM                     |
//   | [ ROMS                   v ]     [ LIVING ROOM v ][ ROMS      v ] |
//   | ROMS/gba                         ROMS/gba                         |
//   | +- folders -----------------+    +- folders -----------------+   |
//   | | ..                        |    | ..                        |   |
//   | +---------------------------+    +---------------------------+   |
//   | +- files -------------------+    +- files -------------------+   |
//   | | Metroid Fusion.gba  8 MIB |    | Zero Mission.gba    8 MIB |   |
//   | +---------------------------+    +---------------------------+   |
//   | [x] WITH ITS SAVE AND 2 STATES                                   |
//   | [COPY >] [MOVE >] [RENAME] [DELETE] [NEW FOLDER]    2 PICKED    |
//   | [x] MIRROR FOLDER STRUCTURE                        [DISCONNECT] |
//   | SENDING METROID FUSION.GBA [####    ] 3.1 / 8.0 MIB   [CANCEL]   |
//   +------------------------------------------------------------------+
//
// The left pane is always this piccolo. The right pane's device combo picks
// THIS PICCOLO (another folder here, nothing connected), a piccolo on this
// network, a paired one across the internet, or a piccolo on another network
// (ENTER A CODE, in TOOLS > PAIR). Picking a paired piccolo connects; one we
// aren't paired with opens TOOLS > PAIR; until it is connected the right pane
// shows what is happening instead of folders (CONNECT grey with CHECK AGAIN
// when its last word was no FILE TRANSFER).
//
// One pane has the focus (its name lit; a click in it, or ACCEPT on one of
// its entries): COPY and MOVE
// go from it to the other pane (their arrows point there), RENAME (F2),
// DELETE (Delete) and NEW FOLDER act in it. Ctrl + click adds a file to the
// pick, Shift + click picks a range; Ctrl + click on a folder picks it
// (RENAME, DELETE) instead of opening it. A button that can't act is grey.
//
// A phone, the X1 and small screens show one list at a time instead
// (file_manager_layout.h): a switch on top (THIS PICCOLO / the other side; L
// and R on a gamepad), the folders and files in one list of big rows, and
// under it COPY, MOVE and ACTIONS. A tap (or ACCEPT) on a file marks it or
// unmarks it; on a folder it opens it.
//
// The gamepad, in both layouts (Andrés, 2026-12-04; ui_mode.h): ACCEPT opens
// a folder or marks a file (the mouse's click still picks one alone);
// CANCEL, a tap, goes up a folder, held it closes; ALTERNATE opens ACTIONS,
// a menu with every action and the two checkboxes (with nothing marked, the
// entry with the focus is marked first); RESET unmarks this side, held both;
// L / R pick the side (one list). Escape and Android BACK close at once.
// DELETE asks first in its own window (every file that goes, on which
// device; NO is the default); RENAME and NEW FOLDER ask for the name in a
// window of their own, with what's wrong with it on a line under the field.
//
// MIRROR FOLDER STRUCTURE (a global setting, `mirror_folders`, written back
// through `mirror_folders_set`) and WITH ITS SAVE AND N STATES work as they
// did for FILE TRANSFER; a copy that finds another file with its name asks
// before replacing it. The line at the bottom shows the copy running
// (ShareTransferLine) or what the last change said.
//
// The panes, the picks, the saves and states of a game, the DELETE question
// and the MOVEs waiting are the ShareBrowser's (share_browser.h, no GUI): the
// window draws it without writing it, and its apply moves it and hands the
// changes to share_local_ops.h (this piccolo) or the connection (the other).
//
// Split like every window: file_manager_window_state fills what the window
// shows from the rest of the program, file_manager_window_draw draws it and
// records what was pressed, and file_manager_window_apply acts on it (no GUI).
// PAIR is app_share.cpp's: it opens TOOLS > PAIR. The DELETE and name windows
// have draw functions of their own, which MENU > DEBUG shows as previews.

#include <cstdint>
#include <string>
#include <vector>

#include "device_pick.h"
#include "localization.h"
#include "net_share.h"
#include "net_share_folders.h"
#include "net_share_link.h"
#include "share_browser.h"
#include "share_local_ops.h"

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
    bool        local_busy = false;   // changes on this piccolo still running (share_local_ops)
    bool        local = false;        // `active` is a copy between two folders here (no CANCEL)
};

// RENAME and NEW FOLDER's window.
enum class FileManagerNameMode
{
    none,
    rename,
    new_folder,
};

constexpr size_t FILE_MANAGER_NAME_SIZE = SHARE_NAME_MAX * 2;   // bytes typed (a name over 255 is refused, not cut)

// A pane's FILTER (Andrés, 2026-12-17: "agrega filter a las dos columnas del
// file manager"): the rows narrowed to the names with this text in them, any
// case (".." stays). Emptied when the pane goes to another folder. On the
// other piccolo it narrows the list that came (one listing has it all).
struct FileManagerFilter
{
    char        text[64] = {};
    std::string path;            // the folder it was typed in
    bool        focus = false;   // Ctrl+F: the cursor goes to it on the next draw
};

struct FileManagerWindow
{
    bool      open = false;
    FileManagerFilter filter_local;
    FileManagerFilter filter_remote;

    // The right pane's device when it isn't THIS PICCOLO (browser->right_here):
    // a piccolo on this network, a paired one across the internet, or ENTER A
    // CODE. Held by address or key, not by row: the lists change while shown.
    DevicePick pick;

    bool      with_companions = true;      // WITH ITS SAVE AND N STATES
    bool      mirror_folders = true;       // MIRROR FOLDER STRUCTURE (the caller's, from the setting)

    // RENAME / NEW FOLDER: the name typed, in the pane that had the focus.
    FileManagerNameMode name_mode = FileManagerNameMode::none;
    bool      name_remote = false;
    char      name[FILE_MANAGER_NAME_SIZE] = {};
    bool      name_focus = false;          // the cursor goes to the field on the next draw

    // CHECK AGAIN: connected to the picked piccolo only to read what it
    // gives us now; disconnected at once if it's still no FILE TRANSFER.
    bool      checking = false;
    // ACTIONS: the menu with every action (ALTERNATE, the ACTIONS button).
    bool      actions_open = false;
    // Drawn as one list last frame (file_manager_layout_for): the help says L / R then.
    bool      one_list = false;
};

struct FileManagerWindowState
{
    const Localization*       strings = nullptr;
    const char*               this_name = "";   // this device's DEVICE NAME (SETTINGS > NETWORK)
    const NetShareLinkStatus* link = nullptr;   // our connection to another piccolo (nullptr: none)
    const ShareTransferLine*  line = nullptr;
    bool                      connected = false;   // ready, FILE TRANSFER granted: the other piccolo can show
    bool                      alternate = false;   // ALTERNATE pressed: ACTIONS opens (marking the focus' entry first)
    bool                      by_keys = false;     // a gamepad or the keyboard drives: ACCEPT on a file marks it
};

enum class FileManagerWindowPress
{
    none,
    connect,         // CONNECT: to the picked piccolo (never one known not to give us FILE TRANSFER)
    check_again,     // CHECK AGAIN: connect, read its grants, stay only with FILE TRANSFER
    pair,            // PAIR on a piccolo we aren't paired with: TOOLS > PAIR on it
    pair_internet,   // PAIR on "another network": TOOLS > PAIR across the internet
    disconnect,      // DISCONNECT
    cancel,          // CANCEL: stop the copy running
};

// Where a side's pane was asked to go.
enum class FileManagerWindowGo
{
    none,
    to,   // `path`: a folder opened, or a shared folder picked in the combo
    up,   // ".."
};

// What was pressed on one side's pane.
struct FileManagerWindowPaneAction
{
    FileManagerWindowGo go = FileManagerWindowGo::none;
    std::string   path;            // virtual, for `to`
    int32_t       picked = -1;     // an entry clicked: its index in the pane's `entries` (-1: none)
    SharePickMode pick_mode = SharePickMode::only;
    bool          focus = false;   // clicked in it: it takes the focus
};

// The right pane's device combo.
enum class FileManagerDevice
{
    none,
    here,     // THIS PICCOLO
    found,    // `device_row` in the status' found list
    paired,   // `device_row` in the status' paired list
    code,     // a piccolo on another network (ENTER A CODE)
};

struct FileManagerWindowAction
{
    FileManagerWindowPress      press = FileManagerWindowPress::none;
    FileManagerWindowPaneAction local;                   // the left pane
    FileManagerWindowPaneAction remote;                  // the right pane
    FileManagerDevice           device = FileManagerDevice::none;
    int32_t                     device_row = -1;
    bool                        copy = false;            // COPY from the pane in focus
    bool                        move = false;            // MOVE from the pane in focus
    bool                        rename = false;          // RENAME (or F2): its window opens
    bool                        remove = false;          // DELETE (or Delete): its question opens
    bool                        new_folder = false;      // NEW FOLDER: its window opens
    bool                        switch_focus = false;    // the other side (the one list's switch, L/R)
    bool                        name_ok = false;         // the name window's OK (or Enter)
    bool                        name_cancel = false;     // ...CANCEL (or Escape)
    bool                        delete_yes = false;      // DELETE's YES
    bool                        delete_no = false;       // ...NO (or Escape)
    ShareAnswer                 answer = ShareAnswer::none;   // REPLACE, SKIP... to the conflict in front
    bool                        mirror_folders_set = false;   // MIRROR FOLDER STRUCTURE clicked: the setting
    bool                        mirror_folders = true;        // becomes this (app_ui.cpp writes it, global)
    bool                        actions_open = false;         // ACTIONS opens
    bool                        actions_close = false;        // ...closes (something in it was pressed, or Escape)
};

// What app_ui.cpp does itself after file_manager_window_apply.
enum class FileManagerWindowRequest
{
    none,
    pair,            // open TOOLS > PAIR on the picked piccolo (on the LAN)
    pair_internet,   // open TOOLS > PAIR across the internet
};

// `alternate`: ALTERNATE was pressed this frame (app_input.cpp); `by_keys`: a
// gamepad or the keyboard drives the menus (the button guide's driver).
void file_manager_window_state(FileManagerWindowState* state, const Localization* strings, const char* this_name,
                               const NetShareLinkStatus* link, const ShareTransferLine* line, bool alternate,
                               bool by_keys);
void file_manager_window_draw(FileManagerWindow* window, const ShareBrowser* browser,
                              const FileManagerWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                              FileManagerWindowAction* action);

// DELETE's question for `browser->delete_asked`, on `device` (THIS PICCOLO or
// the other one's name). Also drawn alone as a preview (MENU > DEBUG).
void file_manager_window_draw_delete(const ShareBrowser* browser, const char* device, const Localization* strings,
                                     FileManagerWindowAction* action);
// ACTIONS for `window->actions_open`: COPY TO and MOVE TO the other side
// (`other`: its name), RENAME, DELETE, NEW FOLDER, WITH ITS SAVE AND N
// STATES, MIRROR FOLDER STRUCTURE, DISCONNECT (`connected`). Also drawn alone
// as a preview (MENU > DEBUG).
void file_manager_window_draw_actions(FileManagerWindow* window, const ShareBrowser* browser, const char* other,
                                      bool right_shown, bool connected, const Localization* strings,
                                      FileManagerWindowAction* action);
// RENAME / NEW FOLDER's window for `window->name_mode`, in `window->name`.
// Also drawn alone as a preview.
void file_manager_window_draw_name(FileManagerWindow* window, const ShareBrowser* browser,
                                   const Localization* strings, FileManagerWindowAction* action);

// Opens the window; the browser starts over (share_browser_reset), the right
// pane on THIS PICCOLO unless a piccolo is connected with FILE TRANSFER.
void file_manager_window_open(FileManagerWindow* window, ShareBrowser* browser, bool connected);
// `local_folders`: this piccolo's shared folders; `local_ops`: where changes
// on this piccolo go; `link` not started: nothing goes to the connection;
// `status`: the connection's last status; `beacon`: BEACON SERVER.
FileManagerWindowRequest file_manager_window_apply(FileManagerWindow* window, ShareBrowser* browser,
                                                   const FileManagerWindowAction* action,
                                                   const NetShareFolders* local_folders, ShareLocalOps* local_ops,
                                                   NetShareLink* link, const NetShareLinkStatus* status,
                                                   const char* beacon);

// Changes and copies the browser built, handed out: on this piccolo to
// `local_ops`, on the other one to `link` (MOVEs are kept in the browser
// until their copy ends). app_share.cpp uses it for what a copy's end brings
// (a MOVE's delete).
void file_manager_window_dispatch(ShareBrowser* browser, const std::vector<ShareOp>* ops,
                                  const std::vector<ShareCopy>* copies, ShareLocalOps* local_ops, NetShareLink* link);

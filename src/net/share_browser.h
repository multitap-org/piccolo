#pragma once

// The file browser of FILE TRANSFER (share_window.h), with no GUI: two panes
// of listings inside the shared folders, a game's saves and states looked up
// on its side, the marks for files that are on both sides, the copies that
// found another file with their name, and the copies the arrows ask for.
//
// A pane is one side's listing: `local` is this device's, read directly from
// its NetShareFolders (net_share_folders.h); `remote` is the other device's,
// asked for one listing at a time over the connection (net_share_link.h): the
// caller sends a list_request for the folder share_browser_remote_wants_list
// names and hands the answer to share_browser_set_remote_list. Paths are
// virtual (net_share.h, share_paths.h): "" is the shared folders themselves,
// "ROMS/gba" is inside one. Each side's root listing (`local_roots`,
// `remote_roots`) says what its shared folders are and their kinds. A pane
// listed again when `stale`; a listing never has UNDO SAVE STATE's files
// (state_undo.h), which belong to the machine that made them.
//
// A game selected in a game folder is looked up in that side's SAVES and
// STATES (<core>/<game stem>.*: what the core writes), in `companions`: this
// side at once, the other one a listing at a time (SAVES, then each core
// folder). Its saves are the files of the game's name with one more
// extension, its states the .stateN ones; the .png pictures of the states go
// along and aren't counted.
//
// A file is "the same" (`same`, and `any_same` when some is) when the other
// side has a file with its name, size and date (copies keep the date); the
// marks are worked out once per listing, in share_browser_update, and only
// while the other side is connected and not being listed.
//
// A copy is a ShareCopy: a file's virtual path on one side to its path on
// the other. share_browser_copies builds the ones for "copy the selected file
// to the other side" (with its saves and states, if asked): where each lands
// is share_paths.h's rule. A copy that finds another file with its name
// there comes back to share_browser_add_conflict; the conflicts wait in a
// queue, and share_browser_answer_conflict answers the one in front (or all
// of them) with the copies that replace.
//
// Everything here changes the browser only through these functions, so a
// caller (the window) draws it `const` and says what it asked for.

#include <cstdint>
#include <string>
#include <vector>

#include "net_share.h"
#include "net_share_folders.h"
#include "net_share_link.h"

struct SharePane
{
    std::string                path;   // virtual: "" = the shared folders, "ROMS/gba" = inside one
    std::vector<NetShareEntry> entries;
    NetShareStatus             status = NetShareStatus::ok;
    bool                       stale = true;     // list again
    bool                       waiting = false;  // the other side: asked, no answer yet
    int32_t                    selected = -1;    // a file in `entries`
    std::vector<uint8_t>       same;             // per entry: 1 = on the other side too (grey)
};

// A save or state that goes with a game (virtual path on its side).
struct ShareCompanion
{
    std::string path;    // "SAVES/mGBA/Metroid Fusion.srm"
    uint64_t    size = 0;
    uint64_t    mtime = 0;
};

// The selected game's saves and states, looked up on its side: this side
// at once, the other one a listing at a time (SAVES, then each core folder).
struct ShareCompanions
{
    bool        remote = false;          // whose game
    std::string game;                    // its virtual path ("" = no game selected)
    std::string stem;                    // its name without the extension
    std::vector<std::string> folders;    // still to list
    bool        waiting = false;         // the other side: folders[0] asked
    std::vector<ShareCompanion> files;
    uint32_t    saves = 0;
    uint32_t    states = 0;              // .stateN files (their .png pictures go along, not counted)
};

// One copy asked for, in the browser's words: from a virtual path on one
// side into a folder on the other.
struct ShareCopy
{
    bool        to_remote = true;   // this piccolo -> the other one
    std::string from;               // "roms/gba/Metroid Fusion.gba"
    std::string to;                 // "ROMS/gba/Metroid Fusion.gba"
    uint64_t    size = 0;
    uint64_t    mtime = 0;
    bool        replace = false;    // another file there may be replaced (asked first)
};

// How the conflict in front of the queue is answered.
enum class ShareAnswer
{
    none,
    replace,       // this one is copied again, replacing the file there
    skip,          // this one is left
    replace_all,   // every conflict in the queue is copied again, replacing
    skip_all,      // every conflict in the queue is left
};

struct ShareBrowser
{
    SharePane local;
    SharePane remote;
    std::vector<NetShareEntry> remote_roots;   // the other side's shared folders (its root listing)
    std::vector<NetShareEntry> local_roots;    // ours, read with this side's listing
    std::string message;             // what the last copy said, when it didn't go well

    ShareCompanions companions;
    std::vector<ShareCopy> conflicts;      // found another file there: replace? (from the caller)
    bool      remote_asked = false;        // a listing of the other side is on its way
    bool      same_stale = true;           // the grey marks need working out again
    bool      any_same = false;            // some file is grey (the legend shows)
};

// --- Paths in the shared folders --------------------------------------------

// `name` inside the folder `path` ("" = the shared folders).
std::string share_browser_child(const std::string* path, const std::string* name);

// The kind of the shared folder `path` is in (games, saves, states), from
// the root listing; games when it isn't known.
NetShareKind share_browser_root_kind(const std::vector<NetShareEntry>* roots, const std::string* path);

// An entry that opens (anything but a file).
bool share_browser_is_folder(NetShareKind kind);

// --- State: the listings ----------------------------------------------------

// A browser that starts over: both sides listed again, nothing asked.
// (A listing asked before may never be handed in: it's asked again, and a
// late answer for another folder is ignored.)
void share_browser_reset(ShareBrowser* browser);

// The other piccolo left (or a new one came): its side starts over.
void share_browser_reset_remote(ShareBrowser* browser);

// Every frame it is shown: this side listed again when it's stale, and the
// grey marks worked out (`link` nullptr: none; `local_folders` nullptr: this
// side isn't listed).
void share_browser_update(ShareBrowser* browser, const NetShareFolders* local_folders, const NetShareLinkStatus* link);

// The other side's folder to list, one at a time: the folder open there, or
// one where the selected game's saves and states may be. `shown` false:
// nobody looks, nothing is asked. True: the caller sends a list_request for
// `path` and hands the answer to share_browser_set_remote_list.
bool share_browser_remote_wants_list(ShareBrowser* browser, bool shown, std::string* path);
void share_browser_set_remote_list(ShareBrowser* browser, const char* path, NetShareStatus status,
                                   const std::vector<NetShareEntry>* entries);

// --- Moving and selecting ---------------------------------------------------

// `remote`: the other side's pane (else this side's). A pane listed again.
void share_browser_go_to(ShareBrowser* browser, bool remote, const std::string* path);
void share_browser_go_up(ShareBrowser* browser, bool remote);

// A file of the pane selected (an index in its `entries`). When it's a game
// the saves and states are looked up: on this side at once (in
// `local_folders`), on the other one by share_browser_remote_wants_list.
void share_browser_select(ShareBrowser* browser, bool remote, int32_t index, const NetShareFolders* local_folders);

// --- A game's saves and states ----------------------------------------------

// The selected file of the pane is the game the companions were looked up for.
bool share_browser_companions_for(const ShareBrowser* browser, bool remote);

// Folders of the other side are still to be listed.
bool share_browser_companions_looking(const ShareCompanions* companions);

// --- Copies -----------------------------------------------------------------

// The arrow copying the selected file of one side to the other can be used:
// there's a file, somewhere to put it (`mirror_folders`: share_paths.h), the
// other side isn't being listed and, with `with_companions`, its saves and
// states have all been found.
bool share_browser_can_copy(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders);

// Adds to `copies` the selected file to the other side, and its saves and
// states when `with_companions` and they were looked up for it (into the
// other side's SAVES and STATES under the same core folder, whatever
// `mirror_folders` says). False (nothing added) when share_browser_can_copy
// isn't true.
bool share_browser_copies(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders,
                          std::vector<ShareCopy>* copies);

// --- What the connection says -----------------------------------------------

// A copy ended well: a new file on one side, both are listed again.
void share_browser_copy_done(ShareBrowser* browser);

// A copy ended with `exists`: asks whether to replace it.
void share_browser_add_conflict(ShareBrowser* browser, const ShareCopy* copy);

// What the last copy said when it didn't go well ("" clears it).
void share_browser_set_message(ShareBrowser* browser, const std::string* message);

// Answers the conflict in front of the queue (or all of them). The copies
// that replace are added to `copies`.
void share_browser_answer_conflict(ShareBrowser* browser, ShareAnswer answer, std::vector<ShareCopy>* copies);

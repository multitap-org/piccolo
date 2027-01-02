#pragma once

// The file browser of FILE MANAGER (file_manager_window.h), with no GUI: two panes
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
// FILE MANAGER (Andrés, 2026-12-01; docs/file-manager.md in piccolo-agents):
// the left pane is always this piccolo; the right one is another piccolo
// over the connection, or THIS PICCOLO again (`right_here`: another folder
// here, listed like the left one, nothing asked over the network). One pane
// has the focus: COPY and MOVE go from it to the other, RENAME, DELETE and
// NEW FOLDER act in it. Several entries of a pane can be picked (`picked`;
// `selected` is the last one clicked, where a range starts). The changes
// come out as ShareOps (rename, delete, new folder; on this piccolo or the
// other one) for the caller to hand to share_local_ops.h or the connection;
// a game renamed takes its saves and states with it, and DELETE waits in
// `delete_asked` for YES or NO. MOVE is a copy with `move` set: once it is
// confirmed, the original goes (share_browser_move_source).
//
// Everything here changes the browser only through these functions, so a
// caller (the window) draws it `const` and says what it asked for.

#include <cstdint>
#include <string>
#include <vector>

#include "net_share.h"
#include "net_share_folders.h"
#include "net_share_link.h"
#include "share_local_ops.h"

struct SharePane
{
    std::string                path;   // virtual: "" = the shared folders, "ROMS/gba" = inside one
    std::vector<NetShareEntry> entries;
    NetShareStatus             status = NetShareStatus::ok;
    bool                       stale = true;     // list again
    bool                       waiting = false;  // the other side: asked, no answer yet
    int32_t                    selected = -1;    // the entry clicked last (where a Shift range starts)
    std::vector<uint8_t>       picked;           // per entry: 1 = picked (Ctrl / Shift click, a pad's mark)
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
    bool        here = false;       // both ends on this piccolo (THIS PICCOLO on the right)
    bool        move = false;       // MOVE: the original goes once this copy is confirmed
};

// A change in one pane's folders (FILE MANAGER), for share_local_ops.h when
// it is on this piccolo, for the connection (net_share_link_op) when not.
struct ShareOp
{
    bool        here = true;   // on this piccolo (else the other one)
    LocalOpKind kind = LocalOpKind::rename;   // rename, remove or make_folder
    std::string path;          // virtual
    std::string to;            // rename: the new path, whole
};

// How a click picks in a pane.
enum class SharePickMode
{
    only,     // this one alone (a plain click)
    toggle,   // this one in or out, the others kept (Ctrl; a pad's mark button)
    range,    // from the last one clicked to this one (Shift)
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

    bool      right_here = false;          // the right pane is THIS PICCOLO too (no connection needed)
    bool      focus_remote = false;        // the right pane has the focus (else the left one)
    std::vector<ShareOp> delete_asked;     // DELETE's window: what goes, waiting for YES / NO
    std::vector<ShareCopy> moves;          // MOVEs handed out whose copy hasn't ended yet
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
// Someone else used the connection (LOAD GAME): a listing that was on its way
// may have been taken, so it is asked again.
void share_browser_ask_again(ShareBrowser* browser);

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

// A file of the pane selected (an index in its `entries`), picked alone. When
// it's a game the saves and states are looked up: on this side at once (in
// `local_folders`), on the other one by share_browser_remote_wants_list.
void share_browser_select(ShareBrowser* browser, bool remote, int32_t index, const NetShareFolders* local_folders);

// A click on an entry, picking as `mode` says; the pane takes the focus. The
// saves and states are looked up for the entry clicked (as select).
void share_browser_pick(ShareBrowser* browser, bool remote, int32_t index, SharePickMode mode,
                        const NetShareFolders* local_folders);
// How many entries of the pane are picked.
uint32_t share_browser_picked_count(const ShareBrowser* browser, bool remote);
// The virtual paths of the pane's picked entries, in listing order.
void share_browser_picked_paths(const ShareBrowser* browser, bool remote, std::vector<std::string>* paths);

// --- FILE MANAGER: the panes ------------------------------------------------

// The pane in focus: COPY / MOVE go from it, RENAME / DELETE / NEW FOLDER act in it.
void share_browser_set_focus(ShareBrowser* browser, bool remote);
// The right pane's device: THIS PICCOLO (`here`) or the connection's. It
// starts over at the shared folders either way.
void share_browser_set_right_here(ShareBrowser* browser, bool here);
// Is the pane's device this piccolo? (The left one always is.)
bool share_browser_pane_here(const ShareBrowser* browser, bool remote);
// SETTINGS changed the shared folders: the panes on this piccolo go back to them.
void share_browser_folders_changed(ShareBrowser* browser);

// --- FILE MANAGER: rename, delete, new folder --------------------------------

// What's wrong with `name` in the pane's folder (share_name_problem):
// `renaming` the one picked entry (its own name isn't taken) or a new folder.
ShareNameProblem share_browser_name_problem(const ShareBrowser* browser, bool remote, const std::string* name,
                                            bool renaming);

// RENAME can act: one entry picked, inside a shared folder (not one).
bool share_browser_can_rename(const ShareBrowser* browser, bool remote);
// The picked entry to `name` (false, nothing added, while share_browser_can_rename
// isn't true or the name has a problem). A game whose saves and states were
// all found takes them along: "Fusion.srm" becomes "<new stem>.srm".
bool share_browser_rename(const ShareBrowser* browser, bool remote, const std::string* name,
                          std::vector<ShareOp>* ops);

// NEW FOLDER can act: the pane is inside a shared folder.
bool share_browser_can_make_folder(const ShareBrowser* browser, bool remote);
bool share_browser_make_folder(const ShareBrowser* browser, bool remote, const std::string* name,
                               std::vector<ShareOp>* ops);

// DELETE can act: something picked, inside a shared folder.
bool share_browser_can_delete(const ShareBrowser* browser, bool remote);
// DELETE pressed: what would go waits in `delete_asked` (the picked entries,
// and a lone game's saves and states when `with_companions` and all found).
void share_browser_ask_delete(ShareBrowser* browser, bool remote, bool with_companions);
// YES (`yes`: the deletes are added to `ops`) or NO: the window closes.
void share_browser_answer_delete(ShareBrowser* browser, bool yes, std::vector<ShareOp>* ops);

// A MOVE's copy was confirmed: the delete of its original.
ShareOp share_browser_move_source(const ShareBrowser* browser, const ShareCopy* copy);

// A MOVE handed to the connection or share_local_ops: kept until its copy ends.
void share_browser_move_started(ShareBrowser* browser, const ShareCopy* copy);
// Was the copy from `from` to `to` (in that direction) a MOVE still waiting?
bool share_browser_is_move(const ShareBrowser* browser, bool to_remote, const std::string* from, const std::string* to);
// That copy ended with `status`: no longer waiting; when it was a MOVE and
// went well, the delete of its original is added to `ops` (only then: a
// copy that failed keeps the original). True if it was a MOVE.
bool share_browser_move_ended(ShareBrowser* browser, bool to_remote, const std::string* from, const std::string* to,
                              NetShareStatus status, std::vector<ShareOp>* ops);

// A change ended: well, the panes are listed again; not, what it said is the
// message (the caller's words for `status`).
void share_browser_op_done(ShareBrowser* browser, NetShareStatus status, const std::string* message);

// --- A game's saves and states ----------------------------------------------

// The selected file of the pane is the game the companions were looked up for.
bool share_browser_companions_for(const ShareBrowser* browser, bool remote);

// Folders of the other side are still to be listed.
bool share_browser_companions_looking(const ShareCompanions* companions);

// --- Copies -----------------------------------------------------------------

// COPY / MOVE from one side to the other can be used: files picked (folders
// aren't copied), somewhere to put each (`mirror_folders`: share_paths.h),
// the other side isn't being listed and, with `with_companions` and one game
// picked, its saves and states have all been found.
bool share_browser_can_copy(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders);

// Adds to `copies` the picked files to the other side, and a lone game's
// saves and states when `with_companions` and they were looked up for it
// (into the other side's SAVES and STATES under the same core folder,
// whatever `mirror_folders` says); `move` marks them MOVE. False (nothing
// added) when share_browser_can_copy isn't true.
bool share_browser_copies(const ShareBrowser* browser, bool to_remote, bool with_companions, bool mirror_folders,
                          bool move, std::vector<ShareCopy>* copies);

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

#pragma once

// TOOLS > FILE MANAGER's changes on this piccolo's own folders (Andrés,
// 2026-12-01: docs/file-manager.md in piccolo-agents), with no GUI: copy,
// rename (MOVE is a rename to another folder), delete and new folder, inside
// the shared folders only (the ones chosen in SETTINGS: net_share_folders.h).
// They run on a thread of their own, one at a time in the order asked, so a
// big game copied from one folder to another never holds a frame; the window
// asks, then takes what ended.
//
// The rules are the other device's (net_share_rename / _delete /
// _make_folder, net_share_resolve_get / net_share_begin_put): nothing outside
// the shared folders, no hidden or reserved name, never over a name that
// exists unless a copy says REPLACE, a folder deleted only when empty, a file
// the connection is copying now is `busy`.
//
// Part files (review share A9, as multitap-net's host does for a device's
// puts): the hidden part files in our shared folders, a copy's here or a
// get from another piccolo that stopped (kept there to resume), are swept by
// this thread when 30 days old (NetPartSweeper: when the folders are
// set, then once a day), and a copy here begins only while they all stay
// under the cap (net_share_check_parts: NOT ENOUGH SPACE otherwise).

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "net_share.h"
#include "net_share_folders.h"

enum class LocalOpKind : uint8_t
{
    copy,          // `path` to `to` (a file; `replace`: over a file there)
    rename,        // `path` to `to` (a file or folder, any shared folder on the same disk)
    remove,        // `path`: a file or an empty folder
    make_folder,   // `path`
};

struct LocalOp
{
    uint32_t    id = 0;
    LocalOpKind kind = LocalOpKind::copy;
    std::string path;   // virtual (net_share.h)
    std::string to;     // copy, rename: the new path, whole
    bool        replace = false;
};

struct LocalOpDone
{
    LocalOp        op;
    NetShareStatus status = NetShareStatus::ok;
};

struct ShareLocalOps
{
    // The thread's; the rest is under `lock`.
    std::thread             worker;
    std::mutex              lock;
    std::condition_variable wake;
    bool                    started = false;
    bool                    quit = false;

    NetShareFolders          folders;   // a copy of ours (share_local_ops_set_folders)
    std::vector<std::string> busy;      // host paths the connection's copy uses now
    std::vector<LocalOp>     queue;     // the front one runs while `working`
    bool                     working = false;
    std::vector<LocalOpDone> done;
    uint32_t                 next_id = 1;

    // The copy running, for the bottom line's bar (written by the thread).
    std::atomic<uint64_t>    copy_done{0};
    std::atomic<uint64_t>    copy_size{0};

    // Old part files: swept when the folders are set, then once a day, as
    // multitap-net's host does (NetPartSweeper). Its roots and `wanted` are
    // under `lock`; the rest is the thread's alone (no lock), `parts` being
    // the part files known for the cap (the sweep's, then each copy's).
    NetPartSweeper           sweeper;
    uint32_t                 sweeps = 0;   // sweeps done, counted under `lock` (tests)
};

// How far a copy has got: the thread adds what it wrote (`done`) and the
// size once known; nullptr: nobody looks.
struct LocalCopyProgress
{
    std::atomic<uint64_t>* done = nullptr;
    std::atomic<uint64_t>* size = nullptr;
};

void share_local_ops_start(ShareLocalOps* ops);
// Waits for the change running (a copy is finished, not cut); the rest are dropped.
void share_local_ops_stop(ShareLocalOps* ops);

// Our shared folders as SETTINGS has them now (changes queued later use
// them); the thread sweeps their old part files next.
void share_local_ops_set_folders(ShareLocalOps* ops, const NetShareFolders* folders);
// The host paths the connection's copy is reading or writing now.
void share_local_ops_set_busy(ShareLocalOps* ops, const std::vector<std::string>* busy);

// Queues a change; its id. `to`: copy and rename only (null otherwise).
uint32_t share_local_ops_queue(ShareLocalOps* ops, LocalOpKind kind, const char* path, const char* to, bool replace);
// The changes that ended since the last call (moved into `done`).
void share_local_ops_take_done(ShareLocalOps* ops, std::vector<LocalOpDone>* done);
// Nothing queued or running.
bool share_local_ops_idle(ShareLocalOps* ops);
// The change running, when it is a copy: what it is and how far it got.
bool share_local_ops_copying(ShareLocalOps* ops, LocalOp* op, uint64_t* done, uint64_t* size);

// One change, now, on the caller's thread (tests). `progress` (may be null)
// follows a copy. No cap on part files.
NetShareStatus share_local_ops_run(const NetShareFolders* folders, const LocalOp* op,
                                   const std::vector<std::string>* busy, const LocalCopyProgress* progress);
// The same with the part files' cap (the worker's call): a copy begins only
// if `parts` (the part files known, net_share_check_parts) plus its size stay
// under net_share_parts_cap of the folder it goes to; `parts` null: no cap.
NetShareStatus share_local_ops_run_capped(const NetShareFolders* folders, const LocalOp* op,
                                          const std::vector<std::string>* busy, std::vector<std::string>* parts,
                                          const LocalCopyProgress* progress);

// --- Names typed by the user (RENAME, NEW FOLDER) ----------------------------

enum class ShareNameProblem : uint8_t
{
    none,
    empty,
    slash,      // '/' or '\'
    hidden,     // starts with '.'
    reserved,   // ".", "..", a device name (CON, NUL...), a trailing '.' or ' ', ':' or a control character
    too_long,   // over SHARE_NAME_MAX bytes
    exists,     // something in that folder has it
};

constexpr size_t SHARE_NAME_MAX = 255;   // bytes: what every file system here takes

// What's wrong with `name` as a new name in a folder listing `entries` (the
// line under the text field). `keep`: the entry being renamed (its own name
// isn't taken); -1 for a new folder.
ShareNameProblem share_name_problem(const std::string* name, const std::vector<NetShareEntry>* entries, int32_t keep);

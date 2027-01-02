#pragma once

// Gets a game that lives on another device ready to start here, without
// copying it into this device's library (Andrés, 2027-01-01): its files go to
// the content cache (content_cache_source.h) and its save, when there is none
// here yet, to this device's SAVES. No GUI, and nothing of it on the main
// thread: a worker does the steps below one after the other.
//
//   1. CONNECT, and list the game's folder there. With the device away (or the
//      game gone from it) a copy that is whole in the cache starts anyway.
//   2. The same file as in the cache (size and date)? Then nothing is copied.
//   3. The files it needs (game_file_list.h): every one is looked for before
//      the first big one is copied, so what's missing is said at once.
//   4. Room in the cache, and the copies. CANCEL or a lost connection leaves
//      the part files: the next try goes on from there.
//   5. The save (device_saves.h). If there is one and it can't be copied the
//      game doesn't start by itself: the core would write a new one at once
//      and the real one would never be copied. `without_save` is the player's
//      answer to that. The same with the device away, when this core's save
//      of this game was never looked for there.
//
// The other device is reached through a DeviceGameSource: the app's is
// device_game_link.h, the tests' is made up.
//
// Main thread only, but for its worker.

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "net_share.h"   // NetShareEntry

// How a call to the other device ended.
enum class DeviceGameAnswer
{
    ok,
    not_found,     // no such folder or file there
    no_space,      // this device's disk is full
    failed,        // read or written wrong, on either side
    away,          // not connected, or not any more
    not_allowed,   // it doesn't let this device use FILE TRANSFER
    cancelled,
};

// The other device. Each call waits for its end, on the worker's thread, and
// gives up soon after `cancel` is set.
struct DeviceGameSource
{
    void* user = nullptr;
    DeviceGameAnswer (*connect)(void* user, double seconds, const std::atomic<bool>* cancel) = nullptr;
    // A shared folder's files ("" = the shared folders themselves).
    DeviceGameAnswer (*list)(void* user, const char* path, std::vector<NetShareEntry>* entries,
                             const std::atomic<bool>* cancel) = nullptr;
    // The file at `remote` (`file`: as it was listed) to `local` inside the
    // folder `into`, replacing one there. `copied` follows it; `hash` is the
    // file's, hex ("" = not told).
    DeviceGameAnswer (*get)(void* user, const char* into, const char* local, const char* remote,
                            const NetShareEntry* file, std::atomic<uint64_t>* copied, std::string* hash,
                            const std::atomic<bool>* cancel) = nullptr;
};

struct DeviceGameRequest
{
    std::string              address;       // device_address.h
    std::string              device_name;
    std::string              core;          // its short name
    std::string              cache;         // the content cache's folder
    uint64_t                 cache_max = 0;
    std::vector<std::string> keep;          // paths of the games open now: never thrown out of the cache
    std::string              saves;         // SAVES ("" = saves aren't kept, none is copied)
    std::string              saves_folder;  // SCOPED SAVES' folder inside it
    std::string              saves_record;  // device_saves.cfg
    bool                     without_save = false;   // start even if its save can't be copied
    // Only the file itself, to look inside it (an archive, before its game is
    // picked): no save, and `content_path` is its path here.
    bool                     file_only = false;
};

enum class DeviceGameStep
{
    idle,
    connecting,
    looking,       // its folder there, and what it needs
    copying,
    copying_save,
    ready,         // `content_path` can start
    failed,        // `failure` says why
};

enum class DeviceGameFailure
{
    none,
    cancelled,
    away,            // the device can't be reached, and the game isn't whole here
    not_allowed,
    not_found,       // the game isn't there any more
    files_missing,   // `names`: files it needs that aren't there
    files_outside,   // `names`: files it asks for outside its folder
    no_space,
    copy_failed,     // `names`: the file
    cache_failed,    // the cache can't be written
    save_failed,     // the game is here, its save isn't
    save_unknown,    // the device is away, and this core's save of this game was never looked for there
    record_failed,   // whose save is whose can't be read or written (device_saves_folder)
};

struct DeviceGameStatus
{
    DeviceGameStep           step = DeviceGameStep::idle;
    DeviceGameFailure        failure = DeviceGameFailure::none;
    std::vector<std::string> names;          // the files `failure` is about
    std::string              file;           // copying: the one on its way
    uint32_t                 file_number = 0;   // ... from 1, of `file_count`
    uint32_t                 file_count = 0;
    uint64_t                 copied = 0;     // copying: of all its files
    uint64_t                 total = 0;
    // ready:
    std::string              content_path;   // what the core is given (into an archive too)
    std::string              own_folder;     // device_saves_folder: for its saves and states
    bool                     offline = false;      // started from the cache: the device is away, or has it no more
    bool                     save_copied = false;
};

struct DeviceGame
{
    std::mutex            lock;     // guards `status`
    DeviceGameStatus      status;
    // The worker's, while it runs.
    DeviceGameSource      source;
    DeviceGameRequest     request;
    std::atomic<uint64_t> copied_before{0};   // the files that ended
    std::atomic<uint64_t> copied_now{0};      // the one on its way
    std::atomic<bool>     cancel{false};
    std::atomic<bool>     done{false};
    std::thread           worker;
};

// Begins (one at a time: another one going is stopped first).
void device_game_start(DeviceGame* game, const DeviceGameSource* source, const DeviceGameRequest* request);
// Cheap enough for every frame. `ready` and `failed` stay until the next
// start or stop.
void device_game_status(DeviceGame* game, DeviceGameStatus* status);
// Is the worker using the other device's connection?
bool device_game_busy(const DeviceGame* game);
// Ends soon after, `failed` with `cancelled`; doesn't wait.
void device_game_cancel(DeviceGame* game);
// Stops it, waits for the worker, and forgets how it ended.
void device_game_stop(DeviceGame* game);

#pragma once

// The other player's game among this device's own files (Andrés, 2026-12-29):
// in LINK CABLE netplay both devices run both consoles, a game never travels,
// so each device has to have both when they differ.
//
// A game is known by its size and CRC-32 (NetGuestGame), not by its name. In
// the background, in this order, so the usual case ends at once:
//   1. the files the app names (the game that runs, the one picked);
//   2. files of the game folders with its size, read to be sure;
//   3. zip and 7z archives there, by the list each has inside: first those
//      whose name looks like the game's.
//
// The result is the file as the core gets it: a game in an archive was taken
// out into the content cache.
//
// Main thread only, but for its worker.

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "net_guest.h"

enum class GameFinderState
{
    idle,        // nothing was asked
    searching,
    found,       // `path`
    missing,
};

struct GameFinder
{
    GameFinderState          state = GameFinderState::idle;
    NetGuestGame             wanted;
    std::string              path;       // found: what the core gets ("" for a core that runs without a game)
    // The worker's, while it runs.
    std::vector<std::string> files;      // looked at first (paths as LOAD GAME gives them, into an archive too)
    std::vector<std::string> folders;
    std::string              cache;
    std::string              result;
    bool                     result_found = false;
    std::thread              worker;
    std::atomic<bool>        cancel{false};
    std::atomic<bool>        done{false};
};

// Looks for `wanted` (a search already going for the same one goes on; for
// another it is stopped). `cache`: the content cache's folder.
void game_finder_start(GameFinder* finder, const NetGuestGame* wanted, const std::vector<std::string>* files,
                       const std::vector<std::string>* folders, const char* cache);
// Once a loop: `state` says how it ended.
void game_finder_update(GameFinder* finder);
// Its worker is reading, and may be taking a game out of an archive into the cache.
bool game_finder_busy(const GameFinder* finder);
// Stops it and forgets what it found. Waits for the file being read.
void game_finder_stop(GameFinder* finder);
// The player picked `path`, checked already: it is the one.
void game_finder_set_found(GameFinder* finder, const NetGuestGame* wanted, const char* path);

// Whether `content_path` (LOAD GAME's, so into an archive too) is `wanted`;
// `path` is then what the core gets. Reads the file: small games only on the
// main thread.
bool game_finder_check(const char* content_path, const NetGuestGame* wanted, const char* cache, std::string* path);

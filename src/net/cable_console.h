#pragma once

// The other player's console of a LINK CABLE netplay, on this device (Andrés,
// 2026-12-29): both devices run both consoles and the cable stays inside each,
// so beside our own game another copy of its core runs the other player's, in
// that player's state and with that player's options. Nobody sees it here
// (libretro_link_pair.h); rollback_play.h plays the two.
//
// It joins our game's link session as a follower that takes turns with it, so
// it loads and starts inside a frame of ours: cable_console_start returns with
// the two standing at the same frame, or failed. Our own game went on some
// frames by then: whoever starts it took our state first.
//
// The other player's save never becomes a file here: this console's save memory
// is never written (LibretroHost::saves_off). What a core may write by itself
// goes, with the core's copy, to `folder`, which is emptied when the console
// stops and when piccolo starts (a crash may have left it).
//
// Main thread only.

#include <string>
#include <vector>

#include "libretro_host.h"
#include "libretro_link_pair.h"
#include "libretro_link_session.h"
#include "net_rollback.h"

struct CableConsole
{
    bool                 running = false;
    std::string          folder;       // its own, inside piccolo's cache
    std::string          game_path;    // the other player's game on this device, "" for a core that runs without one
    NetRollbackSetup     setup;        // how the other player's core is set
    LibretroLinkSession* session = nullptr;
    LibretroHost*        own = nullptr;
    LibretroHost*        host = nullptr;   // the other player's (made at start, freed at stop)
    std::string          core_copy;        // a core is one instance per file
    uint32_t             copies_made = 0;  // each start's has its own name: an earlier one may still be open
    uint32_t             link_console = 0;
    LibretroLinkPair     pair;             // the two, by player
    // Its thread's, while it loads.
    bool                 loaded = false;
};

// `own` is our game's host, console 0 of `session`, and `own_player` which one
// we are (0: the host of the room). `folder`, `game_path` and `setup` are set
// already. False (logged) if it couldn't start; nothing is left of it then.
bool cable_console_start(CableConsole* console, LibretroLinkSession* session, LibretroHost* own, uint32_t own_player);
// It stops and goes, and our own game has nobody on the cable.
void cable_console_stop(CableConsole* console);

// Every file in `folder` is deleted (its empty folders stay).
void cable_console_clean(const char* folder);

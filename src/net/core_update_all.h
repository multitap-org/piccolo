#pragma once

// TOOLS > CORES' UPDATE ALL, with no GUI: while the job is active, whenever
// the downloader is idle, install the next listed core that has an update
// (not the running one, only free ones when the updater is free_only); it
// stops at the first error, or when none is left. The downloader itself
// (core_updater.h) is frontend-libretro's.
//
// Which cores are listed (the SHOW switches) is decided here too, so the job
// and the window's list agree: installed cores are always listed, the others
// when the switches allow their license and their type.
//
// The app owns the job (next to the cores window) and steps it every frame
// while the window is open; every press that ends the run (REFRESH, CANCEL,
// opening the window again) stops it.

#include <cstdint>

#include "core_updater.h"

// The SHOW switches (settings).
struct CoresShow
{
    bool non_free = false;
    bool legacy = false;
    bool experimental = false;
};

struct CoreUpdateAll
{
    bool active = false;   // UPDATE ALL was pressed and has not ended
};

// Is `entry` (an index into the updater's entries) in the list?
bool core_update_all_listed(const CoresShow* show, const CoreUpdater* updater, int32_t entry);

// The next core UPDATE ALL installs: listed, with an update, not the running
// core, free when the updater is free_only. -1 = none left.
int32_t core_update_all_next(const CoresShow* show, const CoreUpdater* updater, const char* running_file);

// A new run: the last error does not stop it.
void core_update_all_start(CoreUpdateAll* job, CoreUpdater* updater);
void core_update_all_stop(CoreUpdateAll* job);

// Every frame it is wanted: installs the next core when the downloader is
// idle; ends the job on an error or when none is left.
void core_update_all_step(CoreUpdateAll* job, CoreUpdater* updater, const CoresShow* show, const char* running_file);

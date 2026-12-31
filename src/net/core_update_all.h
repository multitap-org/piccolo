#pragma once

// TOOLS > CORE MANAGER's UPDATE ALL, with no GUI: while the job is active, whenever
// the downloader is idle, install the next listed core that has an update
// (not the running one, only free ones when the updater is free_only); it
// stops at the first error, or when none is left. The downloader itself
// (core_updater.h) is frontend-libretro's.
//
// Which cores are listed (the SHOW switches) is decided here too, so the job
// and the window's list agree: installed cores are always listed, the others
// when the switches allow their license and their type.
//
// Files in the cores folder that aren't usable cores (frontend-libretro's
// catalog says why: a bad file, a libretro API we don't support, missing
// symbols, a crash while it was inspected) are listed too, greyed, so the
// reason isn't only in the log.
//
// The app owns the job (next to the cores window) and steps it every frame
// while the window is open; every press that ends the run (REFRESH, CANCEL,
// opening the window again) stops it.

#include <cstdint>
#include <string>
#include <vector>

#include "core_catalog.h"
#include "core_updater.h"
#include "libretro_host_peek.h"
#include "piccolo_strings.h"   // generated: enum class Str (the texts are ids here, no GUI)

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

// Whether a core has `system` among its own ("Game Boy|Game Boy Color"); "" is every system.
bool core_update_all_has_system(const CoreIndexEntry* entry, const char* system);
// The systems the listed cores have, each once, by name.
void core_update_all_systems(const CoresShow* show, const CoreUpdater* updater, std::vector<std::string>* systems);

// The next core UPDATE ALL installs: listed, with an update, not the running
// core, free when the updater is free_only. -1 = none left.
int32_t core_update_all_next(const CoresShow* show, const CoreUpdater* updater, const char* running_file);

// A file of the catalog that can't be used, and why. Both point into the
// catalog, so they last until its next scan.
struct CoreUnusable
{
    const char* file_name = "";
    // The catalog's own words (English, as the host or the catalog wrote
    // them); "" when it gave none. Shown only when `code` has no words of
    // piccolo's (core_unusable_text).
    const char* reason = "";
    LibretroCoreError code = LibretroCoreError::none;   // why, as host-libretro tells it
};

// The catalog's unusable files, in its order (by file name), at most `max`.
// Returns how many were written.
int32_t core_update_all_unusable(const CoreCatalog* catalog, CoreUnusable* out, int32_t max);

// piccolo's words for why a core can't be used (strings.txt's
// core_error_<reason>: host-libretro's libretro_core_error_key) into `text`.
// False for none and unknown (a reason from a newer version's cache): the
// catalog's own text says more then, and NOT A USABLE CORE without one.
bool core_unusable_text(LibretroCoreError code, Str* text);

// A new run: the last error does not stop it.
void core_update_all_start(CoreUpdateAll* job, CoreUpdater* updater);
void core_update_all_stop(CoreUpdateAll* job);

// Every frame it is wanted: installs the next core when the downloader is
// idle; ends the job on an error or when none is left.
void core_update_all_step(CoreUpdateAll* job, CoreUpdater* updater, const CoresShow* show, const char* running_file);

#pragma once

// The rewind's setup, with no GUI: GENERAL > REWIND (mode, LENGTH, the
// snapshot frequency, MEMORY) and the game's REWIND KNOWN become the
// CoreRewindSettings of the app's history, and recording starts with the
// game; and AUTO's verdict goes from the history to the game's settings. The
// DVR widget (dvr_widget.h) only draws and drives the history it is given.
//
// rewind_setup_settings is the conversion itself, without the settings store
// or the machine: the tests feed it values and a RAM figure.

#include <cstdint>

#include "core_rewind.h"

struct CoreSession;
struct Settings;

// The settings' values as they are kept (text for the modes, numbers as read).
struct RewindSetupValues
{
    const char* mode = nullptr;        // REWIND: "off", "automatic", "scrub", "snapshots" (nullptr: automatic)
    const char* known = nullptr;       // REWIND KNOWN, in the game's layer (nullptr: none)
    uint32_t    length_minutes = 0;    // LENGTH
    uint32_t    snapshot_frequency = 0;   // seconds between snapshots
    uint64_t    memory_megabytes = 0;     // MEMORY, 0 = AUTO
};

// A mode as the settings spell it; nullptr or anything unknown: automatic.
RewindMode rewind_setup_mode_from(const char* value);

// MEMORY in megabytes: 0 (AUTO) is this platform's default; never more than
// a quarter of `ram_megabytes` (the device's memory, 0 or less: unknown, no limit).
uint64_t rewind_setup_memory_megabytes(uint64_t requested, int32_t ram_megabytes);

// The history's configuration from the values.
void rewind_setup_settings(CoreRewindSettings* config, const RewindSetupValues* values, int32_t ram_megabytes);

// The game just started (the session runs it, the settings' context is the
// game's): the history is configured as REWIND says, the session records
// into it, and recording starts when the core runs.
void rewind_setup_start(CoreRewind* rewind, CoreSession* session, const Settings* settings);

// AUTO decided this frame: the mode to keep as the game's REWIND KNOWN
// (scrub / snapshots). False otherwise.
bool rewind_setup_take_verdict(CoreRewind* rewind, RewindMode* known);

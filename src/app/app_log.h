#pragma once

// SETTINGS > GENERAL > LOGGING (Andrés, 2026-12-16; piccolo_settings.h), on
// hosts-common's host_log:
//
//   - LOG LEVEL: piccolo's own lines, its SDL_Log ones (every category's
//     priority) and the libraries' host_log ones.
//   - CORE LOG LEVEL: the lines a core logs ("[core]", host-libretro's
//     core_log), on their own floor.
//   - LOG TO FILE: every line also in <piccolo's folder>/piccolo.log, emptied
//     when it opens (each start, or turned on); closed when turned off.
//
// Applied at startup, once the settings are read, and at once when they
// change (checked every loop; nothing is done while they stay the same).

#include <cstdint>
#include <string>

#include <SDL3/SDL_log.h>

struct App;

struct AppLog
{
    // SDL's own output, which piccolo's (writing the log file too) passes
    // every line on to.
    SDL_LogOutputFunction default_output = nullptr;
    void*                 default_data = nullptr;
    bool                  installed = false;
    // What was applied (applied: at least once).
    bool        applied = false;
    int32_t     level = -1;
    int32_t     core_level = -1;
    bool        core_off = false;
    bool        to_file = false;
    std::string file_path;
};

// After the settings are read: piccolo's output installed, the settings applied.
void app_log_start(App* app);

// Every loop: LOGGING's settings applied when they changed.
void app_log_apply(App* app);

// At the very end: SDL's output back, the log file closed.
void app_log_stop(App* app);

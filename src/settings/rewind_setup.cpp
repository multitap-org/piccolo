#include "rewind_setup.h"

#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

#include "core_session.h"
#include "piccolo_settings.h"
#include "settings.h"

RewindMode rewind_setup_mode_from(const char* value)
{
    if (value == nullptr)
    {
        return RewindMode::automatic;
    }
    if (std::strcmp(value, "off") == 0)
    {
        return RewindMode::off;
    }
    if (std::strcmp(value, "scrub") == 0)
    {
        return RewindMode::scrub;
    }
    if (std::strcmp(value, "snapshots") == 0)
    {
        return RewindMode::snapshots;
    }
    return RewindMode::automatic;
}

static uint32_t number_of(const Settings* settings, const char* key)
{
    const char* value = settings_get(settings, key, nullptr);
    return value != nullptr ? static_cast<uint32_t>(std::strtoul(value, nullptr, 10)) : 0;
}

uint64_t rewind_setup_memory_megabytes(uint64_t requested, int32_t ram_megabytes)
{
    uint64_t megabytes = requested;
    if (megabytes == 0)   // AUTO
    {
#if defined(SDL_PLATFORM_ANDROID)
        megabytes = 128;
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
        megabytes = 32;   // the whole page has 256 MiB, games and saves included (docs/wasm.md)
#else
        megabytes = 256;
#endif
    }
    // Never more than a quarter of the device's memory (Andrés: "el techo
    // que el dispositivo permita"). After a PLAY FROM HERE the kept lane
    // takes as much again (its own history, the same size).
    if (ram_megabytes > 0 && megabytes > static_cast<uint64_t>(ram_megabytes) / 4)
    {
        megabytes = static_cast<uint64_t>(ram_megabytes) / 4;
    }
    return megabytes;
}

void rewind_setup_settings(CoreRewindSettings* config, const RewindSetupValues* values, int32_t ram_megabytes)
{
    config->mode             = rewind_setup_mode_from(values->mode);
    config->known            = rewind_setup_mode_from(values->known);
    // LENGTH for both modes; SNAPSHOTS keeps as many as LENGTH needs at its frequency.
    uint32_t length_seconds  = values->length_minutes * 60;
    uint32_t frequency       = values->snapshot_frequency;
    frequency                = frequency > 0 ? frequency : 1;
    config->scrub_seconds    = length_seconds;
    config->snapshot_seconds = frequency;
    config->snapshots_kept   = length_seconds / frequency > 0 ? length_seconds / frequency : 1;
    if (config->known == RewindMode::off)
    {
        config->known = RewindMode::automatic;
    }
#if defined(SDL_PLATFORM_EMSCRIPTEN)
    // The browser: AUTO is SNAPSHOTS, never measured. The core, the page and
    // everything else share one thread there, and SCRUB's state every frame
    // was too much on a phone (Andrés, 2026-11-21).
    if (config->mode == RewindMode::automatic)
    {
        config->mode = RewindMode::snapshots;
    }
#endif
    config->memory_bytes = static_cast<size_t>(rewind_setup_memory_megabytes(values->memory_megabytes, ram_megabytes)) << 20;
}

void rewind_setup_start(CoreRewind* rewind, CoreSession* session, const Settings* settings)
{
    RewindSetupValues values;
    values.mode = settings_get(settings, PICCOLO_REWIND, nullptr);
    values.known = settings_get_layer(settings, SettingLayer::game, PICCOLO_REWIND_KNOWN);
    values.length_minutes = number_of(settings, PICCOLO_REWIND_LENGTH);
    values.snapshot_frequency = number_of(settings, PICCOLO_REWIND_SNAPSHOT_FREQUENCY);
    values.memory_megabytes = number_of(settings, PICCOLO_REWIND_MEMORY);
    rewind_setup_settings(&rewind->settings, &values, SDL_GetSystemRAM());

    session->rewind = rewind;
    if (core_session_running(session))
    {
        core_rewind_start(rewind, session->host, session->host->av_info.timing.fps);
    }
}

bool rewind_setup_take_verdict(CoreRewind* rewind, RewindMode* known)
{
    if (!rewind->verdict)
    {
        return false;
    }
    rewind->verdict = false;
    *known = rewind->state == CoreRewindState::scrub ? RewindMode::scrub : RewindMode::snapshots;
    return true;
}

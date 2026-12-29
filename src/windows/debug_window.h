#pragma once

// The debug window (MENU > DEBUG): the build's version and commit (Andrés,
// 2026-12-25), the numbers of STATISTICS' card, EXPERIMENTAL FEATURES (a
// check per feature, Andrés 2026-12-27) and the menu snow (Andrés,
// 2026-12-22: nothing else). Its own words are in English only: it's for
// developers. It's drawn at UI HELP SIZE (Andrés, 2026-12-27).
//
// The pattern of every window: the app (src/app/) fills a DebugWindowState (plain
// data, no GUI), debug_window_draw draws it with retroui and returns what was
// pressed as a DebugWindowAction, and the app applies it.

#include <cstdint>

#include "fps_meter.h"
#include "retro_ui_font.h"
#include "snow_view.h"

// MENU > DEBUG > SNOW: the menu snow (an easter egg with no setting) forced
// on or off, or left to the season. Saved (PICCOLO_DEBUG_SNOW, whose values
// are in this order).
enum class DebugSnow
{
    automatic,   // AUTO: December 24 to 28, local date
    on,
    off,
};

// EXPERIMENTAL FEATURES' checks, in this order (each a saved setting,
// piccolo_settings.h's PICCOLO_EXPERIMENTAL_*).
enum class DebugExperimental : uint32_t
{
    link_cable,
    run_ahead,   // INTERNAL RUN-AHEAD CALLBACK
    netplay,     // NETPLAY
};
constexpr uint32_t DEBUG_EXPERIMENTAL_COUNT = 3;

// One check: its SETTINGS label and help, translated.
struct DebugExperimentalCheck
{
    bool        on = false;
    const char* label = "";
    const char* help  = "";
};

struct DebugWindowState
{
    // The build
    const char* version = "";   // PICCOLO_VERSION (piccolo_version.h, made by the build)
    const char* commit  = "";   // PICCOLO_COMMIT (piccolo_commit.h, the same); "" = built without git

    // STATISTICS' card at TIMING, whatever its setting
    bool         game_running = false;   // without a game there are no numbers
    FpsMeterCard statistics;

    // EXPERIMENTAL FEATURES: its title and the line under it, translated, and a
    // check per feature (DebugExperimental's order)
    const char*            experimental_title = "";
    const char*            experimental_help  = "";
    DebugExperimentalCheck experimental[DEBUG_EXPERIMENTAL_COUNT];

    // SNOW
    DebugSnow  snow = DebugSnow::automatic;
    bool       snow_in_season = false;    // today is in the snow's season (local date)
    bool       snow_falling = false;      // the snow shows now (MAIN MENU or a widget)
    SnowParams snow_params = {};          // its knobs (snow_view.h), memory only
};

enum class DebugWindowPress
{
    none,
    sleigh_now,     // the December 25 sleigh crosses now (the snow must be falling)
    snow_restart,   // the snow starts again from the sky
};

struct DebugWindowAction
{
    // False while another window covers it: it isn't drawn then, and what is
    // below says nothing (it would save SNOW back to AUTO).
    bool       drawn = false;
    DebugWindowPress press = DebugWindowPress::none;
    bool       closed = false;
    DebugSnow  snow = DebugSnow::automatic;      // SNOW after this frame
    bool       experimental[DEBUG_EXPERIMENTAL_COUNT] = {};   // EXPERIMENTAL FEATURES' checks after this frame
    SnowParams snow_params = {};                 // the knobs after this frame
};

// Draws the window (inside the retro theme's push / pop, done here).
// action->snow, experimental and snow_params start as the state's.
void debug_window_draw(const DebugWindowState* state, RetroUiFont* pixel_font, int32_t scale, DebugWindowAction* action);

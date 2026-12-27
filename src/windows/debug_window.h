#pragma once

// The debug window (MENU > DEBUG): the build's version and commit (Andrés,
// 2026-12-25), the numbers of STATISTICS' card, EXPERIMENTAL FEATURES and the
// menu snow (Andrés, 2026-12-22: nothing else). Its own words are in English
// only: it's for developers.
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

struct DebugWindowState
{
    // The build
    const char* version = "";   // PICCOLO_VERSION (piccolo_version.h, made by the build)
    const char* commit  = "";   // PICCOLO_COMMIT (piccolo_commit.h, the same); "" = built without git

    // STATISTICS' card at TIMING, whatever its setting
    bool         game_running = false;   // without a game there are no numbers
    FpsMeterCard statistics;

    // EXPERIMENTAL FEATURES (a saved setting, PICCOLO_EXPERIMENTAL_FEATURES)
    bool        experimental_features = false;
    const char* experimental_label = "";   // its SETTINGS label and help, translated
    const char* experimental_help  = "";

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
    bool       experimental_features = false;    // EXPERIMENTAL FEATURES after this frame
    SnowParams snow_params = {};                 // the knobs after this frame
};

// Draws the window (inside the retro theme's push / pop, done here).
// action->snow, experimental_features and snow_params start as the state's.
void debug_window_draw(const DebugWindowState* state, RetroUiFont* pixel_font, int32_t scale, DebugWindowAction* action);

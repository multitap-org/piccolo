#pragma once

// The debug window's glue (MENU > DEBUG): what it shows and what it forces.
// (app_debug.cpp; each function's comment is at its definition.)

#include "about_window.h"
#include "debug_preview.h"
#include "debug_window.h"
#include "libretro.h"

struct App;

// The debug window, ABOUT: what app_debug.cpp keeps between frames (app->debug).
struct AppDebug
{
    bool     show_debug_window = false;
    DebugPreviews    debug_previews;          // the debug window's fake cards and windows (debug_preview.h)
    AboutWindow      about_window = {};       // MISC > ABOUT
};

// The debug window
void debug_window_state(App* app, DebugWindowState* state);
void debug_window_apply(App* app, const DebugWindowAction* action);

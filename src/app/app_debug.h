#pragma once

// The debug window's glue (MENU > DEBUG): what it shows and what it forces.
// (app_debug.cpp; each function's comment is at its definition.)

#include "button_guide_bar.h"
#include "about_window.h"
#include "debug_preview.h"
#include "debug_window.h"
#include "libretro.h"

struct App;

// The debug window, ABOUT: what app_debug.cpp keeps between frames (app->debug).
// MENU > DEBUG: the button guide as a controller's that isn't here.
enum class ButtonGuidePreview
{
    none,
    xbox,
    playstation,
    nintendo,
    nes,
    keyboard,
    mouse,
    play,   // nothing pressed for a while
    resume, // ...over a game, on the menu bar
    count,
};

struct AppDebug
{
    uint32_t statistics_test = 0;      // STATISTICS' card with made-up numbers: 1 all well, 2 late frames
    uint64_t statistics_test_ms = 0;   // since when (a few seconds)
    bool     show_debug_window = false;
    bool     quick_menu_panel = false;   // QUICK MENU STYLE: PANEL on the desktop too (memory only, never saved)
    DebugPreviews    debug_previews;          // the debug window's fake cards and windows (debug_preview.h)
    AboutWindow      about_window = {};       // MISC > ABOUT
    ButtonGuidePreview guide_preview = ButtonGuidePreview::none;
};

// The debug window
void debug_window_state(App* app, DebugWindowState* state);
void debug_guide_preview(const App* app, ButtonGuideBarState* state);
void debug_window_apply(App* app, const DebugWindowAction* action);
bool debug_open_remapper(App* app);

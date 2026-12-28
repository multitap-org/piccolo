#pragma once

// The debug window's glue (MENU > DEBUG): what it shows and what it changes.
// (app_debug.cpp; each function's comment is at its definition.)

#include "about_window.h"
#include "help_window.h"
#include "debug_window.h"

struct App;

// The debug window and ABOUT: what app_debug.cpp keeps between frames (app->debug).
struct AppDebug
{
    bool        show_debug_window = false;
    AboutWindow about_window = {};   // MISC > ABOUT
    HelpWindow  help_window;         // MISC > HELP
};

// The debug window
void debug_window_state(const App* app, DebugWindowState* state);
void debug_window_apply(App* app, const DebugWindowAction* action);

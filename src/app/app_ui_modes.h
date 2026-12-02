#pragma once

// (app_ui_modes.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "bind_capture.h"
#include "core_config_window.h"
#include "libretro.h"
#include "macro_recorder.h"
#include "quick_menu.h"
#include "ui_mode.h"

struct App;

// What has the screen and the input: what app_ui_modes.cpp keeps between frames (app->modes).
struct AppModes
{
    bool quick_menu_presets = false;   // SHADER's presets were read (its tab is up)
    // What was last followed of app->ui (ui_mode.h: GAME, a window widget or
    // MAIN MENU has the screen and the input).
    uint32_t    ui_changes_seen = 0;               // ui.changes already followed (ui_follow_changes)
    UiWidget    ui_widget_applied = UiWidget::none; // the widget the windows were last set up for
    QuickMenu quick_menu;              // F1 while a game runs: the actions (a window widget)
    CoreConfigWindow core_config;      // CORE CONFIGURATION: the core's options, controls, shader (a MAIN MENU window)
    BindCapture remap_capture;         // ...its remap view's SET / BIND ALL in progress
    MacroRecorder macro_recorder;      // ...its macro editor's recording
};

// Windows and input grabs
UiGrab grab_now(const App* app);
void cancel_grabs(App* app);
void release_input(App* app);   // every held key is let go, as a mode change does

// Changing mode
void ui_follow_changes(App* app);
void app_enter_game(App* app);
void app_leave_main_menu(App* app);
void app_enter_main_menu(App* app);
bool quick_menu_up(const App* app);
void app_open_widget(App* app, UiWidget widget);
void app_open_quick_menu(App* app);
void app_open_core_config(App* app, uint32_t port, uint32_t controller);

// Once per loop: following what opened and closed
void ui_sync_windows(App* app);
void ui_follow_widgets(App* app);
void ui_follow_grabs(App* app);
UiDerived app_derive(const App* app);

// Who has the input, and BACK
bool game_has_keyboard(const App* app);
bool ui_is_up(const App* app);
void ui_do_back(App* app);
void app_back_button(App* app);
void resume_game(App* app);

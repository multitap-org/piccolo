#pragma once

// (app_ui_modes.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "bind_capture.h"
#include "core_config_window.h"
#include "libretro.h"
#include "macro_recorder.h"
#include "panel_levels.h"
#include "params_window.h"
#include "quick_menu.h"
#include "ui_mode.h"

struct App;

// What has the screen and the input: what app_ui_modes.cpp keeps between frames (app->modes).
struct AppModes
{
    bool quick_menu_presets = false;   // SHADER's presets were read (its tab is up)
    uint32_t    ui_changes_seen = 0;               // ui.changes already followed (ui_follow_changes)
    bool        layers_applied[UI_LAYER_MAX] = {};  // what was open then
    QuickMenu quick_menu;              // F1 while a game runs: the actions (a window widget)
    ParamsWindow params;               // PICTURE > PARAMETERS
    CoreConfigWindow core_config;      // CORE CONFIGURATION: the core's options, controls, shader (a MAIN MENU window)
    BindCapture remap_capture;         // ...its remap view's SET / BIND ALL in progress
    MacroRecorder macro_recorder;      // ...its macro editor's recording
    PanelLevel  panel_last = PanelLevel::none;   // a phone's one panel: the level it showed last frame (none: not up)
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
// A phone's one panel (panel_levels.h): the level up, a foot tab, its ×.
PanelLevel app_panel_level(const App* app);
void app_panel_switch(App* app, PanelLevel level);
void app_panel_close_all(App* app);
void app_panel_strip(const App* app, PanelStrip* strip);   // SETTINGS' and INPUT's strip
void app_panel_quick_page(App* app, int32_t page);         // ... a tab of it tapped: the QUICK MENU on that page
bool quick_menu_up(const App* app);
bool quick_menu_drawn_here(const App* app);   // ... and piccolo draws it, not the browser's page
void app_quick_menu_state(const App* app, QuickMenuState* state);   // what it shows of the game (the web page's too)
void app_open_widget(App* app, UiLayer layer);
void app_close(App* app, UiLayer layer);
void app_toggle_main_menu(App* app);
void app_menu_key(App* app);
void app_close_to_under(App* app, UiLayer layer);
void app_toggle_widget(App* app, UiLayer layer);
void app_open_quick_menu(App* app);
void app_open_core_config(App* app, uint32_t port, uint32_t controller);
// The remapper widget (its menu) for that controller on that port, over what
// is up; `remap_all`: straight into REMAP ALL (CONTROLS' BIND ALL).
void app_open_remapper(App* app, uint32_t port, uint32_t controller, bool remap_all);
// The controls of the core's device on the remapper's port (again when CORE DEVICE changes).
void app_remapper_controls(App* app);
// The creators' draft kept in step with the remapper's CONTROLS instance (every frame).
void app_remapper_keep_draft(App* app);

// Once per loop: following what opened and closed
void ui_sync_windows(App* app);
void ui_follow_grabs(App* app);
UiDerived app_derive(const App* app);

// Who has the input, and BACK
bool game_has_keyboard(const App* app);
bool app_desktop_ui(const App* app);
bool ui_is_up(const App* app);
bool ui_top_has_page(const App* app);
bool ui_top_has_tabs(const App* app);
bool ui_top_page_up(App* app);
void ui_do_back(App* app);
void ui_hold_back(App* app);
void app_back_button(App* app);
void resume_game(App* app);

#pragma once

// The frame's UI, once per loop: what moves on its own (app_ui_update), the
// UiView filled from the App (app_ui_view), the windows ui_draw draws into
// (app_ui_windows), and what the UI asked for done (app_apply_ui). None of
// them draw: ui_draw does, between the view and the apply. Also the UI's
// language (update_language).
// (app_ui.cpp; each function's comment is at its definition.)

#include "app.h"

// What the frame's UI phases decided that its apply needs too: the clocks
// the windows were updated with, and what stood before drawing.
struct AppUiFrame
{
    uint64_t    config_now = 0;
    uint64_t    dvr_now = 0;
    uint64_t    input_now = 0;
    uint64_t    map_now = 0;
    bool        hosts_known = false;     // SETTINGS > NETWORK listed FILE MANAGER's hosts (its FORGET goes there)
    bool        input_was_open = false;  // INPUT was open before drawing (closing it saves)
};

void app_ui_update(App* app, AppUiFrame* frame, UiView* view);
void app_ui_update_scale(App* app, float screen_width, float screen_height);
void app_ui_view(App* app, AppUiFrame* frame, UiView* view);
void app_ui_windows(App* app, UiWindows* windows);
void app_apply_ui(App* app, const UiView* view, const AppUiFrame* frame, UiActions* actions);

// The UI's language
void update_language(App* app);

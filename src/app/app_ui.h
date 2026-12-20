#pragma once

// The frame's UI, once per loop: what moves on its own (app_ui_update), the
// UiView filled from the App (app_ui_view), the windows ui_draw draws into
// (app_ui_windows), and what the UI asked for done (app_apply_ui). None of
// them draw: ui_draw does, between the view and the apply. Also the UI's
// language (update_language).
// (app_ui.cpp; each function's comment is at its definition.)

#include "app.h"

void app_ui_update(App* app, AppUiFrame* frame, UiView* view);
void app_ui_view(App* app, AppUiFrame* frame, UiView* view);
void app_ui_windows(App* app, UiWindows* windows);
void app_apply_ui(App* app, const UiView* view, const AppUiFrame* frame, UiActions* actions);

// STATISTICS' card, at a level that isn't OFF (the web page draws it too), and
// whether MENU > DEBUG's made-up one is up.
void app_statistics_card(const App* app, bool preview, uint32_t statistics, FpsMeterCard* card);
bool app_statistics_preview(const App* app);
FpsMeterLevel app_statistics_level(uint32_t statistics);   // PICCOLO_STATISTICS_*

// The UI's language
void update_language(App* app);

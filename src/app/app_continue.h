#pragma once

// The CONTINUE card (continue_panel.h): the last game closed, on the empty
// screen under MAIN MENU's bar; whether it shows, its view, and what its
// buttons and tiles do.
// (app_continue.cpp; each function's comment is at its definition.)

#include "app.h"

bool continue_card_active(const App* app);
void continue_card_press(App* app, ContinueViewButton button);
void continue_card_choose(App* app, uint32_t tile);
void continue_card_choose_position(App* app, size_t position);
void continue_card_update(App* app, const UiView* view);
void continue_card_view(const App* app, UiView* view);

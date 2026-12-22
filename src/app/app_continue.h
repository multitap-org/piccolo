#pragma once

// The CONTINUE card (continue_panel.h): the last game closed, on the empty
// screen under MAIN MENU's bar; whether it shows, its view, and what its
// buttons and tiles do.
// (app_continue.cpp; each function's comment is at its definition.)

#include <cstddef>
#include <cstdint>

#include "continue_panel.h"
#include "continue_window.h"

struct App;
struct UiView;

// The CONTINUE card: what app_continue.cpp keeps between frames (app->continue_card).
struct AppContinue
{
    ContinuePanel  panel;
    ContinueWindow window;   // the desktop shows the card in it (continue_window.h)
};

bool continue_card_active(const App* app);
void continue_card_press(App* app, ContinueViewButton button);
void continue_card_choose(App* app, uint32_t tile);
void continue_card_choose_position(App* app, size_t position);
void continue_card_update(App* app, const UiView* view);
void continue_card_view(const App* app, UiView* view);

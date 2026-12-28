#pragma once

// SAVE SLOTS (slots_window.h) in the app: opening it, what it shows and the
// slot picked in it.
// (app_slots.cpp; each function's comment is at its definition.)

#include "bottom_sheet.h"
#include "slots_window.h"

struct App;
struct UiActions;
struct UiView;

struct AppSlots
{
    bool        open = false;      // UiLayer::slots
    bool        opening = false;   // its first frame: the focus on the slot in use
    BottomSheet sheet;
    SlotsWindowFocus on = SlotsWindowFocus::card;   // what has the focus there (the button guide's)
};

void app_slots_open(App* app);
void app_slots_closed(App* app);
void app_slots_step(App* app, int32_t direction);
void app_slots_view(App* app, UiView* view);
void app_slots_apply(App* app, const UiActions* actions);

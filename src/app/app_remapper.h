#pragma once

// INPUT REMAPPING (remapper.h, remapper_widget.h) in the app: opening it on a
// controller, its view and what was done in it, and TEST's trip to the game.
// (app_remapper.cpp; each function's comment is at its definition.)

#include <cstdint>

struct App;
struct RemapperWidgetAction;
struct UiView;

void app_open_remapper(App* app, uint32_t port, uint32_t controller, bool remap_all);
void app_close_remapper(App* app);
void app_remapper_view(App* app, UiView* view);
void app_remapper_apply(App* app, RemapperWidgetAction* action, uint64_t now_ms);
void app_remap_trip(App* app, bool remapper_top);   // `remapper_top`: it is what is on top

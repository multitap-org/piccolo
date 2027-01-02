#pragma once

// STATISTICS (SHOW FPS) over the game: its card's numbers, and its buttons,
// dragging and hotkey. The meter itself is fps_meter.h.

#include <cstdint>

struct App;
struct FpsMeterCard;

// The card at a level that isn't OFF (the web page and MENU > DEBUG show it
// too). A game runs.
void app_statistics_card(const App* app, uint32_t statistics, FpsMeterCard* card);
void statistics_fingers_update(App* app);
void statistics_hotkey(App* app);
void statistics_set(App* app, uint32_t statistics);   // PICCOLO_STATISTICS_OFF...
void statistics_toggle(App* app);

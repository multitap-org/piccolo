#pragma once

// The mice (Andrés, 2026-12-27): in a window one is free, the system's pointer.
// In full screen with a game that reads one, or with two on ports, piccolo
// grabs them, the only way the system tells them apart, and each has a pointer
// of its own, in its player's color: over the game and over the menus (player_pointers, app_ui.cpp).

#include <cstdint>

#include <SDL3/SDL_events.h>

#include "input_bindings.h"

struct App;

// Over a menu, while grabbed: where each port's pointer is (screen pixels).
struct MenuMice
{
    bool     shown = false;
    float    x[INPUT_PORT_COUNT] = {};
    float    y[INPUT_PORT_COUNT] = {};
    uint32_t held_port = 0;               // whose buttons these are:
    SDL_MouseButtonFlags held = 0;        // down now
};

bool mouse_on_port(const App* app, uint32_t port);
// A pointer to draw over the menu for this port: its mouse's, or port 1's while none has joined.
bool menu_mouse_on_port(const App* app, uint32_t port);
// The linked console a port's mouse is for; 0: any.
uint32_t cursor_console(const App* app, uint32_t port);

// Once per loop, before the router: where a new mouse's click joins, and each
// one kept on its console's screens.
void place_new_mice(App* app);
void keep_cursors_on_consoles(App* app);
// ...and after it.
void update_mouse_grab(App* app, const InputFrame* frame, bool ui_up);

// What the toolkit and the on-screen pad get for one of SDL's events: itself,
// nothing (the game's mouse), or a menu's mouse at its own pointer.
constexpr uint32_t MICE_UI_EVENTS_MAX = 2;
uint32_t mice_ui_events(App* app, const SDL_Event* event, SDL_Event out[MICE_UI_EVENTS_MAX]);

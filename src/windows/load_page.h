#pragma once

// On a phone, a console or a TV nothing opens as a window over the menu: what
// stands between LOAD and the game is a page there, like LOAD GAME's
// (load_game_page.h; mockup piccolo-agents docs/mockups/play-remote, 7):
//
//   ◀ LOAD GAME              ◀ CORE
//                            SEVERAL CORES CAN LOAD ...
//   COPYING METROID FUSION   MGBA
//   [###########.....]       0.10.3
//   5.0 MB OF 8.0 MB         GPSP
//                            1.0
//   [        CANCEL        ]
//
// The same states and actions as their windows (device_game_window.h,
// load_core_window.h), drawn in retroui's touch look. ui.cpp picks.

#include <cstdint>

#include "device_game_window.h"
#include "load_core_window.h"
#include "retro_ui_font.h"
#include "touch_list.h"

struct LoadPage
{
    uint32_t  shown = 0;       // what it had last frame (0: it wasn't up): something else takes the focus again
    float     scroll = 0.0f;   // retro pixels
    TouchDrag drag;
};

void load_page_device_game_draw(LoadPage* page, const DeviceGameWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                                DeviceGameWindowAction* action);
// A tap on a core loads with it, as in LOAD GAME.
void load_page_core_draw(LoadPage* page, const LoadCoreWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                         LoadCoreWindowAction* action);

#pragma once

// SCREEN MANAGER: where a game's views go (a DS's TOP and BOTTOM, the link
// cable's consoles). F7 pops it up during the game; QUICK MENU > PICTURE >
// SCREEN LAYOUT opens it too (Andrés, 2026-12-13). Mockup: ds-viewports.
//
//   +- SCREEN MANAGER ------------------------------------------+
//   | [T|B]  [T/B]  [T B]  [T b]  [T]                           |
//   | AUTO   SIDE   TOP /  PRIM / PRIMARY                      |
//   |        BY SIDE BOTTOM SECOND.                            |
//   +-----------------------------------------------------------+
//
// Five tiles, SCREEN LAYOUT's values, each with a mini of that layout for
// this game's views; the views move live as the focus goes through them
// (that's the choice). PAGE LEFT / RIGHT (QUICK SWITCH's keys, Page Up /
// Page Down) change the primary view on PRIMARY / SECONDARY and PRIMARY.
// ACCEPT, F7 or BACK closes it. On a phone held upright: two columns.
//
// Split like every window: screen_manager_window_state fills what it shows
// (no GUI), screen_manager_window_draw draws it and records the answer; the
// app acts on it (app_views.h).

#include <cstdint>

#include "localization.h"
#include "retro_ui_font.h"
#include "screen_layout.h"

constexpr uint32_t SCREEN_MANAGER_TILES = 5;

struct ScreenManagerWindowState
{
    const Localization* strings = nullptr;
    ScreenLayoutMode    mode = ScreenLayoutMode::automatic;   // the layout in use: its tile has the focus when it opens
    uint32_t            view_count = 2;
    float               aspect[SCREEN_LAYOUT_MAX_VIEWS] = {};
    bool                excluded[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t            primary = 0;
    float               gap_share = 0.0f;   // SCREEN GAP, a share of a view's height
    float               screen_aspect = 16.0f / 9.0f;   // the window's, for the minis
    bool                ds = true;          // two views: T and B on the minis (else 1, 2, ...)
    char                switch_keys[32] = {};   // QUICK SWITCH's keys: "PG UP / PG DN"
};

struct ScreenManagerWindowAction
{
    bool             focused = false;   // a tile has the focus: `mode` is its layout (applied live)
    ScreenLayoutMode mode = ScreenLayoutMode::automatic;
    bool             close = false;     // ACCEPT on a tile, or the X
};

// The views' labels over the game, for a moment after the views show or
// change (Andrés, 2026-12-13): each view's name at its top left (TOP,
// BOTTOM), and TOUCH over the whole touch screen. They fade on their own.
struct ScreenLabelsView
{
    uint32_t   count = 0;
    ScreenRect rect[SCREEN_LAYOUT_MAX_VIEWS] = {};   // window pixels (the views as drawn now)
    float      view_alpha[SCREEN_LAYOUT_MAX_VIEWS] = {};
    char       name[SCREEN_LAYOUT_MAX_VIEWS][16] = {};
    float      alpha = 0.0f;         // the names'
    int32_t    touch = -1;           // the touch screen's view, or -1
    char       touch_text[16] = {};  // TOUCH
    float      touch_alpha = 0.0f;
};

// Behind every window, over the game.
void screen_labels_draw(const ScreenLabelsView* labels, RetroUiFont* pixel_font, int32_t scale);

void screen_manager_window_state(ScreenManagerWindowState* state, const Localization* strings);
// Draws it (at the bottom of the screen, over the game).
void screen_manager_window_draw(const ScreenManagerWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                                bool opening, ScreenManagerWindowAction* action);

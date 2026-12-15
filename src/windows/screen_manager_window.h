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
// (that's the choice). PAGE LEFT / RIGHT (QUICK SWITCH's: LB / RB, Page Up /
// Page Down) change the primary view on PRIMARY / SECONDARY and PRIMARY; the
// help names them as the controller in use has them. ACCEPT, the X, its
// hotkey or BACK held closes it (a tap of BACK goes up a page, and it has
// none: ui_mode.h's one rule). On a phone (page mode) it's a strip along the
// bottom, over the game, which stays where it is behind it; its tiles one row
// that a finger scrolls sideways (Andrés, 2026-12-14; mockup:
// screen-manager-phone). On an upright screen otherwise: two columns.
//
// The app fills its state (app_views_view; the DEBUG preview its own, with
// fake screens); screen_manager_window_draw draws it and records the answer;
// the app acts on it (app_views_apply).

#include <cstdint>

#include "localization.h"
#include "retro_ui_font.h"
#include "screen_layout.h"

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
    char                switch_keys[64] = {};   // PAGE LEFT / RIGHT as the controller in use names them: "LB / RB", "PG UP / PG DN"
    bool                preview = false;        // DEBUG's: a window of its own (the real one may be up too)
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

// Draws it (at the bottom of the screen, over the game).
void screen_manager_window_draw(const ScreenManagerWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                                bool opening, ScreenManagerWindowAction* action);

#pragma once

// SCREEN MANAGER: where a game's views go (a DS's TOP and BOTTOM, the link
// cable's consoles). F7 pops it up during the game; QUICK MENU > PICTURE >
// SCREEN LAYOUT opens it too (Andrés, 2026-12-13). Mockup: ds-viewports.
//
// PORT MANAGER's layout (Andrés, 2026-12-16: "el screen manager debe seguir
// el layout, full width y hay demasiados bordes, y no necesita tooltips"):
// a sheet across the bottom over the game (bottom_sheet.h), its dark title
// band, a card per layout with nothing around it but its face, the one in
// use outlined; the button guide's line under it says the keys.
//
//   +-------------------------------------------------------------+
//   | ### SCREEN MANAGER ######################################## |
//   | +---------+ +---------+ +---------+ +---------+ +---------+ |
//   | |  AUTO   | |  SIDE   | |  TOP /  | | PRIMARY | | PRIMARY | |
//   | | [T][B]  | | [T][B]  | |  [T]    | | [T ][b] | |  [T]    | |
//   | +---------+ +---------+ +---------+ +---------+ +---------+ |
//   +-------------------------------------------------------------+
//
// Five cards, SCREEN LAYOUT's values, each with a mini of that layout for
// this game's views; the views move live as the focus goes through them
// (that's the choice). PAGE LEFT / RIGHT (QUICK SWITCH's: LB / RB, Page Up /
// Page Down) change the primary view on PRIMARY / SECONDARY and PRIMARY.
// ACCEPT, a click or a tap on a card, its hotkey or BACK held closes it (a
// tap of BACK goes up a page, and it has none: ui_mode.h's one rule). On an
// upright screen (a phone held so) the cards are rows, one under the other,
// as PORT MANAGER's ports there.
//
// HEADLESS (Andrés, 2026-12-17, EXPERIMENTAL FEATURES only): a last card, an
// empty screen, that hides piccolo's window while the game runs on for remote
// play, as a device's GO HEADLESS (headless.h). Reaching it does nothing;
// ACCEPT, a click or a tap goes. With one view (no layouts to pick) it's the
// only card.
//
// The app fills its state (app_views_view; the DEBUG preview its own, with
// fake screens); screen_manager_window_draw draws it and records the answer;
// the app acts on it (app_views_apply).

#include <cstdint>

#include "bottom_sheet.h"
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
    bool                layouts = true;         // the layouts' cards (two views or more)
    bool                headless = false;       // the HEADLESS card (EXPERIMENTAL FEATURES)
    uint64_t            now_ms = 0;             // (the sheet slides up)
};

struct ScreenManagerWindowAction
{
    bool             focused = false;   // a tile has the focus: `mode` is its layout (applied live)
    ScreenLayoutMode mode = ScreenLayoutMode::automatic;
    bool             close = false;     // ACCEPT on a tile, or the X
    bool             headless = false;  // ACCEPT on HEADLESS (with close)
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
    // CONNECTING over a view (a link console beaming to a device away), on
    // its tracking bar: its middle at caption_y (0..1 of the view's height).
    char       caption[24] = {};
    float      caption_y[SCREEN_LAYOUT_MAX_VIEWS] = {};
    float      caption_alpha[SCREEN_LAYOUT_MAX_VIEWS] = {};
};

// Behind every window, over the game.
void screen_labels_draw(const ScreenLabelsView* labels, RetroUiFont* pixel_font, int32_t scale);

// Draws it (at the bottom of the screen, over the game). `sheet` is kept by
// the caller while it's open; `opening`: its first frame (it slides up, the
// focus on the layout in use).
void screen_manager_window_draw(const ScreenManagerWindowState* state, BottomSheet* sheet, RetroUiFont* pixel_font,
                                int32_t scale, bool opening, ScreenManagerWindowAction* action);

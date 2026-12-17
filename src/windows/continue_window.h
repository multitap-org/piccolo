#pragma once

// RECENT GAMES: the desktop's CONTINUE as a window (Andrés, 2026-12-04,
// "Desktop keeps windows"), opened from RECENT > SHOW RECENTS. The phone's
// HOME card and the couch / TV panel draw the same card their own way
// (continue_view.h); this window takes the same words and pictures
// (ContinueViewCard, filled by continue_panel_state).
//
//   +- RECENT GAMES --------------------------------------- X -+
//   | +------------------+  SUPER MARIO WORLD                   |
//   | |  the picture at  |  SNES9X · PLAYED TODAY AT 21:40      |
//   | |  its aspect, in  |  (why it says START, if it does)     |
//   | |  a 4:3 box       |  [ RESUME ] [ RESTART ]              |
//   | +------------------+                                      |
//   | RECENT -------------------------------------- [<] 1/3 [>] |
//   | [tile] [tile] [tile] [tile]                               |
//   |                                                 [CANCEL]  |
//   +-----------------------------------------------------------+
//
// A tile doesn't start its game: it goes into the card (select, then RESUME
// or RESTART), as on the panel. Keys, a gamepad and the mouse move through it
// as through any window. Escape, CANCEL, the X or a game starting close it.
//
// Split like every window: the app fills ContinueWindowState (no GUI),
// continue_window_draw draws it and records what was pressed,
// continue_window_apply keeps what the window itself owns (no GUI).

#include <cstdint>

#include "continue_view.h"
#include "localization.h"

#include "retro_ui_font.h"

// The card's picture box and a tile's picture, in retro pixels: what the
// pictures are scaled for (continue_panel_update).
constexpr float CONTINUE_WINDOW_PICTURE_WIDTH  = 160.0f;
constexpr float CONTINUE_WINDOW_PICTURE_HEIGHT = 120.0f;
constexpr float CONTINUE_WINDOW_TILE_WIDTH     = 84.0f;
constexpr float CONTINUE_WINDOW_TILE_HEIGHT    = 63.0f;

struct ContinueWindow
{
    bool  open = false;
    float hold = 0.0f;   // how much of the first button's hold is done (0..1), last frame
    bool  focus_first = false;   // a tile went to the card: the keys' focus to its first button
};

struct ContinueWindowState
{
    const Localization*     strings = nullptr;
    const ContinueViewCard* card = nullptr;   // the card's words, pictures, buttons and shelf page
};

struct ContinueWindowAction
{
    bool               closed = false;   // its X or CANCEL
    ContinueViewButton pressed = ContinueViewButton::none;
    int32_t            tile_chosen = -1;   // a tile of the page went to the card
    int32_t            page_delta = 0;     // the page arrows: -1 / +1
    float              hold = 0.0f;        // the first button's hold now
};

void continue_window_open(ContinueWindow* window);
void continue_window_close(ContinueWindow* window);

// Draws the window while open.
void continue_window_draw(const ContinueWindow* window, const ContinueWindowState* state, RetroUiFont* pixel_font,
                          int32_t scale, ContinueWindowAction* action);
void continue_window_apply(ContinueWindow* window, const ContinueWindowAction* action);

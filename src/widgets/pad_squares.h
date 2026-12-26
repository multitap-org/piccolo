#pragma once

// The overlay's four squares over the game on a touch screen (Andrés,
// 2026-12-25): a gamepad shows and hides the touch controls, ↻ turns the
// screen (ROTATE, 2026-12-26), the bars show and hide STATISTICS, ☰ opens
// the QUICK MENU (2026-12-18). The same ones as in piccoletto's REMOTE PLAY
// (retroui's stats_hud), but here they are the overlay's: they have the touch
// buttons' look, and EDIT LAYOUT moves the four as one block. They stay
// while the player has the touch controls hidden. A fifth one, an arrow at the end nearer the
// screen's edge, folds the four into it (Andrés, 2026-12-26; hud_squares.h).
//
// Their place is retroui's hud_squares, the same as piccoletto's; the touch pad
// shown or not, they don't move (Andrés, 2026-12-18).
//
// The fingers are the touch gamepad's (TouchFingers: the mouse too, on a desktop).
// pad_squares_place says where, pad_squares_update plays the fingers (no GUI),
// and pad_squares_draw draws them.

#include <cstdint>

#include "hud_squares.h"
#include "pad_layout.h"
#include "retro_ui_font.h"
#include "stats_hud.h"

struct OnscreenPad;

enum class PadSquare
{
    none,
    gamepad,
    rotate,
    statistics,
    menu,
    arrow,   // folds the others and opens them
};
constexpr uint32_t PAD_SQUARE_COUNT = 4;   // without the arrow

struct PadSquares
{
    bool         shown = false;
    PadSquare    held = PadSquare::none;   // a finger is on it
    StatsHudRect row;                      // what shows of it (folded: the arrow), window pixels
    StatsHudRect whole;                    // all of it, retro pixels
    float        screen_width = 0.0f;      // retro pixels
    float        block = 1.0f;             // window pixels per retro pixel
    bool         touch_shown = false;      // the touch controls show (else the gamepad is dimmed)
    bool         statistics_shown = false;
    bool         touch_pressed = false;    // ...they did when the finger went down (it brings back what AUTO hid)
    HudSquaresPlace place;                 // where EDIT LAYOUT left them, their size, folded or not
};

// Every frame, after onscreen_pad_place. `playing`: a game runs with no menu
// up. `phone`: the phone's UI, whose picture keeps the top when upright.
// `in_use`: touch_device_in_use. The same rule on a phone, a desktop and a TV
// (Andrés, 2026-12-26): they show with SHOW on ON, or on AUTO while touch is
// used, never with a gamepad then; their own gamepad hides the touch controls, not them.
void pad_squares_place(PadSquares* squares, const OnscreenPad* pad, bool playing, bool phone, bool in_use, float width, float height);

// Before the pad sees the fingers: the one a finger comes up on, still there.
PadSquare pad_squares_update(PadSquares* squares, OnscreenPad* pad);

// Over the game and the pad, behind every window.
void pad_squares_draw(const PadSquares* squares, const StatsHudSquaresLook* look, RetroUiFont* pixel_font);

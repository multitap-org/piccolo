#pragma once

// The overlay's four squares over the game on a touch screen (Andrés,
// 2026-12-25): a gamepad shows and hides the touch controls, ↻ turns the
// screen (ROTATE, 2026-12-26), the card's lines show and hide STATISTICS, ☰
// opens the QUICK MENU (2026-12-18). The same ones as in piccoletto's REMOTE PLAY (retroui's stats_hud), but here they are
// the overlay's: they have the touch pad's opacities, and EDIT LAYOUT moves
// the four as one block. They stay while the touch pad is hidden.
//
// Until they are moved, they have a row of their own between the picture and
// the touch pad on a phone held upright, sideways the bottom right, over a
// tall picture the top right; moved left until no button of the pad is under
// them. The touch pad shown or not, the place is the same (Andrés, 2026-12-18: they don't move).
//
// The fingers are the touch gamepad's (TouchFingers: the mouse too, on a desktop).
// pad_squares_place says where, pad_squares_update plays the fingers (no GUI),
// and pad_squares_draw draws them.

#include <cstdint>

#include "pad_layout.h"
#include "retro_ui_font.h"
#include "stats_hud.h"

struct OnscreenPad;
struct SettingsFile;

enum class PadSquare
{
    none,
    gamepad,
    rotate,
    statistics,
    menu,
};
constexpr uint32_t PAD_SQUARE_COUNT = 4;

struct PadSquares
{
    bool         shown = false;
    PadSquare    held = PadSquare::none;   // a finger is on it
    StatsHudRect row;                      // window pixels
    float        block = 1.0f;             // window pixels per retro pixel
    bool         touch_shown = false;      // the touch controls show: the gamepad is lit
    bool         statistics_shown = false;
    bool         touch_pressed = false;    // ...they did when the finger went down (it brings back what AUTO hid)
    // Where EDIT LAYOUT left them, 0..1 of the room they can move in: [0] upright, [1] sideways.
    bool         moved[2] = {};
    float        x[2] = {};
    float        y[2] = {};
};

// The room between the picture and the touch pad under it, retro pixels (pad_layouts_place's gap).
float pad_squares_gap(const PadSquares* squares);

// Every frame, after onscreen_pad_place. `playing`: a game runs with no menu
// up. `phone`: the phone's UI, whose picture keeps the top when upright.
void pad_squares_place(PadSquares* squares, const OnscreenPad* pad, bool playing, bool phone, float width, float height);

// Before the pad sees the fingers: the one a finger comes up on, still there.
PadSquare pad_squares_update(PadSquares* squares, OnscreenPad* pad);

// EDIT LAYOUT: moved this much (window pixels), or back to their own place.
void pad_squares_move(PadSquares* squares, float dx, float dy, float width, float height);
void pad_squares_reset(PadSquares* squares, float width, float height);

// With the touch pad's layouts.
void pad_squares_load(PadSquares* squares, const SettingsFile* file);
void pad_squares_save(const PadSquares* squares, SettingsFile* file);

// Over the game and the pad, behind every window.
void pad_squares_draw(const PadSquares* squares, const PadLook* look, RetroUiFont* pixel_font);

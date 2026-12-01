#pragma once

// ROTATE during play, on the phone UI (Andrés, 2026-12-01: "si se rota la
// pantalla mostramos un widget clickeable como los de play/pause"): when the
// device is turned so that it no longer matches the window (held sideways
// while the game shows upright, or the other way), a small ↻ chip shows at
// the top right for a few seconds, like the HUD's state chips. Tapping it
// turns the window (app_window_rotate). It is not a permanent overlay: it
// goes after ROTATE_WIDGET_SHOWN_MS, when the window matches again, or when
// the game leaves GAME mode.
//
// The device's orientation comes from SDL's display orientation events
// (app_input.cpp); where there are none (the desktop) the chip never shows.
//
// Split like every widget: the State functions follow the device and the
// clock (no GUI), rotate_widget_draw draws the chip and says if it was tapped.

#include <cstdint>

#include "retro_ui_font.h"

constexpr uint64_t ROTATE_WIDGET_SHOWN_MS = 4000;   // the chip stays this long...
constexpr uint64_t ROTATE_WIDGET_FADE_MS = 500;     // ...the last part of it fading out

struct RotateWidget
{
    bool     device_known = false;    // an orientation event came
    bool     device_upright = false;  // the device as held, last said
    bool     shown = false;
    uint64_t since_ms = 0;            // when it appeared
};

struct RotateWidgetState
{
    bool  shown = false;
    float alpha = 1.0f;   // fading out at the end
};

// The device turned (`upright`: held in portrait). `window_upright`: the
// window is taller than wide; `playing`: the phone UI in GAME mode. A turn
// that leaves the two different shows the chip.
void rotate_widget_device_turned(RotateWidget* widget, bool upright, bool window_upright, bool playing,
                                 uint64_t now_ms);
// Every frame: the chip goes when its time is up, the window matches the
// device again (turned), or play stopped (a menu, no game).
void rotate_widget_update(RotateWidget* widget, bool window_upright, bool playing, uint64_t now_ms);
// Tapped: it goes (the window turns).
void rotate_widget_hide(RotateWidget* widget);
void rotate_widget_state(RotateWidgetState* state, const RotateWidget* widget, uint64_t now_ms);

// The chip, over the game (and over the touch gamepad). True when tapped.
// `id` unique on the screen (the debug preview draws its own).
bool rotate_widget_draw(const RotateWidgetState* state, RetroUiFont* pixel_font, const char* id);

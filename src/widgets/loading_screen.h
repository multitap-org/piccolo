#pragma once

// PREPARING FILES: the screen while a first start after an install or update
// copies the files piccolo ships out of the APK (layouts, themes, shaders)
// and installs its bundled cores (Andrés, 2026-12-04, on the SHIELD
// Portable: "en esos casos sería bueno mostrar un loading"). retroui's
// loading_view draws it at the touch scale; app_prepare.cpp shows it while
// the copy runs on its own thread, and MENU > DEBUG previews it.
//
// Split like every widget: loading_screen_state fills the words and the bar
// (no GUI), loading_screen_draw draws them.

#include <cstdint>

#include "loading_view.h"
#include "localization.h"

#include "retro_ui_font.h"   // RetroUiFont

// The screen's words and bar: `done` of `total` files copied (total 0: not
// known yet, or the cores being installed: the bar's block slides).
void loading_screen_state(const Localization* strings, int32_t done, int32_t total, uint64_t now_ms,
                          LoadingViewState* state);

// The whole display, at the touch scale for its size.
void loading_screen_draw(const LoadingViewState* state, RetroUiFont* pixel_font);

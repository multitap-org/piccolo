#pragma once

// The button guide's line (ui/button_guide.h), drawn: at the bottom right,
// after the ports' tabs, or as the QUICK MENU panel's last row. Takes no input.

#include <cstdint>

#include "button_guide.h"
#include "localization.h"
#include "retro_ui_font.h"

// Filled by app_ui.cpp.
struct ButtonGuideBarState
{
    bool                shown = false;
    const Localization* strings = nullptr;
    ButtonGuideDriver   driver = ButtonGuideDriver::none;
    ButtonGuideNames    names;
    ButtonGuidePlace    place = ButtonGuidePlace::window;
    float               held = 0.0f;   // BACK held: how much of the hold is done (0..1), 0: not held
};

// From `left` to `right` (retro pixels), right aligned, over everything at
// the screen's bottom. `row`: the QUICK MENU's row is already drawn under it.
void button_guide_bar_draw(const ButtonGuideBarState* state, RetroUiFont* pixel_font, int32_t scale, float left,
                           float right, float screen_height, bool row);

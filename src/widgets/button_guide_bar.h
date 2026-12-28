#pragma once

// The button guide's line (ui/button_guide.h), drawn by retroui's guide bar
// (guide_bar.h, shared with piccoletto): at the bottom right, after the
// ports' tabs, or as the QUICK MENU panel's last row. Takes no input.

#include <cstdint>

#include "button_guide.h"
#include "localization.h"
#include "retro_ui_font.h"

// Filled by app_ui.cpp.
struct ButtonGuideBarState
{
    bool                shown = false;
    bool                strip = false;   // the phone UI's screens end above the line, which has a background of its own
    const Localization* strings = nullptr;
    ButtonGuideDriver   driver = ButtonGuideDriver::none;
    ButtonGuideNames    names;
    ButtonGuidePlace    place = ButtonGuidePlace::window;
    ButtonGuideFacts    facts;
    bool                play = false;    // nothing pressed for a while: PRESS ENTER OR START TO PLAY, in the items' place
    bool                resume = false;  // ...over a game, on the menu bar: PRESS ESC OR HOLD B TO RESUME instead (button_guide_hint)
    char                play_keyboard[BUTTON_GUIDE_NAME_MAX] = {};   // the keyboard's and the gamepad's START ("": not there)
    char                play_gamepad[BUTTON_GUIDE_NAME_MAX] = {};    // (resume: the keyboard's menu key, the gamepad's back)
    float               held = 0.0f;   // BACK held: how much of the hold is done (0..1), 0: not held
    float               remap_held = 0.0f;   // ...REMAP's button held (PORT MANAGER's START), its own ring
    float               link_held = 0.0f;    // ...LINK's button held (PORT MANAGER's Y; the keyboard's SPLIT), its own ring
    float               gui_held = 0.0f;     // ...UP held for GUI (PORT MANAGER), its own ring
    bool                retropad = false;   // the pad has no layout: RetroPad letters, and "(RetroPad layout)" at the end
    char                note[96] = {};      // in the items' place when there are none (MAP CONTROLLER's pad: what to do; REMAP ALL: SKIPPING IN 3)
    float               note_ring = -1.0f;  // a countdown ring before the note (0..1; below 0: none)
};

// From `left` to `right` (retro pixels), right aligned, over everything at
// the screen's bottom. `row`: the QUICK MENU's row is already drawn under it. Nothing shown on
// the phone UI: the strip alone, so nothing moves. Returns where the line starts.
float button_guide_bar_draw(const ButtonGuideBarState* state, RetroUiFont* pixel_font, int32_t scale, float left,
                            float right, float screen_height, bool row);

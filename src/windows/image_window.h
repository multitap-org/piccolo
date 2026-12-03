#pragma once

// IMAGE SETTINGS: a widget over the whole screen, on every platform (Andrés,
// 2026-12-03; piccolo-agents docs/mockups/image-knobs). A TV with the game's
// picture, four knobs under it (brightness, contrast, saturation, hue) and a
// power light; the other image controls in a list beside it (under it on an
// upright phone), with sliders.
//
//   IMAGE SETTINGS            SCOPE [GLOBAL][CORE][GAME] X
//   +-----------------------+  - COLOR PROFILE
//   |  the game's picture   |    PROFILE      [NONE        v]
//   |                       |  - PICTURE CONTROLS
//   |  (o)  (o)  (o)  (o)   |    GAMMA        [----|----]
//   +--------------------[]-+  [HOLD: ORIGINAL] [RESET ALL]
//
// Phones have no TV: the picture in a thin edge (at the top at full width, or at
// the left sideways) and the four knobs' settings first in the list.
//
// Edits go to the scope chosen here (SETTINGS' own). On the picture, what
// the crop cuts off is shaded.

#include <cstdint>

#include "localization.h"
#include "settings.h"
#include "settings_ui.h"

#include "retro_ui_font.h"

// The game picture to show (the core session's texture).
struct ImageWindowSource
{
    uint64_t texture_id   = 0;      // the GUI toolkit's texture id; 0 = no picture
    float    uv_max_x     = 0.0f;   // the used part of the texture
    float    uv_max_y     = 0.0f;
    uint32_t frame_width  = 0;
    uint32_t frame_height = 0;

    // The picture after pass 0, the shown part only (after the crop); 0 =
    // none. Drawn over the kept part when it's the same size.
    uint64_t processed_texture_id = 0;
    uint32_t processed_width      = 0;
    uint32_t processed_height     = 0;

    bool controls_available = false;   // pass 0 runs (librashader loaded): else its rows show a note
};

// What it keeps between frames, from opening to closing.
struct ImageWindow
{
    bool was_open = false;         // it was drawn last frame: the first one takes the focus
    int32_t turning = -1;          // the knob the keys took (-1: none): left and right turn it
    int32_t last_knob = 0;         // where the keys' focus was in each part: left from the list goes back to it
    int32_t focus_knob = -1;       // this knob takes the focus (-1: none)
    bool focus_scope = false;      // the scope chosen takes the focus
    bool focus_buttons = false;    // HOLD: ORIGINAL does
    bool scope_focused = false;    // the focus is on a scope
    bool buttons_focused = false;  // ... on a button under the list
    bool list_first = false;       // ... on the list's first, or last, item
    bool list_last = false;
    float block = 1.0f;            // window pixels per retro pixel
    float value_room = 0.0f;       // a row's control's width beside its name, window pixels
    bool stacked = false;          // every row's name is over its control
    bool list_drawn = false;       // the list's first item was drawn, this frame
    bool knob_focused = false;     // the keys' focus is on a knob
    bool value_taken = false;      // ... or a slider or a field
    bool original = false;         // HOLD: ORIGINAL's button is down
    float reset_hold = 0.0f;       // how much of RESET ALL's hold is done
    bool reset_focused = false;    // the keys' focus is on it
    // From the gamepad (app_input.cpp), before the drawing:
    bool pad_original = false;     // X held
    bool pad_reset = false;        // Y pressed: what has the focus goes back to its start value (this frame)
};

// What the window shows from the rest of piccolo, read only.
struct ImageWindowState
{
    const Settings*     settings   = nullptr;   // the rows read it (settings_ui)
    const Localization* strings    = nullptr;   // UI text (piccolo_text.h)
    SettingLayer        scope      = SettingLayer::global;   // edits go there
    bool                has_core   = false;     // the scopes to choose from
    bool                has_game   = false;
    float               crop[4]    = {};        // top, bottom, left, right as they resolve at `scope`
    bool                color      = true;      // false: the color controls do nothing now, they're grey
    bool                geometry   = true;      // ... the crop
    bool                tv         = true;      // the TV with its knobs (image_window_has_tv)
    ImageWindowSource   source;                 // no picture: texture_id 0
};

// What the user did this frame, applied by image_window_apply.
struct ImageWindowAction
{
    SettingsUiEdit setting;
    bool           reset_all = false;       // RESET ALL was held
    bool           set_scope = false;       // a scope picked
    SettingLayer   scope = SettingLayer::global;   // the one picked, or where reset_all goes
};

// The TV with its knobs, or a thin picture with their sliders first in the list
// (Andrés, 2026-12-03): the TV on consoles, the desktop and big tablets, which
// have at least 600 dp on their short side, as Android's own rule. `short_side`:
// the screen's, pixels; `scale`: SDL's content scale (Android's density).
bool image_window_has_tv(bool phone_ui, bool console, float short_side, float scale);

// Fills *state. `source` may be nullptr (no picture).
void image_window_state(ImageWindowState* state, const Settings* settings, const Localization* strings,
                        SettingLayer scope, bool has_core, bool has_game, const ImageWindowSource* source);

// Not greyed: COLOR (the crop: GEOMETRY) is on.
bool image_window_setting_on(const ImageWindowState* state, const char* key);

// Draws it while *open; its X clears it. With no picture (texture_id 0) the
// controls still work. What the user changes goes to *action.
void image_window_draw(bool* open, ImageWindow* window, const ImageWindowState* state, RetroUiFont* pixel_font,
                       int32_t scale, ImageWindowAction* action);

// Back inside it: the keys let go of what they took. False: nothing to let go of.
bool image_window_takes_back(const ImageWindow* window);
void image_window_back(ImageWindow* window);

// Applies the edits. True when a setting changed. (The scope is the caller's.)
bool image_window_apply(const ImageWindowAction* action, Settings* settings);

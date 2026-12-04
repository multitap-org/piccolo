#pragma once

// IMAGE SETTINGS (Andrés, 2026-12-03; piccolo-agents docs/mockups/image-mobile).
//
// Full screen on every platform: the game itself moves aside (image_window_game_area)
// and the list has the rest: the right side, or on an upright screen under the game.
//
//   +------------------+  IMAGE SETTINGS              X
//   |                  |  SCOPE [GLOBAL][CORE][GAME]
//   |     the game     |    BRIGHTNESS   [----|----]
//   |                  |  - COLOR PROFILE
//   |                  |    PROFILE      [NONE    v]
//   +------------------+  [HOLD: ORIGINAL] [RESET ALL]
//
// Edits go to the scope chosen here (SETTINGS' own).

#include <cstdint>

#include "localization.h"
#include "settings.h"
#include "settings_ui.h"

#include "retro_ui_font.h"

// What it keeps between frames, from opening to closing.
struct ImageWindow
{
    bool was_open = false;         // it was drawn last frame: the first one takes the focus
    bool focus_scope = false;      // the scope chosen takes the focus
    bool focus_buttons = false;    // HOLD: ORIGINAL does
    bool scope_focused = false;    // the focus is on a scope
    bool buttons_focused = false;  // ... on a button under the list
    bool list_first = false;       // ... on the list's first, or last, item
    bool list_last = false;
    float block = 1.0f;            // window pixels per retro pixel
    float panel_left = 0.0f;       // the panel's left edge, window pixels (0: the screen's)
    float value_room = 0.0f;       // a row's control's width beside its name, window pixels
    bool stacked = false;          // every row's name is over its control
    bool list_drawn = false;       // the list's first item was drawn, this frame
    bool value_taken = false;      // the keys took a slider or a field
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
    float               crop[4]    = {};        // top, bottom, left, right as they resolve at `scope` (SETTINGS shows it)
    bool                color      = true;      // false: the color controls do nothing now, they're grey
    bool                geometry   = true;      // ... the crop
    bool                controls_available = false;   // pass 0 runs (librashader loaded): else its rows show a note
    float               game_width = 0.0f;      // the game's room (image_window_game_area), window pixels;
    float               game_height = 0.0f;     // 0: no game, the list has the whole screen
};

// What the user did this frame, applied by image_window_apply.
struct ImageWindowAction
{
    SettingsUiEdit setting;
    bool           reset_all = false;       // RESET ALL was held
    bool           set_scope = false;       // a scope picked
    SettingLayer   scope = SettingLayer::global;   // the one picked, or where reset_all goes
};

// The game's room while it's open, from the top left of a screen
// that size (less the button guide): its left side, on an upright one its top.
// The panel may cover a bit of it, so that no control is cut.
void image_window_game_area(float screen_width, float screen_height, float game_aspect, float* width, float* height);

// Fills *state (not what the caller places: game_width, game_height, controls_available).
void image_window_state(ImageWindowState* state, const Settings* settings, const Localization* strings,
                        SettingLayer scope, bool has_core, bool has_game);

// Not greyed: COLOR (the crop: GEOMETRY) is on.
bool image_window_setting_on(const ImageWindowState* state, const char* key);

// Draws it while *open; its X clears it. What the user changes goes to *action.
void image_window_draw(bool* open, ImageWindow* window, const ImageWindowState* state, RetroUiFont* pixel_font,
                       int32_t scale, ImageWindowAction* action);

// Back inside it: the keys let go of what they took. False: nothing to let go of.
bool image_window_takes_back(const ImageWindow* window);
void image_window_back();

// Applies the edits. True when a setting changed. (The scope is the caller's.)
bool image_window_apply(const ImageWindowAction* action, Settings* settings);

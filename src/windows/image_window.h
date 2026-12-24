#pragma once

// PICTURE SETTINGS (Andrés, 2026-12-03; piccolo-agents docs/mockups/image-mobile).
//
// QUICK MENU > PICTURE > ADVANCED opens it. Its rows; everything around them is
// adjust_panel.h's. Edits go to the app's one SCOPE.

#include <cstdint>

#include "adjust_panel.h"
#include "localization.h"
#include "settings.h"
#include "settings_ui.h"

#include "retro_ui_font.h"

// What it keeps between frames.
struct ImageWindow
{
    bool        open = false;
    AdjustPanel panel;
};

// What the window shows from the rest of piccolo, read only.
struct ImageWindowState
{
    const Settings*     settings   = nullptr;   // the rows read it (settings_ui)
    const Localization* strings    = nullptr;   // UI text (piccolo_text.h)
    SettingLayer        scope      = SettingLayer::global;   // edits go there
    bool                has_core   = false;     // the scopes to choose from
    bool                has_game   = false;
    bool                has_folder = false;
    bool                color      = true;      // false: the color controls do nothing now, they're grey
    bool                geometry   = true;      // ... the crop
    bool                controls_available = false;   // pass 0 runs (librashader loaded): else its rows show a note
    float               game_width = 0.0f;      // the game's room (AdjustPanelState), window pixels
    float               game_height = 0.0f;
};

// What the user did this frame, applied by image_window_apply.
struct ImageWindowAction
{
    SettingsUiEdit    setting;
    AdjustPanelAction panel;   // (its scope is the caller's)
};

// Fills *state (not what the caller places: has_folder, game_width, game_height, controls_available).
void image_window_state(ImageWindowState* state, const Settings* settings, const Localization* strings,
                        SettingLayer scope, bool has_core, bool has_game);

// Not greyed: COLOR (the crop: GEOMETRY) is on.
bool image_window_setting_on(const ImageWindowState* state, const char* key);

// Draws it while open; its X closes it. What the user changes goes to *action.
void image_window_draw(ImageWindow* window, const ImageWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                       ImageWindowAction* action);

// Applies the edits. True when a setting changed.
bool image_window_apply(const ImageWindowAction* action, Settings* settings);

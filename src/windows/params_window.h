#pragma once

// PARAMETERS: the chosen shader's own controls, a slider each, beside the game
// (adjust_panel.h, as PICTURE SETTINGS; Andrés, 2026-12-03). QUICK MENU > PICTURE
// opens it. The values are kept per shader and by SCOPE (shader_params.h).

#include <string>
#include <vector>

#include "adjust_panel.h"
#include "localization.h"
#include "settings.h"
#include "shader_param.h"

#include "retro_ui_font.h"

struct ParamsWindow
{
    bool        open = false;
    AdjustPanel panel;
    // The values at SCOPE, read again after a change of them.
    std::vector<float> values;
    std::vector<bool>  here;             // set at SCOPE itself
    std::vector<uint8_t> layers;         // its override boxes: bit 0 core, 1 folder, 2 game hold a value
    uint32_t     revision = 0;           // the settings, the scope and the shader they were read from
    SettingLayer scope = SettingLayer::global;
    std::string  shader;
};

// What it shows, read only.
struct ParamsWindowState
{
    const Localization*             strings = nullptr;
    const std::vector<ShaderParam>* params = nullptr;   // the shader's own (nullptr: none)
    const std::string*              shader = nullptr;   // whose
    SettingLayer                    scope = SettingLayer::global;
    bool                            has_core = false;   // the scopes to choose from
    bool                            has_folder = false;
    bool                            has_game = false;
    float                           game_width = 0.0f;   // the game's room (AdjustPanelState)
    float                           game_height = 0.0f;
};

struct ParamsWindowAction
{
    AdjustPanelAction panel;
    bool   set = false;     // `param` to `value`
    bool   reset = false;   // ... or back (off SCOPE: the wider one's applies)
    bool   reset_all = false;   // RESET ALL: every parameter back (off SCOPE)
    bool   clear = false;       // `param`'s override box clicked: off that layer
    SettingLayer clear_layer = SettingLayer::core;
    size_t param = 0;
    float  value = 0.0f;
};

// Each frame, before drawing: reads the values. A shader with none closes it.
void params_window_update(ParamsWindow* window, const ParamsWindowState* state, const Settings* settings);
void params_window_draw(ParamsWindow* window, const ParamsWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                        ParamsWindowAction* action);
// Applies the edits at state->scope. True when a value changed. (The scope is the caller's.)
bool params_window_apply(const ParamsWindowAction* action, const ParamsWindowState* state, Settings* settings);

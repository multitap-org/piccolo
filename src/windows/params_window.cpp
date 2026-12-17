// PARAMETERS (params_window.h).

#include "params_window.h"

#include <cstdio>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"   // SETTINGS_UI_RESET_HOLD_SECONDS
#include "shader_params.h"

void params_window_update(ParamsWindow* window, const ParamsWindowState* state, const Settings* settings)
{
    if (!window->open || state->params == nullptr || state->shader == nullptr)
    {
        *window = ParamsWindow{};
        return;
    }
    const std::vector<ShaderParam>* params = state->params;
    if (window->values.size() == params->size() && window->revision == settings->revision && window->scope == state->scope &&
        window->shader == *state->shader)
    {
        return;
    }
    window->values.clear();
    window->here.clear();
    window->layers.clear();
    for (size_t i = 0; i < params->size(); i++)
    {
        window->values.push_back(shader_params_value(settings, state->scope, *state->shader, &(*params)[i]));
        window->here.push_back(shader_params_set_here(settings, state->scope, *state->shader, &(*params)[i]));
        static const SettingLayer LAYERS[3] = {SettingLayer::core, SettingLayer::folder, SettingLayer::game};
        uint8_t bits = 0;
        for (int l = 0; l < 3; l++)
        {
            if (shader_params_set_here(settings, LAYERS[l], *state->shader, &(*params)[i]))
            {
                bits = static_cast<uint8_t>(bits | (1u << l));
            }
        }
        window->layers.push_back(bits);
    }
    window->revision = settings->revision;
    window->scope = state->scope;
    window->shader = *state->shader;
}

static void draw_param(ParamsWindow* window, const ParamsWindowState* state, size_t i, ParamsWindowAction* action)
{
    const ShaderParam* param = &(*state->params)[i];
    const char* name = param->description.c_str();
    float name_width = retro_ui_text_width(name);
    char id[32];
    std::snprintf(id, sizeof(id), "param%u", static_cast<unsigned>(i));
    RetroUiRow row;
    row.id = id;
    row.label = name;
    row.label_width = window->panel.label_width;
    // The C F G boxes, as every setting's row (Andrés, 2026-12-17).
    SettingRowState layers = {};
    layers.overridable = true;
    for (int l = 0; l < 3; l++)
    {
        layers.layer_set[l] = (window->layers[i] & (1u << l)) != 0;
    }
    settings_ui_marker_boxes(state->strings, &layers, &row);
    if (!retro_ui_console())
    {
        row.end_button = piccolo_text(state->strings, Str::reset);
        row.end_button_hidden = !window->here[i];
    }
    bool over = adjust_panel_row_begin(&window->panel, name_width, 0.0f);
    if (over && name_width > retro_ui_width_left() - retro_ui_line_height())
    {
        retro_ui_text_wrapped(name);   // (the shader's names may be long)
        row.label = nullptr;
    }
    float value = window->values[i];
    char text[48];
    shader_params_text(param, value, text, sizeof(text));
    retro_ui_row_begin(&row);
    int box = retro_ui_row_box_clicked();
    if (box >= 0)
    {
        action->clear = box;   // a C F G box: off that layer
        action->param = i;
    }
    if (retro_ui_slider_steps("value", &value, param->minimum, param->maximum, param->step, text))
    {
        action->set = true;
        action->param = i;
        action->value = shader_params_round(param, value);
    }
    bool reset = retro_ui_row_end(&row);
    bool focused = retro_ui_row_focused();
    if (reset || (window->panel.pad_reset && focused))
    {
        action->reset = true;
        action->param = i;
    }
    adjust_panel_row_end(&window->panel);
}

void params_window_draw(ParamsWindow* window, const ParamsWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                        ParamsWindowAction* action)
{
    if (!window->open || state->params == nullptr || window->values.size() != state->params->size())
    {
        return;
    }
    retro_ui_push_theme(pixel_font, scale);
    AdjustPanelState frame;
    frame.strings = state->strings;
    frame.id = "shader_params";
    frame.title = piccolo_text(state->strings, Str::quick_menu_params);
    frame.scope = state->scope;
    frame.has_core = state->has_core;
    frame.has_folder = state->has_folder;
    frame.has_game = state->has_game;
    frame.quick_menu = true;  // (opened from QUICK MENU > PICTURE only)
    frame.has_help = false;   // (a shader gives none)
    frame.has_original = true;   // HIDE: the split always shows, held the panel goes away (Andrés, 2026-12-17)
    frame.game_width = state->game_width;
    frame.game_height = state->game_height;
    for (size_t i = 0; i < state->params->size(); i++)
    {
        const ShaderParam* param = &(*state->params)[i];
        float width = retro_ui_text_width(param->description.c_str());
        bool counts = shader_params_usable(param) && width <= ADJUST_PANEL_NAME_MAX * static_cast<float>(scale);
        frame.names_width = counts && width > frame.names_width ? width : frame.names_width;
    }
    frame.names_width += retro_ui_item_spacing();
    adjust_panel_begin(&window->panel, &frame, pixel_font, scale, &action->panel);
    action->reset_all = window->panel.reset_all;
    for (size_t i = 0; action->panel.rows && i < state->params->size(); i++)
    {
        const ShaderParam* param = &(*state->params)[i];
        if (shader_params_usable(param))
        {
            draw_param(window, state, i, action);
        }
        else
        {
            retro_ui_dim_text_wrapped_at(param->description.c_str(), retro_ui_right_edge());   // only a title
        }
    }
    adjust_panel_end(&window->panel, &frame);
    retro_ui_pop_theme();
    if (action->panel.closed)
    {
        *window = ParamsWindow{};
    }
}

bool params_window_apply(const ParamsWindowAction* action, const ParamsWindowState* state, Settings* settings)
{
    if ((!action->set && !action->reset && !action->reset_all && action->clear < 0) || state->params == nullptr)
    {
        return false;
    }
    for (size_t i = 0; i < state->params->size(); i++)
    {
        const ShaderParam* param = &(*state->params)[i];
        if (action->clear >= 0 && action->param == i)
        {
            static const SettingLayer LAYERS[3] = {SettingLayer::core, SettingLayer::folder, SettingLayer::game};
            shader_params_reset(settings, LAYERS[action->clear], *state->shader, param);
        }
        else if (action->reset_all || (action->reset && action->param == i))
        {
            shader_params_reset(settings, state->scope, *state->shader, param);
        }
        else if (action->set && action->param == i)
        {
            shader_params_set(settings, state->scope, *state->shader, param, action->value);
        }
    }
    return true;
}

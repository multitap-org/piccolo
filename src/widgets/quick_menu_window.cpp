// The QUICK MENU's pages the desktop opens from its GAME menu (menus.h; Andrés,
// 2026-12-27: the menu bar's GAME is the desktop's quick menu, and these are
// "ventanas que copian el menú de móvil"): CORE SETTINGS, CONTROLS and PICTURE,
// each a window with that page alone.
//
//   +- PICTURE ---------------------------- X +
//   | SCOPE            [THIS GAME        v ]  |
//   | --- SETTINGS -------------------------- |
//   | FILTER           [SHARP BILINEAR   v ]  |
//   | ...                                     |
//   | [ADVANCED                            ]  |
//   | --- SHADERS --------------------------- |
//   | PRESET           [NONE             v ]  |
//   | [PARAMETERS                          ]  |
//   +-----------------------------------------+
//
// The panel dictates what each page holds (Andrés, 2026-12-15): the same
// items, names and options; the window only changes the form. It fills the
// same QuickMenuAction as the panel and keeps its state in the same QuickMenu;
// what an item does is quick_menu_parts.h's, app_ui.cpp's and
// quick_menu_apply's. The window has the room, so no sublists or lists of
// values: PICTURE shows SETTINGS and SHADERS as parts, a row's values are a
// combo. PRESET also has CHOOSE, for one in a folder that isn't listed.
//
// CANCEL closes it (Escape at once), RESET on a row resets it (PRESET: NONE),
// held it is RESET ALL (PICTURE, CORE SETTINGS), as in the panel.

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "quick_menu_parts.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"
#include "ui_toolkit.h"

// The windows' size, in retro pixels (no bigger than the screen).
constexpr float WINDOW_WIDTH = 420.0f;
constexpr float PAGE_HEIGHT = 280.0f;
constexpr float CONTROLS_HEIGHT = 140.0f;

// --- Pieces -----------------------------------------------------------------

// The last item's help: the help bar's with the keys, its tooltip with the mouse.
static void help(const char* name, const char* text)
{
    retro_ui_item_help(name, text);
}

// Every action is an item, as the panel's (Andrés, 2026-12-16: the panel "se
// ve mucho mejor"): its label at the left, as tall and as far apart as the
// panel's (retro_ui_begin_items around each section).

// An item across `width` (0: the rest of the line), greyed when not `enabled`.
static bool button(const char* label, const char* help_text, bool enabled, float width)
{
    retro_ui_begin_disabled(!enabled);
    bool pressed = retro_ui_item_button(label, width, false);
    retro_ui_end_disabled();
    if (enabled)
    {
        help(label, help_text);
    }
    else
    {
        retro_ui_disabled_item_tooltip(help_text);
    }
    return pressed && enabled;
}

// A row: its label in the column, then its combo.
static void row_label(const char* label, const char* help_text, float label_width)
{
    retro_ui_label(label);
    retro_ui_item_tooltip(help_text);
    retro_ui_same_line_at(label_width);
}

// --- CONTROLS ---------------------------------------------------------------

// Each port's core device: a choice where the core offers more than one,
// else greyed (there's nothing to choose, but what's plugged in shows);
// then PORT MANAGER, as GAME's (the panel's rule, Andrés, 2026-12-16).
static void draw_controls(const QuickMenuState* quick, float label_width, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    const LibretroHost* host = state != nullptr && state->game_loaded ? state->host : nullptr;
    uint32_t ports = host != nullptr ? state->ports : 0;
    ports = host != nullptr && ports > host->input_info.port_count ? host->input_info.port_count : ports;
    for (uint32_t p = 0; p < ports; p++)
    {
        const LibretroPortControllers* types = &host->input_info.ports[p];
        bool choice = types->count >= 2;
        const char* row_help = piccolo_text(strings, choice ? Str::quick_menu_device_help : Str::quick_menu_device_only);
        char label[QUICK_MENU_TEXT_MAX];
        std::snprintf(label, sizeof(label), "%s %u", piccolo_text(strings, Str::quick_menu_device), p + 1);
        retro_ui_begin_disabled(!choice);
        row_label(label, row_help, label_width);
        const char* current = libretro_input_port_name(&host->input_info, p, host->port_devices[p]);
        retro_ui_push_index(p);
        retro_ui_next_width(retro_ui_width_left());
        if (retro_ui_begin_choice("device", current))
        {
            for (uint32_t t = 0; t < types->count; t++)
            {
                if (retro_ui_choice_item(t, types->types[t].description, types->types[t].id == host->port_devices[p]))
                {
                    action->config.press = CoreConfigPress::port_device;
                    action->config.port = p;
                    action->config.device = types->types[t].id;
                }
            }
            retro_ui_end_choice();
        }
        retro_ui_end_disabled();
        if (!choice)
        {
            retro_ui_disabled_item_tooltip(row_help);
        }
        retro_ui_pop_id();
    }
    if (ports == 0)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::quick_menu_controls_none), 0.0f);
    }
    if (quick->ports)
    {
        retro_ui_item_separator();
        if (button(piccolo_text(strings, Str::ports_title), piccolo_text(strings, Str::quick_menu_port_manager_help), true, 0.0f))
        {
            action->press = QuickMenuPress::port_manager;
        }
    }
}

// --- PICTURE ----------------------------------------------------------------

// GEOMETRY SETTINGS or COLOR SETTINGS: ENABLED or DISABLED at the SCOPE,
// RESET at its end while the scope has its own (RESET ALL: every row's).
static void picture_switch(const QuickMenu* menu, const Settings* settings, SettingLayer scope, const Localization* strings,
                           const char* key, Str title, Str help_id, float label_width, QuickMenuAction* action)
{
    SettingRowState row = {};
    if (!settings_view_row(settings, strings, scope, key, &row))
    {
        return;
    }
    RetroUiRow line = {};
    line.id = key;
    settings_ui_marker_boxes(strings, &row, &line);   // as every setting's row
    line.label = piccolo_text(strings, title);
    line.help = piccolo_text(strings, help_id);
    line.label_width = label_width;
    line.end_button = piccolo_text(strings, Str::reset);
    line.end_button_hidden = !row.can_reset;
    line.end_button_help = piccolo_text(strings, Str::reset_help_override);
    retro_ui_row_begin(&line);
    if (retro_ui_begin_choice("value", quick_switch_value(strings, row.checked)))
    {
        for (uint32_t i = 0; i < 2; i++)
        {
            bool enabled = i == 0;
            if (retro_ui_choice_item(i, quick_switch_value(strings, enabled), enabled == row.checked))
            {
                static SettingRowAction change;
                change = SettingRowAction{};
                change.edit = SettingRowEdit::set_bool;
                change.boolean = enabled;
                settings_ui_edit_add(&action->config.setting, scope, key, &change);
            }
        }
        retro_ui_end_choice();
    }
    SettingLayer cleared = SettingLayer::defaults;
    if (settings_ui_box_cleared(&cleared))
    {
        quick_reset_setting(cleared, SettingRowEdit::reset, key, action);   // an override box: off that layer
    }
    bool reset = retro_ui_row_end(&line);
    bool focused = retro_ui_row_focused();
    bool all = menu->reset_held || settings_ui_reset_all();   // RESET ALL: the pad's RESET held, or SCOPE's button
    if ((reset || (menu->reset_row && focused) || all) && row.can_reset)
    {
        quick_reset_setting(scope, SettingRowEdit::reset, key, action);
    }
}

// PRESET: NONE, one from another folder, the presets; RESET at its end (the
// wider scope's applies again); RESET (the UI action) on it: NONE at the scope.
static void draw_preset(QuickMenu* menu, const QuickMenuState* quick, SettingLayer scope, const SettingRowState* preset,
                        float label_width, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    std::string current = preset->value != nullptr ? preset->value : "";
    bool on = !current.empty();
    std::string name = on ? quick_menu_preset_label(current.c_str()) : piccolo_text(strings, Str::shader_preset_none);
    const char* preset_help = quick_preset_help(menu, strings);
    RetroUiRow line = {};
    line.id = "preset";
    settings_ui_marker_boxes(strings, preset, &line);   // as every setting's row (a click clears its layer)
    line.label = piccolo_text(strings, Str::quick_menu_shader_preset);
    line.help = preset_help;
    line.label_width = label_width;
    line.end_button = piccolo_text(strings, Str::reset);
    line.end_button_hidden = !preset->can_reset;
    line.end_button_help = piccolo_text(strings, Str::reset_help_override);
    retro_ui_row_begin(&line);
    SettingLayer cleared = SettingLayer::defaults;
    if (settings_ui_box_cleared(&cleared))
    {
        quick_reset_setting(cleared, SettingRowEdit::reset, PICCOLO_VIDEO_SHADER_PRESET, action);   // off that layer
    }
    if (retro_ui_begin_choice("value", name.c_str()))
    {
        if (retro_ui_choice_item(0, piccolo_text(strings, Str::shader_preset_none), !on))
        {
            quick_set_preset(scope, SettingRowEdit::set_empty, "", action);
        }
        bool listed = !on;
        for (size_t i = 0; i < menu->presets.size(); i++)
        {
            listed = listed || menu->presets[i].path == current;
        }
        if (!listed)
        {
            retro_ui_choice_item(1, name.c_str(), true);   // one from another folder (CHOOSE)
        }
        for (size_t i = 0; i < menu->presets.size(); i++)
        {
            if (retro_ui_choice_item(static_cast<uint32_t>(i) + 2, menu->presets[i].label.c_str(), menu->presets[i].path == current))
            {
                quick_set_preset(scope, SettingRowEdit::set_text, menu->presets[i].path.c_str(), action);
            }
        }
        if (retro_ui_choice_item(static_cast<uint32_t>(menu->presets.size()) + 2, piccolo_text(strings, Str::shader_choose), false))
        {
            action->config.choose_shader = true;   // the shader picker, over this window
        }
        retro_ui_end_choice();
    }
    bool all = menu->reset_held || settings_ui_reset_all();   // RESET ALL
    if ((retro_ui_row_end(&line) || all) && preset->can_reset)
    {
        quick_set_preset(scope, SettingRowEdit::reset, "", action);
    }
    else if (menu->reset_row && retro_ui_row_focused() && on)
    {
        quick_set_preset(scope, SettingRowEdit::set_empty, "", action);   // RESET on PRESET: NONE at the scope (Andrés, 2026-12-04)
    }
}

// PICTURE: SCOPE, then SETTINGS (FILTER, SCALING, GEOMETRY, COLOR, COLOR PROFILE,
// ADVANCED: PICTURE SETTINGS) and SHADERS (PRESET, PARAMETERS).
static void draw_picture_tab(QuickMenu* menu, const QuickMenuState* quick, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    if (state == nullptr || state->settings == nullptr)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::shader_unavailable), 0.0f);
        return;
    }
    SettingLayer scope = settings_ui_scope(state->settings, strings, state->scope, true);   // no GLOBAL in the QUICK MENU
    static const char* const KEYS[] = {PICCOLO_VIDEO_FILTER, PICCOLO_VIDEO_SCALING, PICCOLO_IMAGE_COLOR_PROFILE};
    float label_width = settings_ui_label_width_of(state->settings, strings, KEYS, 3);
    float own = retro_ui_label_column_width(retro_ui_text_width(piccolo_text(strings, Str::quick_menu_geometry)));
    label_width = own > label_width ? own : label_width;
    own = retro_ui_label_column_width(retro_ui_text_width(piccolo_text(strings, Str::quick_menu_color)));
    label_width = own > label_width ? own : label_width;
    SettingsUiContext ui = {};
    ui.settings = state->settings;
    ui.edit = &action->config.setting;
    ui.strings = strings;
    ui.scope = scope;
    ui.label_width = label_width;

    // SCREEN LAYOUT (it opens SCREEN MANAGER) and SCREEN GAP: only while the game's views are laid out;
    // right under SCOPE, as on the panel.
    SettingRowState layout = {};
    if (quick->views && settings_view_row(state->settings, strings, scope, PICCOLO_SCREEN_LAYOUT, &layout))
    {
        char shown[96] = {};
        std::snprintf(shown, sizeof(shown), "%s: %s", layout.label,
                      settings_view_enum_label(strings, &layout.descriptor->values[layout.enum_index]));
        if (button(shown, layout.help, true, retro_ui_width_left()))
        {
            action->press = QuickMenuPress::screen_manager;
        }
    }
    if (quick->views_apart)
    {
        settings_ui_row(&ui, PICCOLO_SCREEN_GAP, nullptr);
    }
    retro_ui_spacing();
    retro_ui_separator_text(piccolo_text(strings, Str::quick_menu_picture_settings));
    settings_ui_row(&ui, PICCOLO_VIDEO_FILTER, nullptr);
    settings_ui_row(&ui, PICCOLO_VIDEO_SCALING, nullptr);
    // GEOMETRY and COLOR SETTINGS, and COLOR PROFILE, here too (Andrés, 2026-12-17): the same
    // settings as in PICTURE SETTINGS, where they stay; the profile greyed while COLOR is off.
    picture_switch(menu, state->settings, scope, strings, PICCOLO_VIDEO_GEOMETRY, Str::quick_menu_geometry, Str::quick_menu_geometry_help,
                   label_width, action);
    picture_switch(menu, state->settings, scope, strings, PICCOLO_IMAGE_COLOR, Str::quick_menu_color, Str::quick_menu_color_help,
                   label_width, action);
    SettingRowState color = {};
    bool color_on = settings_view_row(state->settings, strings, scope, PICCOLO_IMAGE_COLOR, &color) && color.checked;
    retro_ui_begin_disabled(!color_on);
    settings_ui_row(&ui, PICCOLO_IMAGE_COLOR_PROFILE, nullptr);
    retro_ui_end_disabled();
    if (button(piccolo_text(strings, Str::quick_menu_advanced), piccolo_text(strings, Str::quick_menu_image_settings_help), true,
               retro_ui_width_left()))
    {
        action->press = QuickMenuPress::image_settings;
    }

    retro_ui_spacing();
    retro_ui_separator_text(piccolo_text(strings, Str::quick_menu_shaders));
    if (!state->shaders_available)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::shader_unavailable), 0.0f);
    }
    SettingRowState preset = {};
    if (settings_view_row(state->settings, strings, scope, PICCOLO_VIDEO_SHADER_PRESET, &preset))
    {
        draw_preset(menu, quick, scope, &preset, label_width, action);
    }
    bool params = quick->params != nullptr;
    if (button(piccolo_text(strings, Str::quick_menu_params),
               piccolo_text(strings, params ? Str::quick_menu_params_help : Str::quick_menu_params_none), params,
               retro_ui_width_left()))
    {
        action->press = QuickMenuPress::shader_params;
    }
}

// --- CORE OPTIONS -----------------------------------------------------------

static void draw_options(CoreOptionsUi* options_ui, const QuickMenuState* quick, float block,
                         QuickMenuAction* action)
{
    const CoreOptionsUiState* state = quick->config != nullptr ? &quick->config->options : nullptr;
    if (state == nullptr || options_ui == nullptr || state->options == nullptr || state->options->options.empty())
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(quick->strings, Str::core_options_none), 0.0f);
        return;
    }
    // SAVE TO / SECTION; the options size their own column (as CORE CONFIGURATION's).
    core_options_ui_draw_running(options_ui, state, 80.0f * block, &action->config.options);
}

// --- The window -------------------------------------------------------------

// How tall a page's contents are, in retro pixels (what doesn't fit scrolls).
static float page_height(QuickMenuPage page)
{
    return page == QuickMenuPage::controls ? CONTROLS_HEIGHT : PAGE_HEIGHT;
}

static void draw_page(QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* state, float block, QuickMenuAction* action)
{
    if (menu->page == QuickMenuPage::options)
    {
        draw_options(options_ui, state, block, action);   // (its rows' own spacing, as SETTINGS')
        return;
    }
    retro_ui_begin_items();   // the panel's spacing
    if (menu->page == QuickMenuPage::controls)
    {
        draw_controls(state, 80.0f * block, action);
    }
    else
    {
        draw_picture_tab(menu, state, action);
    }
    retro_ui_end_items();
}

void quick_menu_window_draw(QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* state, RetroUiFont* pixel_font,
                            int32_t scale, QuickMenuAction* action)
{
    *action = QuickMenuAction();   // not "= {}": GCC 13 finds no conversion from the empty list
    menu->text_count = 0;
    if (!menu->open)
    {
        return;
    }
    // No sublists or lists of values here (the window shows them in place).
    menu->sub = QuickMenuSub::none;
    menu->picker = QuickMenuPicker::none;
    menu->opening = false;
    menu->page_changed = false;
    menu->covered = false;
    menu->preset_focused = false;
    menu->panel_left = 0.0f;

    float block = static_cast<float>(scale > 0 ? scale : 1);
    retro_ui_push_theme(pixel_font, scale);
    char id[32];   // each page is a window of its own
    std::snprintf(id, sizeof(id), "quick_menu_page%u", static_cast<uint32_t>(menu->page));
    RetroUiWindow frame = {};
    frame.id = id;
    frame.title = piccolo_text(state->strings, quick_tab_info(menu->page).name);
    settings_ui_window_size(block, WINDOW_WIDTH, page_height(menu->page), &frame.width, &frame.height);
    frame.centered_on_open = true;
    frame.focus_on_open = true;
    frame.scrolls = false;   // its contents do, under the title
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        if (closed)
        {
            action->closed = true;
        }
        retro_ui_begin_scroll_area("content", 0.0f, 0.0f);
        draw_page(menu, options_ui, state, block, action);
        retro_ui_end_scroll_area();
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

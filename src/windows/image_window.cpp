// PICTURE SETTINGS (image_window.h): its rows, which are SETTINGS', in adjust_panel's frame.

#include "image_window.h"

#include <cstring>

#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"

static const char* const CROP_KEYS[] = {PICCOLO_VIDEO_CROP_TOP, PICCOLO_VIDEO_CROP_BOTTOM, PICCOLO_VIDEO_CROP_LEFT,
                                        PICCOLO_VIDEO_CROP_RIGHT};
constexpr int32_t CROP_KEY_COUNT = 4;

// First in the list, with no section of their own.
static const char* const FIRST_KEYS[] = {PICCOLO_IMAGE_BRIGHTNESS, PICCOLO_IMAGE_CONTRAST, PICCOLO_IMAGE_SATURATION, PICCOLO_IMAGE_HUE};
constexpr int32_t FIRST_COUNT = 4;

static bool is_first(const char* key)
{
    for (int32_t i = 0; i < FIRST_COUNT; i++)
    {
        if (std::strcmp(FIRST_KEYS[i], key) == 0)
        {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Drawing

// On a console: a name that would leave its control too little goes over it.
static bool name_too_long(const ImageWindowState* state, const char* key, float block)
{
    SettingRowState setting = {};
    if (!retro_ui_console() || !settings_view_row(state->settings, state->strings, state->scope, key, &setting))
    {
        return false;
    }
    return retro_ui_text_width(setting.label) > ADJUST_PANEL_NAME_MAX * block;
}

// A list of values' width with its longest one, window pixels (0: not a list).
static float value_width(const ImageWindowState* state, const char* key)
{
    SettingRowState setting = {};
    if (!settings_view_row(state->settings, state->strings, state->scope, key, &setting) ||
        setting.descriptor->type != SettingType::enumeration)
    {
        return 0.0f;
    }
    float widest = 0.0f;
    for (uint32_t i = 0; i < setting.descriptor->value_count; i++)
    {
        float width = retro_ui_text_width(settings_view_enum_label(state->strings, &setting.descriptor->values[i]));
        widest = width > widest ? width : widest;
    }
    // The list's arrow, and what a button has around its text.
    float around = retro_ui_line_height() + retro_ui_button_width("");
    return widest + around;
}

// One of the rows; RESET puts it back when it has the focus.
static void draw_row(AdjustPanel* panel, const ImageWindowState* state, const SettingsUiContext* rows, const char* key)
{
    bool on = image_window_setting_on(state, key);
    SettingRowState setting = {};
    settings_view_row(state->settings, state->strings, state->scope, key, &setting);
    if (!on)
    {
        retro_ui_begin_disabled(true);
    }
    adjust_panel_row_begin(panel, retro_ui_text_width(setting.label), value_width(state, key));
    settings_ui_row(rows, key, nullptr);
    adjust_panel_row_end(panel);
    if (!on)
    {
        retro_ui_end_disabled();
    }
    if (on && setting.can_reset && panel->pad_reset && retro_ui_row_focused())
    {
        SettingRowAction action = {};
        action.edit = SettingRowEdit::reset;
        settings_ui_add_edit(rows, key, &action);
    }
}

// COLOR SETTINGS or GEOMETRY SETTINGS: never greyed (it's what turns the others
// on), the same setting as PICTURE's (Andrés, 2026-12-17).
static void draw_switch_row(AdjustPanel* panel, const ImageWindowState* state, const SettingsUiContext* rows, const char* key)
{
    SettingRowState setting = {};
    if (!settings_view_row(state->settings, state->strings, state->scope, key, &setting))
    {
        return;
    }
    adjust_panel_row_begin(panel, retro_ui_text_width(setting.label), 0.0f);
    settings_ui_row(rows, key, nullptr);
    adjust_panel_row_end(panel);
    if (setting.can_reset && panel->pad_reset && retro_ui_row_focused())
    {
        SettingRowAction action = {};
        action.edit = SettingRowEdit::reset;
        settings_ui_add_edit(rows, key, &action);
    }
}

// Every setting of the page. Returns how many.
constexpr uint32_t KEYS_MAX = CROP_KEY_COUNT + 4 + PICCOLO_PASS0_CONTROL_COUNT;

static uint32_t page_keys(const char* keys[KEYS_MAX])
{
    uint32_t count = 0;
    keys[count++] = PICCOLO_IMAGE_COLOR;
    keys[count++] = PICCOLO_VIDEO_GEOMETRY;
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        keys[count++] = CROP_KEYS[i];
    }
    keys[count++] = PICCOLO_IMAGE_COLOR_PROFILE;
    keys[count++] = PICCOLO_IMAGE_PROFILE_STRENGTH;
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        keys[count++] = PICCOLO_PASS0_CONTROLS[i].key;
    }
    return count;
}

// RESET ALL: those of the folded sections and the greyed ones too.
static void reset_every_key(const ImageWindowState* state, const SettingsUiContext* rows)
{
    const char* keys[KEYS_MAX] = {};
    uint32_t count = page_keys(keys);
    for (uint32_t i = 0; i < count; i++)
    {
        SettingRowState setting = {};
        if (settings_view_row(state->settings, state->strings, state->scope, keys[i], &setting) && setting.can_reset)
        {
            settings_ui_edit_reset(rows->edit, state->scope, keys[i]);
        }
    }
}

// Each group a section that folds.
static void draw_rows(AdjustPanel* panel, const ImageWindowState* state, const SettingsUiContext* rows)
{
    const Localization* strings = state->strings;
    if (panel->reset_all)
    {
        reset_every_key(state, rows);
    }
    draw_switch_row(panel, state, rows, PICCOLO_IMAGE_COLOR);
    draw_switch_row(panel, state, rows, PICCOLO_VIDEO_GEOMETRY);
    for (int32_t i = 0; i < FIRST_COUNT; i++)
    {
        draw_row(panel, state, rows, FIRST_KEYS[i]);
    }
    if (adjust_panel_section(panel, "profile", piccolo_text(strings, Str::image_section_profile)))
    {
        if (!state->controls_available)
        {
            // Without librashader there's no pass 0: the values (here and
            // PICTURE CONTROLS') are kept, not used.
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::image_controls_unavailable), retro_ui_right_edge());
        }
        draw_row(panel, state, rows, PICCOLO_IMAGE_COLOR_PROFILE);
        draw_row(panel, state, rows, PICCOLO_IMAGE_PROFILE_STRENGTH);
    }
    if (adjust_panel_section(panel, "controls", piccolo_text(strings, Str::image_section_controls)))
    {
        for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
        {
            if (!is_first(PICCOLO_PASS0_CONTROLS[i].key))
            {
                draw_row(panel, state, rows, PICCOLO_PASS0_CONTROLS[i].key);
            }
        }
    }
    if (adjust_panel_section(panel, "crop", piccolo_text(strings, Str::image_section_crop)))
    {
        for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
        {
            draw_row(panel, state, rows, CROP_KEYS[i]);
        }
    }
}

// The width of the rows' names (on a console, of those that keep one line).
static float names_width(const ImageWindowState* state, float block)
{
    const char* keys[KEYS_MAX] = {};
    uint32_t count = page_keys(keys);
    uint32_t kept = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        if (!name_too_long(state, keys[i], block))
        {
            keys[kept] = keys[i];
            kept++;
        }
    }
    count = kept;
    return settings_ui_label_width_of(state->settings, state->strings, keys, count);
}

void image_window_draw(ImageWindow* window, const ImageWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                       ImageWindowAction* action)
{
    if (!window->open)
    {
        window->panel = AdjustPanel{};
        return;
    }
    retro_ui_push_theme(pixel_font, scale);
    AdjustPanelState frame;
    frame.strings = state->strings;
    frame.id = "image_settings";
    frame.title = piccolo_text(state->strings, Str::image_title);
    frame.scope = state->scope;
    frame.has_core = state->has_core;
    frame.has_folder = state->has_folder;
    frame.has_game = state->has_game;
    frame.quick_menu = true;   // (opened from QUICK MENU > PICTURE only: no GLOBAL)
    frame.has_preview = true;
    frame.game_width = state->game_width;
    frame.game_height = state->game_height;
    frame.names_width = names_width(state, static_cast<float>(scale));
    frame.values_width = value_width(state, PICCOLO_IMAGE_COLOR_PROFILE);
    SettingsUiContext rows = {};
    rows.settings = state->settings;
    rows.strings = state->strings;
    rows.scope = state->scope;
    rows.edit = &action->setting;
    rows.label_width = frame.names_width;
    rows.no_reset = retro_ui_console();
    adjust_panel_begin(&window->panel, &frame, pixel_font, scale, &action->panel);
    if (action->panel.rows)
    {
        draw_rows(&window->panel, state, &rows);
    }
    adjust_panel_end(&window->panel, &frame);
    retro_ui_pop_theme();
    if (action->panel.closed)
    {
        window->open = false;
        window->panel = AdjustPanel{};
    }
}

// ---------------------------------------------------------------------------
// Apply

bool image_window_apply(const ImageWindowAction* action, Settings* settings)
{
    SettingsUiEdit edit = action->setting;
    return settings_ui_apply_edit(settings, &edit);
}

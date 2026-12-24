// Settings rows drawn with retroui's controls (settings_ui.h). What a row
// shows comes from settings_view (no GUI); this file picks the control for
// each type and hands back what the user did. No toolkit calls here: the
// layout, IDs and greying out are retroui's (retro_ui_controls.h).

#include "settings_ui.h"

#include "imgui.h"


#include <cstdio>
#include <unordered_map>
#include <cstring>
#include <string>

#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_RESET
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_view.h"
#include "ui_toolkit.h"

const char* settings_ui_scope_name(const Localization* strings, SettingLayer scope)
{
    switch (scope)
    {
    case SettingLayer::defaults:
    case SettingLayer::global:
        return piccolo_text(strings, Str::scope_global);
    case SettingLayer::core:
        return piccolo_text(strings, Str::scope_core);
    case SettingLayer::folder:
        return piccolo_text(strings, Str::scope_folder);
    case SettingLayer::game:
        return piccolo_text(strings, Str::scope_game);
    }
    return piccolo_text(strings, Str::scope_global);
}

bool settings_ui_pages()
{
    return retro_ui_page_mode() || retro_ui_console();
}

bool settings_ui_begin_pages()
{
    bool was = retro_ui_page_mode();
    retro_ui_set_page_mode(settings_ui_pages());
    return was;
}

void settings_ui_end_pages(bool was)
{
    retro_ui_set_page_mode(was);
}

void settings_ui_window_size(float block, float base_width, float base_height, float* width, float* height)
{
    int32_t scale = static_cast<int32_t>(block);
    *width = ui_toolkit_window_width(base_width, scale);
    *height = ui_toolkit_window_height(base_height, scale);
}

float settings_ui_label_width(const Settings* settings, const Localization* strings)
{
    float widest = 0.0f;
    for (uint32_t i = 0; i < settings->descriptor_count; i++)
    {
        const SettingDescriptor* descriptor = &settings->descriptors[i];
        if (descriptor->type == SettingType::boolean || descriptor->label == SETTING_NO_TEXT)
        {
            continue;
        }
        float width = retro_ui_text_width(piccolo_text_id(strings, descriptor->label));
        widest = width > widest ? width : widest;
    }
    return retro_ui_label_column_width(widest);
}

float settings_ui_label_width_of(const Settings* settings, const Localization* strings, const char* const* keys,
                                 uint32_t key_count)
{
    float widest = 0.0f;
    for (uint32_t i = 0; i < settings->descriptor_count; i++)
    {
        const SettingDescriptor* descriptor = &settings->descriptors[i];
        if (descriptor->type == SettingType::boolean || descriptor->label == SETTING_NO_TEXT)
        {
            continue;
        }
        bool listed = false;
        for (uint32_t k = 0; k < key_count && !listed; k++)
        {
            listed = std::strcmp(descriptor->key, keys[k]) == 0;
        }
        if (!listed)
        {
            continue;
        }
        float width = retro_ui_text_width(piccolo_text_id(strings, descriptor->label));
        widest = width > widest ? width : widest;
    }
    return retro_ui_label_column_width(widest);
}

float settings_ui_value_column(const SettingsUiContext* context)
{
    return context->label_width + retro_ui_marker_column_width();
}

void settings_ui_to_value_column(const SettingsUiContext* context)
{
    if (!retro_ui_page_upright())
    {
        retro_ui_set_cursor_x(retro_ui_cursor_x() + settings_ui_value_column(context));
    }
}

// RESET this frame (settings_ui_set_reset): tapped on the focused row, or RESET ALL.
static bool g_reset_row = false;
static bool g_reset_all = false;
// RESET ALL's frame, in a folded section: its rows only reset, nothing drawn.
static bool g_unseen = false;

bool settings_ui_section(const char* id, const char* label, const char* detail, bool open_at_first)
{
    bool open = false;
    if (detail == nullptr || detail[0] == '\0')
    {
        open = retro_ui_section_header(id, label, open_at_first);
    }
    else
    {
        char text[300] = {};
        std::snprintf(text, sizeof(text), "%s: %s", label, detail);
        open = retro_ui_section_header(id, text, open_at_first);
    }
    g_unseen = !open && g_reset_all;
    return open || g_unseen;
}

// RESET (the UI action) on the focused row, or RESET ALL on every row: off the
// scope being edited.
static SettingRowEdit pad_reset(const SettingRowState* state)
{
    if (!state->can_reset || !state->enabled)
    {
        return SettingRowEdit::none;
    }
    return g_reset_all || (g_reset_row && retro_ui_row_focused()) ? SettingRowEdit::reset : SettingRowEdit::none;
}

// A page whose rows no scope overrides keeps SCOPE, greyed at GLOBAL (Andrés,
// 2026-12-17). Known from the page's rows last frame (a page seen first: SCOPE as is).
struct ScopePage
{
    int  frame = -1;
    bool now = false;
    bool last = true;
};
static std::unordered_map<ImGuiID, ScopePage> g_scope_pages;
static ImGuiID g_scope_page = 0;

void settings_ui_note_overridable(bool overridable)
{
    if (!overridable || g_scope_page == 0)
    {
        return;
    }
    ScopePage* page = &g_scope_pages[g_scope_page];
    if (page->frame == ImGui::GetFrameCount())
    {
        page->now = true;
    }
}

void settings_ui_marker_boxes(const Localization* strings, const SettingRowState* state, RetroUiRow* row)
{
    settings_ui_note_overridable(state->overridable);
    row->marker_boxes = state->overridable;
    static const Str HELPS[3] = {Str::marker_core_help, Str::marker_folder_help, Str::marker_game_help};
    for (int i = 0; i < 3; i++)
    {
        row->box_set[i] = state->layer_set[i];
        row->box_help[i] = piccolo_text(strings, HELPS[i]);
    }
}

// ---------------------------------------------------------------------------
// One row: its SettingRowState as a retroui row, the control for its type.
// Nothing here reads or changes the settings: what the user did goes into a
// SettingRowAction, and settings_view_apply applies it.

// The retroui row for a setting: the override boxes, label column, greyed out when
// global-only here, RESET when this scope defines the value. `label`: false
// for a checkbox, which carries its own. `reset_room`: RESET's room is kept
// even while it isn't shown, so the control keeps its width.
static RetroUiRow make_row(const SettingsUiContext* context, const SettingRowState* state, bool label,
                           bool reset_room)
{
    RetroUiRow row = {};
    row.id = state->key;
    settings_ui_marker_boxes(context->strings, state, &row);
    row.marker_column = state->overridable;   // a row no scope overrides: no boxes, at the left (Andrés, 2026-12-17)
    if (label)
    {
        row.label = state->label;
        row.help = state->help;
        // From after the boxes; a row without them has their room in its
        // label column, so that every row's controls line up.
        row.label_width = row.marker_column ? context->label_width : settings_ui_value_column(context);
    }
    row.enabled = state->enabled;
    row.disabled_help = piccolo_text(context->strings, Str::global_only_help);
    // A page's card (retroui, a row as a card): a row with layers has
    // ↺ RESET in its bottom row, greyed while there is nothing to reset; one
    // without them has ↺ at the end of its control's line, only while there
    // is, so that its control has the whole width otherwise.
    bool page = retro_ui_page_mode();
    if (page && !state->overridable)
    {
        reset_room = false;
    }
    if (!context->no_reset && (state->can_reset || reset_room))
    {
        bool glyph = page && !state->overridable;
        row.end_button = glyph ? PIXEL_FONT_UTF8_RESET : piccolo_text(context->strings, Str::reset);
        row.end_button_hidden = !state->can_reset;
        Str help = context->scope == SettingLayer::global ? Str::reset_help_global : Str::reset_help_override;
        row.end_button_help = piccolo_text(context->strings, help);
    }
    return row;
}

// An enum value's label in the current language, or its key ("4:3") when it has none.
static const char* value_label(const SettingsUiContext* context, const SettingDescriptor* descriptor, uint32_t index)
{
    if (context->labels != nullptr && context->labels_key != nullptr && std::strcmp(descriptor->key, context->labels_key) == 0)
    {
        return context->labels[index];   // named now by the program
    }
    const SettingEnumValue* value = &descriptor->values[index];
    return value->label == SETTING_NO_TEXT ? value->key : piccolo_text_id(context->strings, value->label);
}

static void draw_checkbox(const SettingsUiContext* context, const SettingRowState* state, SettingRowAction* action)
{
    bool checked = state->checked;
    // On a page the card's title names it: its switch says ON or OFF.
    const char* value = piccolo_text(context->strings, checked ? Str::switch_on : Str::switch_off);
    if (retro_ui_page_mode() ? retro_ui_switch("value", value, &checked)
                             : retro_ui_check("value", state->label, &checked))
    {
        action->edit = SettingRowEdit::set_bool;
        action->boolean = checked;
    }
    if (state->help != nullptr)
    {
        retro_ui_item_tooltip(state->help);
    }
}

static void draw_enum(const SettingsUiContext* context, const SettingRowState* state, SettingRowAction* action)
{
    const SettingDescriptor* descriptor = state->descriptor;
    const uint32_t* as = context->labels != nullptr && context->labels_key != nullptr &&
                                 std::strcmp(descriptor->key, context->labels_key) == 0
                             ? context->labels_as
                             : nullptr;
    uint32_t shown = as != nullptr ? as[state->enum_index] : state->enum_index;   // the value set, as listed
    // The values listed on each side of the one set: a page's ◀ ▶.
    uint32_t less = shown;
    uint32_t more = shown;
    for (uint32_t i = 0; i < descriptor->value_count; i++)
    {
        bool listed = as == nullptr || as[i] == i;
        less = listed && i < shown ? i : less;
        more = listed && i > shown && more == shown ? i : more;
    }
    retro_ui_next_choice_arrows(less != shown, more != shown);
    bool open = retro_ui_begin_choice("value", value_label(context, descriptor, shown));
    int32_t step = retro_ui_choice_step();
    if (step != 0)
    {
        action->edit = SettingRowEdit::set_enum;
        action->enum_index = step < 0 ? less : more;
    }
    if (!open)
    {
        return;
    }
    for (uint32_t i = 0; i < descriptor->value_count; i++)
    {
        if (as != nullptr && as[i] != i)
        {
            continue;   // the same as another listed
        }
        if (retro_ui_choice_item(i, value_label(context, descriptor, i), i == shown))
        {
            action->edit = SettingRowEdit::set_enum;
            action->enum_index = i;
        }
    }
    retro_ui_end_choice();
}

static void draw_integer(const SettingRowState* state, SettingRowAction* action)
{
    int32_t number = state->integer;
    const char* format = state->descriptor->integer_format;
    bool changed = format != nullptr ? retro_ui_number_field_unit("value", &number, state->descriptor->step, format)
                                     : retro_ui_number_field("value", &number, state->descriptor->step);
    if (changed)
    {
        action->edit = SettingRowEdit::set_integer;
        action->integer = number;
    }
}

static void draw_real(const SettingsUiContext* context, const SettingRowState* state, SettingRowAction* action)
{
    float number = state->real;
    const char* format = state->descriptor->real_format != nullptr ? state->descriptor->real_format : "%.1f%%";
    if (context->real_fields)
    {
        if (retro_ui_real_field("value", &number, static_cast<float>(state->descriptor->min_real),
                                static_cast<float>(state->descriptor->max_real),
                                static_cast<float>(state->descriptor->step_real), format))
        {
            action->edit = SettingRowEdit::set_real;
            action->real = static_cast<double>(number);
        }
        return;
    }
    // The setting's own step: ImGui's keys move by a part of the range, which
    // settings_view_apply would round back to where it was (0.01 of a 0.05 step).
    if (retro_ui_slider_steps("value", &number, static_cast<float>(state->descriptor->min_real),
                              static_cast<float>(state->descriptor->max_real),
                              static_cast<float>(state->descriptor->step_real), format))
    {
        action->edit = SettingRowEdit::set_real;
        action->real = static_cast<double>(number);
    }
}

static void draw_color(const SettingRowState* state, SettingRowAction* action)
{
    uint32_t color = state->color;
    if (retro_ui_color_field("value", &color))
    {
        action->edit = SettingRowEdit::set_color;
        action->color = color;
    }
}

// Empty text: back to the default (settings_view_apply). The descriptor's
// `max`: the most characters typed (DEVICE NAME's NET_DEVICE_NAME_TYPED_MAX).
static void draw_text(const SettingRowState* state, const char* hint, SettingRowAction* action)
{
    uint32_t max_characters = state->descriptor->max > 0 ? static_cast<uint32_t>(state->descriptor->max) : 0;
    if (retro_ui_text_field_max("value", hint, state->value, action->text, sizeof(action->text), max_characters))
    {
        action->edit = SettingRowEdit::set_text;
    }
}

// A note after the control. A greyed out row dims it already: dimmed twice
// it can't be read.
static void draw_note(const SettingRowState* state, const char* note, const char* note_help)
{
    retro_ui_same_line();
    if (state->descriptor->type == SettingType::boolean)
    {
        retro_ui_dim_label("\xC2\xB7", nullptr);   // · between the check box's label and the note
        retro_ui_same_line();
    }
    if (state->enabled)
    {
        retro_ui_dim_label(note, note_help);
    }
    else
    {
        retro_ui_label(note);
    }
}

static void draw_row(const SettingsUiContext* context, const SettingRowState* state, const char* hint, const char* note,
                     const char* note_help, SettingRowAction* action)
{
    bool checkbox = state->descriptor->type == SettingType::boolean;
    // A check box carries its label; a page's switch is under its card's title.
    bool labelled = !checkbox || retro_ui_page_mode();
    RetroUiRow row = make_row(context, state, labelled, true);
    // The note has no focus of its own: with a gamepad its help is the row's.
    std::string help;
    if (labelled && note[0] != '\0' && note_help != nullptr && row.help != nullptr)
    {
        help = std::string(row.help) + " " + note_help;
        row.help = help.c_str();
    }
    // The note (what runs now) after the label, "REWIND MODE · CONTINUOUS",
    // as a check box's "GAME MODE · ACTIVE" (Andrés, 2026-12-20: not on its
    // own after the control). When the label column has no room for both:
    // on its own line under the row.
    bool note_below = false;
    if (note[0] != '\0' && labelled)
    {
        // (A page's card has its title on a line of its own.)
        std::string both = std::string(row.label != nullptr ? row.label : "") + " \xC2\xB7 " + note;
        bool fits = retro_ui_page_mode() || retro_ui_page_upright() || row.label_width <= 0.0f ||
                    retro_ui_text_width(both.c_str()) + retro_ui_item_spacing() <= row.label_width;
        if (fits)
        {
            row.label_note = note;
        }
        else
        {
            note_below = true;
        }
    }
    retro_ui_row_begin(&row);
    switch (state->descriptor->type)
    {
    case SettingType::boolean:
        draw_checkbox(context, state, action);
        break;
    case SettingType::enumeration:
        draw_enum(context, state, action);
        break;
    case SettingType::integer:
        draw_integer(state, action);
        break;
    case SettingType::real:
        draw_real(context, state, action);
        break;
    case SettingType::path:
    case SettingType::text:
        draw_text(state, hint, action);
        break;
    case SettingType::color:
        draw_color(state, action);
        break;
    }
    if (note[0] != '\0' && checkbox && !labelled)
    {
        draw_note(state, note, note_help);
    }
    if (retro_ui_row_end(&row))
    {
        action->edit = SettingRowEdit::reset;
    }
    if (note_below && !settings_ui_unseen())
    {
        retro_ui_dim_label(note, note_help);
    }
    SettingRowEdit pad = pad_reset(state);
    if (pad != SettingRowEdit::none)
    {
        action->edit = pad;
    }
}

// ---------------------------------------------------------------------------
// The rows the windows use: state from settings_view, drawing above, the
// action handed to the window (context->edit), which applies it after
// drawing with settings_ui_apply_edit.

bool settings_ui_unseen()
{
    return g_unseen;
}

void settings_ui_set_reset(bool tap, bool held)
{
    g_reset_row = tap;
    g_reset_all = held;
    g_unseen = false;
}

bool settings_ui_reset_on_row()
{
    return g_reset_row && retro_ui_row_focused();
}

bool settings_ui_reset_all()
{
    return g_reset_all;
}

void settings_ui_edit_reset(SettingsUiEdit* edit, SettingLayer scope, const char* key)
{
    edit->resets.push_back({scope, key});
}

// A row of a folded section on RESET ALL's frame: reset, not drawn. True
// when the row is unseen (the caller draws nothing).
static bool unseen_row(const SettingsUiContext* context, const char* key)
{
    if (!g_unseen)
    {
        return false;
    }
    SettingRowState state = {};
    if (context->edit != nullptr && settings_view_row(context->settings, context->strings, context->scope, key, &state) &&
        state.can_reset && state.enabled)
    {
        settings_ui_edit_reset(context->edit, context->scope, key);
    }
    return true;
}

bool settings_ui_box_cleared(SettingLayer* layer)
{
    static const SettingLayer LAYERS[3] = {SettingLayer::core, SettingLayer::folder, SettingLayer::game};
    int box = retro_ui_row_box_clicked();
    if (box < 0)
    {
        return false;
    }
    *layer = LAYERS[box];
    return true;
}

// Hands a row's action out. True when the user changed something.
static bool finish_row(const SettingsUiContext* context, const char* key, const SettingRowAction* action)
{
    SettingLayer cleared = SettingLayer::defaults;
    if (context->edit != nullptr && settings_ui_box_cleared(&cleared))
    {
        settings_ui_edit_reset(context->edit, cleared, key);   // an override box clicked: off that layer
        return true;
    }
    if (context->edit == nullptr || action->edit == SettingRowEdit::none)
    {
        return false;
    }
    SettingsUiEdit* edit = context->edit;
    if (action->edit == SettingRowEdit::reset)
    {
        settings_ui_edit_reset(edit, context->scope, key);   // RESET ALL resets every row at once
        return true;
    }
    if (edit->count == SETTINGS_UI_EDITS_MAX)
    {
        return true;   // a third change in one frame doesn't happen (SETTINGS_UI_EDITS_MAX); the first ones win
    }
    SettingsUiEditEntry* entry = &edit->entries[edit->count];
    edit->count++;
    entry->scope = context->scope;
    std::snprintf(entry->key, sizeof(entry->key), "%s", key);
    entry->action = *action;
    return true;
}

void settings_ui_add_edit(const SettingsUiContext* context, const char* key, const SettingRowAction* action)
{
    finish_row(context, key, action);
}

bool settings_ui_apply_edit(Settings* settings, SettingsUiEdit* edit)
{
    bool changed = false;
    for (uint32_t i = 0; i < edit->count; i++)
    {
        const SettingsUiEditEntry* entry = &edit->entries[i];
        if (settings_view_apply(settings, entry->scope, entry->key, &entry->action))
        {
            changed = true;
        }
    }
    edit->count = 0;
    SettingRowAction reset;
    reset.edit = SettingRowEdit::reset;
    for (const SettingsUiReset& entry : edit->resets)
    {
        if (settings_view_apply(settings, entry.scope, entry.key.c_str(), &reset))
        {
            changed = true;
        }
    }
    edit->resets.clear();
    return changed;
}

// The row's end: its RESET button, RESET (the UI action) on it, or RESET ALL.
static void end_row(const RetroUiRow* row, const SettingRowState* state, SettingRowAction* action)
{
    if (retro_ui_row_end(row))
    {
        action->edit = SettingRowEdit::reset;
    }
    SettingRowEdit pad = pad_reset(state);
    if (pad != SettingRowEdit::none)
    {
        action->edit = pad;
    }
}

static bool row_with(const SettingsUiContext* context, const char* key, const char* hint, const char* note, const char* note_help)
{
    if (unseen_row(context, key))
    {
        return false;
    }
    SettingRowState state = {};
    if (!settings_view_row(context->settings, context->strings, context->scope, key, &state))
    {
        return false;
    }
    SettingRowAction action = {};
    draw_row(context, &state, hint, note, note_help, &action);
    return finish_row(context, key, &action);
}

bool settings_ui_row_showing(const SettingsUiContext* context, const char* key, int32_t shown)
{
    if (unseen_row(context, key))
    {
        return false;
    }
    SettingRowState state = {};
    if (!settings_view_row(context->settings, context->strings, context->scope, key, &state))
    {
        return false;
    }
    state.integer = shown;
    SettingRowAction action = {};
    draw_row(context, &state, nullptr, "", nullptr, &action);
    if (action.edit == SettingRowEdit::set_integer)
    {
        action.edit = SettingRowEdit::none;   // the number shown isn't the one stored
    }
    return finish_row(context, key, &action);
}

bool settings_ui_row(const SettingsUiContext* context, const char* key, const char* hint)
{
    return row_with(context, key, hint, "", nullptr);
}

bool settings_ui_row_with_note(const SettingsUiContext* context, const char* key, const char* note, const char* note_help)
{
    return row_with(context, key, nullptr, note, note_help);
}

bool settings_ui_folder_row(const SettingsUiContext* context, const char* key, const char* hint)
{
    if (unseen_row(context, key))
    {
        return false;
    }
    SettingRowState state = {};
    if (!settings_view_row(context->settings, context->strings, context->scope, key, &state))
    {
        return false;
    }
    SettingRowAction action = {};
    // The field reaches the right edge; RESET's room only while it shows.
    RetroUiRow row = make_row(context, &state, true, false);
    retro_ui_row_begin(&row);
    bool clicked = retro_ui_picker_field("value", hint, state.value,
                                         piccolo_text(context->strings, Str::game_folder_choose_help)) &&
                   state.enabled;
    end_row(&row, &state, &action);
    finish_row(context, key, &action);
    return clicked;
}

bool settings_ui_path_row_with_button(const SettingsUiContext* context, const char* key, const char* hint,
                                      const char* button, bool* button_clicked)
{
    *button_clicked = false;
    if (unseen_row(context, key))
    {
        return false;
    }
    SettingRowState state = {};
    if (!settings_view_row(context->settings, context->strings, context->scope, key, &state) ||
        state.descriptor->type != SettingType::path || !state.descriptor->overridable)
    {
        return false;   // only for paths every scope can set (no "global only" handling here)
    }
    SettingRowAction action = {};
    RetroUiRow row = make_row(context, &state, true, true);
    retro_ui_row_begin(&row);
    retro_ui_reserve_button(button);
    draw_text(&state, hint, &action);
    *button_clicked = retro_ui_row_button("button", button);
    end_row(&row, &state, &action);
    return finish_row(context, key, &action);
}

bool settings_ui_text_choice_row(const SettingsUiContext* context, const char* key, const char* const* choices,
                                 uint32_t choice_count, const char* empty_label, const char* missing_label)
{
    if (unseen_row(context, key))
    {
        return false;
    }
    SettingRowState state = {};
    if (!settings_view_row(context->settings, context->strings, context->scope, key, &state))
    {
        return false;
    }
    const char* value = state.value;
    bool listed = value[0] == '\0';
    for (uint32_t i = 0; i < choice_count && !listed; i++)
    {
        listed = std::strcmp(choices[i], value) == 0;
    }
    char preview[512] = {};
    if (value[0] == '\0')
    {
        std::snprintf(preview, sizeof(preview), "%s", empty_label);
    }
    else if (listed)
    {
        std::snprintf(preview, sizeof(preview), "%s", value);
    }
    else
    {
        std::snprintf(preview, sizeof(preview), "%s (%s)", value, missing_label);
    }

    SettingRowAction action = {};
    RetroUiRow row = make_row(context, &state, true, true);
    retro_ui_row_begin(&row);
    if (retro_ui_begin_choice("value", preview))
    {
        if (retro_ui_choice_item(0, empty_label, value[0] == '\0'))
        {
            action.edit = SettingRowEdit::reset;   // "" = the default
        }
        for (uint32_t i = 0; i < choice_count; i++)
        {
            if (retro_ui_choice_item(i + 1, choices[i], std::strcmp(choices[i], value) == 0))
            {
                action.edit = SettingRowEdit::set_text;
                std::snprintf(action.text, sizeof(action.text), "%s", choices[i]);
            }
        }
        retro_ui_end_choice();
    }
    end_row(&row, &state, &action);
    return finish_row(context, key, &action);
}

// The SCOPE row's end: RESET ALL, held (Andrés, 2026-12-17): every row of the
// page (the tab shown, its folded sections too) off the scope being edited.
// Its fields go in before retro_ui_row_begin (reset_all_button): the row keeps
// its room then, else SCOPE's list runs under it and takes its clicks.
static void reset_all_button(RetroUiRow* row, const Localization* strings, SettingLayer scope)
{
    row->end_button = piccolo_text(strings, Str::reset_all);
    row->end_button_help = piccolo_text(strings, scope == SettingLayer::global ? Str::reset_all_help_global : Str::reset_all_help_override);
    row->end_button_hold = SETTINGS_UI_RESET_HOLD_SECONDS;
}

static void reset_all_end(RetroUiRow* row)
{
    retro_ui_row_end(row);
    if (retro_ui_row_end_held())
    {
        g_reset_all = true;
    }
}

SettingLayer settings_ui_scope(const Settings* settings, const Localization* strings, SettingLayer* scope, bool quick_menu)
{
    g_unseen = false;   // a new page: no section folded yet
    g_scope_page = ImGui::GetID("scope_page");
    ScopePage* page = &g_scope_pages[g_scope_page];
    int frame = ImGui::GetFrameCount();
    if (page->frame != frame)
    {
        page->last = page->frame == frame - 1 ? page->now : true;
        page->now = false;
        page->frame = frame;
    }
    RetroUiRow row = {};
    row.id = "scope";
    row.marker_column = false;
    row.label = piccolo_text(strings, Str::scope);
    row.help = piccolo_text(strings, Str::scope_help);
    // No game (only GLOBAL there is), or nothing on the page overrides: GLOBAL
    // in the same list, greyed, so that the line looks the same and RESET ALL
    // keeps its place at the end of SCOPE's list (Andrés, 2026-12-20).
    bool no_game = settings->core_section.empty();
    if (no_game || !page->last)
    {
        reset_all_button(&row, strings, SettingLayer::global);
        retro_ui_row_begin(&row);
        retro_ui_begin_disabled(true);
        if (retro_ui_begin_choice("value", settings_ui_scope_name(strings, SettingLayer::global)))
        {
            retro_ui_end_choice();
        }
        retro_ui_end_disabled();
        retro_ui_disabled_item_tooltip(piccolo_text(strings, no_game ? Str::scope_start_game_help : Str::global_only_help));
        reset_all_end(&row);
        return SettingLayer::global;
    }

    SettingLayer layers[SETTINGS_SCOPES] = {};
    uint32_t count = 0;
    uint32_t current = 0;
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        if (settings_view_scope_exists_now(settings, SETTINGS_SCOPE_LAYERS[i]) &&
            settings_view_scope_offered(SETTINGS_SCOPE_LAYERS[i], quick_menu))
        {
            current = SETTINGS_SCOPE_LAYERS[i] == *scope ? count : current;
            layers[count] = SETTINGS_SCOPE_LAYERS[i];
            count++;
        }
    }
    reset_all_button(&row, strings, *scope);
    retro_ui_row_begin(&row);
    if (retro_ui_begin_choice("value", settings_ui_scope_name(strings, layers[current])))
    {
        for (uint32_t i = 0; i < count; i++)
        {
            if (retro_ui_choice_item(i, settings_ui_scope_name(strings, layers[i]), i == current))
            {
                *scope = layers[i];
            }
        }
        retro_ui_end_choice();
    }
    reset_all_end(&row);
    return *scope;
}

SettingsUiContext settings_ui_page_context(const Settings* settings, const Localization* strings, SettingLayer* scope,
                                           SettingsUiEdit* edit)
{
    SettingsUiContext ui = {};
    ui.scope = settings_ui_scope(settings, strings, scope, false);
    ui.settings = settings;
    ui.strings = strings;
    ui.label_width = settings_ui_label_width(settings, strings);
    ui.real_fields = true;
    ui.edit = edit;
    return ui;
}

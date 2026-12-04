// IMAGE SETTINGS (image_window.h): the scopes and the buttons in retroui's touch
// look (retro pixels); the rows are SETTINGS'.

#include "image_window.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "touch_ui.h"
#include "ui_toolkit.h"

// Retro pixels.
constexpr float MARGIN = 6.0f;
constexpr float GAP = 8.0f;             // between the buttons
constexpr float CONSOLE_NAME_MAX = 104.0f;  // a row's name on a console, at most
constexpr float BUTTON = 18.0f;         // the two under the list
constexpr float SCOPE_HEIGHT = 16.0f;
constexpr float SCOPE_PADDING = 4.0f;   // inside each, at its sides
constexpr float HEADER = 24.0f;         // the mobile GUI's title's row
constexpr float CONTROL_MIN_WIDTH = 80.0f;   // a row's slider or list
constexpr float CONSOLE_CONTROL = 54.0f;     // ... on a console
constexpr float SCROLL_BAR_ROOM = 9.0f;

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
// Back inside it

bool image_window_takes_back(const ImageWindow* window)
{
    return window->value_taken;
}

void image_window_back()
{
    ui_toolkit_nav_key(UiNavKey::back, true);   // the toolkit's own: a slider lets go
    ui_toolkit_nav_key(UiNavKey::back, false);
}

// ---------------------------------------------------------------------------
// Drawing

struct Area
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

// On a console: a name that would leave its control too little goes over it.
static bool name_too_long(const ImageWindowState* state, const char* key, float block)
{
    SettingRowState setting = {};
    if (!retro_ui_console() || !settings_view_row(state->settings, state->strings, state->scope, key, &setting))
    {
        return false;
    }
    return retro_ui_text_width(setting.label) > CONSOLE_NAME_MAX * block;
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
        const SettingEnumValue* value = &setting.descriptor->values[i];
        const char* label = value->label == SETTING_NO_TEXT ? value->key : piccolo_text_id(state->strings, value->label);
        float width = retro_ui_text_width(label);
        widest = width > widest ? width : widest;
    }
    // The list's arrow, and what a button has around its text.
    float around = retro_ui_line_height() + retro_ui_button_width("");
    return widest + around;
}

// A list of values whose longest doesn't fit beside the names, whichever is
// picked: the row keeps its shape. `room`: from the names' end to RESET or the
// row's end.
static bool value_too_long(const ImageWindowState* state, const char* key, float room)
{
    return value_width(state, key) > room;
}

// One of the list's rows; Y puts it back when it has the focus.
static void draw_list_row(ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows, const char* key)
{
    bool on = image_window_setting_on(state, key);
    if (!on)
    {
        retro_ui_begin_disabled(true);
    }
    bool over = name_too_long(state, key, window->block) || value_too_long(state, key, window->value_room);
    if (over)
    {
        retro_ui_set_rows_stacked(true);
    }
    settings_ui_row(rows, key, nullptr);
    if (over)
    {
        retro_ui_set_rows_stacked(window->stacked);
    }
    if (!on)
    {
        retro_ui_end_disabled();
    }
    if (on)
    {
        window->list_last = retro_ui_row_focused();
        window->list_first = window->list_first || (!window->list_drawn && window->list_last);
        window->list_drawn = true;
    }
    if (window->pad_reset && on && retro_ui_row_focused())
    {
        SettingRowAction action = {};
        action.edit = SettingRowEdit::reset;
        settings_ui_add_edit(rows, key, &action);
    }
}

// A section's header; true while it's open.
static bool draw_section(ImageWindow* window, const char* id, const char* label)
{
    bool open = retro_ui_section_header(id, label, true);
    window->list_last = retro_ui_item_focused();
    window->list_first = window->list_first || (!window->list_drawn && window->list_last);
    window->list_drawn = true;
    return open;
}

// RESET ALL's words: what to do, or while it's held what it does and the ring.
static void reset_label(const ImageWindow* window, const ImageWindowState* state, char* out, size_t out_size)
{
    if (window->reset_hold > 0.0f)
    {
        retro_ui_hold_label(piccolo_text(state->strings, Str::core_options_reset_all), window->reset_hold, out, out_size);
        return;
    }
    std::snprintf(out, out_size, "%s", piccolo_text(state->strings, Str::image_hold_reset_all));
}

// After its button: the hold (a tap does nothing).
static void hold_reset(ImageWindow* window, const ImageWindowState* state, ImageWindowAction* action)
{
    bool done = false;
    window->reset_hold = retro_ui_item_hold(static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f, &done);
    window->reset_focused = retro_ui_item_focused();
    if (done)
    {
        action->reset_all = true;
        action->scope = state->scope;
    }
}

// The other controls, each group a section that folds.
static void draw_list(ImageWindow* window, const ImageWindowState* state, const SettingsUiContext* rows, ImageWindowAction* action)
{
    const Localization* strings = state->strings;
    window->list_first = false;
    window->list_drawn = false;
    for (int32_t i = 0; i < FIRST_COUNT; i++)
    {
        draw_list_row(window, state, rows, FIRST_KEYS[i]);
    }
    if (draw_section(window, "profile", piccolo_text(strings, Str::image_section_profile)))
    {
        if (!state->controls_available)
        {
            // Without librashader there's no pass 0: the values (here and
            // PICTURE CONTROLS') are kept, not used.
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::image_controls_unavailable), retro_ui_right_edge());
        }
        draw_list_row(window, state, rows, PICCOLO_IMAGE_COLOR_PROFILE);
        draw_list_row(window, state, rows, PICCOLO_IMAGE_PROFILE_STRENGTH);
    }
    if (draw_section(window, "controls", piccolo_text(strings, Str::image_section_controls)))
    {
        for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
        {
            if (!is_first(PICCOLO_PASS0_CONTROLS[i].key))
            {
                draw_list_row(window, state, rows, PICCOLO_PASS0_CONTROLS[i].key);
            }
        }
    }
    if (draw_section(window, "crop", piccolo_text(strings, Str::image_section_crop)))
    {
        for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
        {
            draw_list_row(window, state, rows, CROP_KEYS[i]);
        }
    }
    if (retro_ui_console())
    {
        // (The gamepad has no button for it; HOLD: ORIGINAL has.)
        char words[128] = {};
        reset_label(window, state, words, sizeof(words));
        char label[160] = {};
        std::snprintf(label, sizeof(label), "%s###reset_all", words);   // (the same button while its words change)
        retro_ui_button_sized(label, retro_ui_width_left(), retro_ui_line_height());
        hold_reset(window, state, action);
        window->list_last = retro_ui_item_focused();
        retro_ui_item_help(piccolo_text(strings, Str::core_options_reset_all), piccolo_text(strings, Str::image_reset_all_help));
    }
}

// SCOPE: [GLOBAL][CORE][GAME], only those there are: their widths; returns all of it.
static float scope_widths(const TouchUi* ui, const ImageWindowState* state, float* title, float widths[3], uint32_t* count)
{
    const Str names[3] = {Str::image_scope_global, Str::image_scope_core, Str::image_scope_game};
    *count = state->has_game ? 3 : state->has_core ? 2 : 1;
    *title = touch_ui_text_width(ui, piccolo_text(state->strings, Str::scope), TouchText::normal) + SCOPE_PADDING;
    float width = *title;
    for (uint32_t i = 0; i < *count; i++)
    {
        widths[i] = touch_ui_text_width(ui, piccolo_text(state->strings, names[i]), TouchText::normal) + 2.0f * SCOPE_PADDING;
        width += widths[i] + 1.0f;
    }
    return width;
}

// ... drawn from `x`, sharing out `room`.
static void draw_scope(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, float x, float y, float room,
                       ImageWindowAction* action)
{
    const SettingLayer layers[3] = {SettingLayer::global, SettingLayer::core, SettingLayer::game};
    const Str names[3] = {Str::image_scope_global, Str::image_scope_core, Str::image_scope_game};
    const char* title = piccolo_text(state->strings, Str::scope);
    float title_width = 0.0f;
    float widths[3] = {};
    uint32_t count = 0;
    float width = scope_widths(ui, state, &title_width, widths, &count);
    float more = room > width ? std::floor((room - width) / static_cast<float>(count)) : 0.0f;
    window->scope_focused = false;
    touch_ui_text(ui, x, touch_ui_centered_text_y(ui, y, SCOPE_HEIGHT, TouchText::normal), title, ui->palette.text_disabled, TouchText::normal);
    x += title_width;
    for (uint32_t i = 0; i < count; i++)
    {
        TouchButton style = layers[i] == state->scope ? TouchButton::primary : TouchButton::normal;
        char id[16];
        std::snprintf(id, sizeof(id), "##scope%u", static_cast<unsigned>(i));
        if (window->focus_scope && layers[i] == state->scope)
        {
            window->focus_scope = false;
            touch_ui_focus_next_quiet();
        }
        if (touch_ui_button(ui, id, x, y, widths[i] + more, SCOPE_HEIGHT, piccolo_text(state->strings, names[i]), style, TouchText::normal))
        {
            action->set_scope = true;
            action->scope = layers[i];
        }
        window->scope_focused = window->scope_focused || retro_ui_item_focused();
        retro_ui_item_help(title, piccolo_text(state->strings, Str::scope_help));
        x += widths[i] + more + 1.0f;
    }
}

// HOLD: ORIGINAL and RESET ALL, side by side; one over the other where their
// words don't fit (Spanish, upright).
static bool buttons_side_by_side(const TouchUi* ui, const ImageWindowState* state, float width)
{
    float half = std::floor((width - GAP * 0.5f) * 0.5f);
    float original = touch_ui_text_width(ui, piccolo_text(state->strings, Str::image_hold_original), TouchText::smaller);
    float reset = touch_ui_text_width(ui, piccolo_text(state->strings, Str::image_hold_reset_all), TouchText::smaller);
    return (original > reset ? original : reset) + 2.0f * SCOPE_PADDING <= half;
}

static float buttons_height(const TouchUi* ui, const ImageWindowState* state, float width)
{
    return buttons_side_by_side(ui, state, width) ? BUTTON : 2.0f * BUTTON + GAP * 0.5f;
}

static void draw_buttons(const TouchUi* ui, ImageWindow* window, const ImageWindowState* state, const Area* area,
                         ImageWindowAction* action)
{
    const Localization* strings = state->strings;
    bool beside = buttons_side_by_side(ui, state, area->width);
    float width = beside ? std::floor((area->width - GAP * 0.5f) * 0.5f) : area->width;
    if (window->focus_buttons)
    {
        window->focus_buttons = false;
        touch_ui_focus_next_quiet();
    }
    touch_ui_button(ui, "##original", area->x, area->y, width, BUTTON, piccolo_text(strings, Str::image_hold_original),
                    TouchButton::normal, TouchText::smaller);
    window->original = retro_ui_item_held();
    window->buttons_focused = retro_ui_item_focused();
    retro_ui_item_help(piccolo_text(strings, Str::image_original), piccolo_text(strings, Str::image_hold_original_help));
    char words[128] = {};
    reset_label(window, state, words, sizeof(words));
    touch_ui_button(ui, "##reset_all", area->x + area->width - width, area->y + area->height - BUTTON, width, BUTTON, words,
                    TouchButton::normal, TouchText::smaller);
    hold_reset(window, state, action);
    window->buttons_focused = window->buttons_focused || retro_ui_item_focused();
    retro_ui_item_help(piccolo_text(strings, Str::core_options_reset_all), piccolo_text(strings, Str::image_reset_all_help));
}

// The width of the list's names (on a console, of those that keep one line).
static float names_width(const ImageWindowState* state, float block)
{
    const char* keys[CROP_KEY_COUNT + 2 + PICCOLO_PASS0_CONTROL_COUNT] = {};
    uint32_t count = 0;
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        keys[count] = CROP_KEYS[i];
        count++;
    }
    keys[count] = PICCOLO_IMAGE_COLOR_PROFILE;
    count++;
    keys[count] = PICCOLO_IMAGE_PROFILE_STRENGTH;
    count++;
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        keys[count] = PICCOLO_PASS0_CONTROLS[i].key;
        count++;
    }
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

// The arrows between the parts (the scopes, the list, the buttons under it), from
// where last frame's focus was; within each the toolkit moves the focus.
static void cross_with_arrows(ImageWindow* window)
{
    if (retro_ui_finger_area_focused())
    {
        if (window->list_first && retro_ui_take_arrow(RetroUiMove::up))
        {
            window->focus_scope = true;
        }
        else if (window->list_last && !retro_ui_console() && retro_ui_take_arrow(RetroUiMove::down))
        {
            window->focus_buttons = true;
        }
        return;
    }
    if (window->buttons_focused)
    {
        if (retro_ui_take_arrow(RetroUiMove::up))
        {
            retro_ui_focus_finger_area();
        }
        return;
    }
    // The scopes, and X over them.
    if (retro_ui_take_arrow(RetroUiMove::down))
    {
        if (window->scope_focused)
        {
            retro_ui_focus_finger_area();
        }
        else
        {
            window->focus_scope = true;
        }
    }
}

// The list, at `area`, from the window's top left.
static void draw_list_area(ImageWindow* window, const ImageWindowState* state, SettingsUiContext* rows, const Area* area,
                           float block, ImageWindowAction* action)
{
    window->block = block;
    rows->label_width = names_width(state, block);
    // The controls under their labels where a column of these would leave
    // them too little (Andrés, testing round 1: they were about 30 pixels, "1.").
    float beside = retro_ui_text_width("C") + 2.0f * retro_ui_item_spacing() + rows->label_width +
                   retro_ui_button_width(piccolo_text(state->strings, Str::reset)) + (CONTROL_MIN_WIDTH + SCROLL_BAR_ROOM) * block;
    bool console = retro_ui_console();
    rows->no_reset = console;
    bool stacked = retro_ui_page_upright() || (!console && beside > area->width * block);
    window->stacked = stacked;
    // (The scroll bar's room always: the row doesn't change when it shows.)
    window->value_room = (area->width - SCROLL_BAR_ROOM) * block - retro_ui_text_width("C") - retro_ui_item_spacing() - rows->label_width;
    if (!console)
    {
        window->value_room -= retro_ui_button_width(piccolo_text(state->strings, Str::reset)) + retro_ui_item_spacing();
    }
    retro_ui_set_rows_stacked(stacked);
    cross_with_arrows(window);
    retro_ui_set_cursor_x(area->x * block);
    retro_ui_down_to(area->y * block);
    if (retro_ui_begin_finger_area("controls", area->width * block, area->height * block))
    {
        if (console)
        {
            retro_ui_push_close_rows();
        }
        draw_list(window, state, rows, action);
        if (console)
        {
            retro_ui_pop_close_rows();
        }
    }
    retro_ui_end_finger_area();
    retro_ui_set_rows_stacked(false);
}

// The least width (retro pixels) that cuts none of the list's controls: their
// names beside them on a console, over them elsewhere.
static float list_min_width(const ImageWindowState* state, float block)
{
    float value = value_width(state, PICCOLO_IMAGE_COLOR_PROFILE);
    float control = CONTROL_MIN_WIDTH * block;
    float start = retro_ui_text_width("C") + retro_ui_item_spacing();
    if (retro_ui_console())
    {
        control = CONSOLE_CONTROL * block + names_width(state, block);   // (a value that doesn't fit beside goes under)
    }
    else
    {
        float reset = retro_ui_button_width(piccolo_text(state->strings, Str::reset)) + retro_ui_item_spacing();
        float name = names_width(state, block);
        control = (control > value ? control : value) + reset;
        control = control > name ? control : name;
    }
    control = control > value ? control : value;
    return std::ceil((start + control) / block) + SCROLL_BAR_ROOM;
}

// ... the panel.
static float panel_min_width(const TouchUi* ui, const ImageWindowState* state)
{
    float title = 0.0f;
    float widths[3] = {};
    uint32_t count = 0;
    float width = scope_widths(ui, state, &title, widths, &count);
    float list = list_min_width(state, static_cast<float>(ui->scale));
    float header = touch_ui_text_width(ui, piccolo_text(state->strings, Str::image_title), TouchText::normal) + HEADER;
    width = width > list ? width : list;
    width = width > header ? width : header;
    return width + 2.0f * MARGIN;
}

static void draw_contents(ImageWindow* window, const ImageWindowState* state, const TouchUi* ui, ImageWindowAction* action)
{
    float block = static_cast<float>(ui->scale);
    float left = 0.0f;
    float above = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    retro_ui_window_rect(&left, &above, &width, &height);
    left /= block;
    above /= block;
    width = std::floor(width / block);
    float top = std::ceil(retro_ui_cursor_y() / block);
    float bottom = std::floor((retro_ui_cursor_y() + retro_ui_height_left()) / block);
    SettingsUiContext rows = {};
    rows.settings = state->settings;
    rows.strings = state->strings;
    rows.scope = state->scope;
    rows.edit = &action->setting;

    bool console = retro_ui_console();
    draw_scope(ui, window, state, left + MARGIN, above + top, width - 2.0f * MARGIN, action);
    top += SCOPE_HEIGHT + 4.0f;
    Area list;   // (from the window's top left: the others are the screen's)
    list.x = MARGIN;
    list.y = top;
    if (!window->was_open)
    {
        retro_ui_focus_finger_area_first();
    }
    list.width = width - MARGIN - list.x;
    Area buttons;
    buttons.x = left + list.x;
    buttons.width = list.width;
    buttons.height = buttons_height(ui, state, list.width);
    buttons.y = above + bottom - buttons.height;
    list.height = bottom - list.y - (console ? 2.0f : buttons.height + 4.0f);
    // (The list first: it goes at the window's own cursor, which only goes down.)
    draw_list_area(window, state, &rows, &list, block, action);
    if (console)
    {
        window->original = false;
        return;
    }
    draw_buttons(ui, window, state, &buttons, action);
}

// What the panel leaves of the screen to the game.
static void place_panel(const TouchUi* ui, const ImageWindowState* state, float screen_width, RetroUiWindow* frame)
{
    float block = static_cast<float>(ui->scale);
    frame->full_screen = true;
    if (state->game_width <= 0.0f)
    {
        return;
    }
    if (state->game_width >= screen_width)
    {
        frame->page_top = std::ceil(state->game_height / block) * block;
        return;
    }
    float most = std::floor(screen_width / block) - panel_min_width(ui, state);
    float left = std::floor(state->game_width / block);
    left = left < most ? left : most;
    frame->page_left = left > 0.0f ? left * block : 0.0f;
}

void image_window_draw(bool* open, ImageWindow* window, const ImageWindowState* state, RetroUiFont* pixel_font,
                       int32_t scale, ImageWindowAction* action)
{
    if (!*open)
    {
        *window = ImageWindow{};
        return;
    }
    retro_ui_push_theme(pixel_font, scale);
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = scale;
    ui.palette = *retro_ui_palette();
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiWindow frame = {};
    frame.id = "image_settings";
    frame.title = piccolo_text(state->strings, Str::image_title);
    frame.scrolls = false;
    frame.focus_on_open = true;
    place_panel(&ui, state, screen_width, &frame);
    window->panel_left = frame.page_left;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        draw_contents(window, state, &ui, action);
        window->value_taken = retro_ui_value_taken();
        window->was_open = true;
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    window->pad_reset = false;
    if (closed)
    {
        *open = false;
        *window = ImageWindow{};
    }
}

// ---------------------------------------------------------------------------
// Apply

bool image_window_apply(const ImageWindowAction* action, Settings* settings)
{
    SettingsUiEdit edit = action->setting;
    bool changed = settings_ui_apply_edit(settings, &edit);
    if (!action->reset_all)
    {
        return changed;
    }
    SettingRowAction reset = {};
    reset.edit = SettingRowEdit::reset;
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        changed = settings_view_apply(settings, action->scope, CROP_KEYS[i], &reset) || changed;
    }
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        changed = settings_view_apply(settings, action->scope, PICCOLO_PASS0_CONTROLS[i].key, &reset) || changed;
    }
    changed = settings_view_apply(settings, action->scope, PICCOLO_IMAGE_COLOR_PROFILE, &reset) || changed;
    return settings_view_apply(settings, action->scope, PICCOLO_IMAGE_PROFILE_STRENGTH, &reset) || changed;
}

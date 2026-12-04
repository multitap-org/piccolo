// The frame of IMAGE SETTINGS and PARAMETERS (adjust_panel.h): the scopes and the
// buttons in retroui's touch look (retro pixels).

#include "adjust_panel.h"

#include <cmath>
#include <cstdio>

#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_view.h"
#include "touch_ui.h"
#include "ui_toolkit.h"

// Retro pixels.
constexpr float MARGIN = 6.0f;
constexpr float GAP = 4.0f;                  // between the buttons
constexpr float BUTTON = 18.0f;              // those under the list
constexpr float SCOPE_HEIGHT = 16.0f;
constexpr float SCOPE_PADDING = 4.0f;        // inside each, at its sides
constexpr float HEADER = 24.0f;              // the title's row: its X
constexpr float CONTROL_MIN_WIDTH = 80.0f;   // a row's slider or list
constexpr float CONSOLE_CONTROL = 54.0f;     // ... on a console
constexpr float SCROLL_BAR_ROOM = 9.0f;

struct Area
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

// Between begin and end.
static TouchUi g_ui;
static Area    g_buttons;
static bool    g_visible = false;

// ---------------------------------------------------------------------------
// Back inside it

bool adjust_panel_takes_back(const AdjustPanel* panel)
{
    return panel->value_taken;
}

void adjust_panel_back()
{
    ui_toolkit_nav_key(UiNavKey::back, true);   // the toolkit's own: a slider lets go
    ui_toolkit_nav_key(UiNavKey::back, false);
}

// ---------------------------------------------------------------------------
// SCOPE

constexpr uint32_t SCOPES = 4;

// Those there are, in order.
static uint32_t list_scopes(const AdjustPanelState* state, SettingLayer layers[SCOPES], Str names[SCOPES])
{
    const SettingLayer all[SCOPES] = {SettingLayer::global, SettingLayer::core, SettingLayer::folder, SettingLayer::game};
    const Str all_names[SCOPES] = {Str::image_scope_global, Str::image_scope_core, Str::image_scope_folder, Str::image_scope_game};
    uint32_t count = 0;
    for (uint32_t i = 0; i < SCOPES; i++)
    {
        bool other = state->game_scopes ? all[i] == SettingLayer::global : all[i] == SettingLayer::folder;
        if (!other && settings_view_scope_exists(all[i], state->has_core, state->has_folder, state->has_game))
        {
            layers[count] = all[i];
            names[count] = all_names[i];
            count++;
        }
    }
    return count;
}

// Their widths; returns all of it.
static float scope_widths(const AdjustPanelState* state, float* title, float widths[SCOPES], uint32_t* count)
{
    SettingLayer layers[SCOPES] = {};
    Str names[SCOPES] = {};
    *count = list_scopes(state, layers, names);
    *title = touch_ui_text_width(&g_ui, piccolo_text(state->strings, Str::scope), TouchText::normal) + SCOPE_PADDING;
    float width = *title;
    for (uint32_t i = 0; i < *count; i++)
    {
        widths[i] = touch_ui_text_width(&g_ui, piccolo_text(state->strings, names[i]), TouchText::normal) + 2.0f * SCOPE_PADDING;
        width += widths[i] + 1.0f;
    }
    return width;
}

// ... drawn from `x`, sharing out `room`.
static void draw_scope(AdjustPanel* panel, const AdjustPanelState* state, float x, float y, float room, AdjustPanelAction* action)
{
    SettingLayer layers[SCOPES] = {};
    Str names[SCOPES] = {};
    list_scopes(state, layers, names);
    const char* title = piccolo_text(state->strings, Str::scope);
    float title_width = 0.0f;
    float widths[SCOPES] = {};
    uint32_t count = 0;
    float width = scope_widths(state, &title_width, widths, &count);
    float more = count > 0 && room > width ? std::floor((room - width) / static_cast<float>(count)) : 0.0f;
    panel->scope_focused = false;
    touch_ui_text(&g_ui, x, touch_ui_centered_text_y(&g_ui, y, SCOPE_HEIGHT, TouchText::normal), title, g_ui.palette.text_disabled,
                  TouchText::normal);
    x += title_width;
    for (uint32_t i = 0; i < count; i++)
    {
        TouchButton style = layers[i] == state->scope ? TouchButton::primary : TouchButton::normal;
        char id[16];
        std::snprintf(id, sizeof(id), "##scope%u", static_cast<unsigned>(i));
        if (panel->focus_scope && layers[i] == state->scope)
        {
            panel->focus_scope = false;
            touch_ui_focus_next_quiet();
        }
        if (touch_ui_button(&g_ui, id, x, y, widths[i] + more, SCOPE_HEIGHT, piccolo_text(state->strings, names[i]), style,
                            TouchText::normal))
        {
            action->set_scope = true;
            action->scope = layers[i];
        }
        panel->scope_focused = panel->scope_focused || retro_ui_item_focused();
        retro_ui_item_help(title, piccolo_text(state->strings, state->game_scopes ? Str::quick_menu_scope_help : Str::scope_help));
        x += widths[i] + more + 1.0f;
    }
}

// ---------------------------------------------------------------------------
// RESET ALL and HOLD: ORIGINAL

// RESET ALL's words: what to do, or while it's held what it does and the ring.
static void reset_label(const AdjustPanel* panel, const AdjustPanelState* state, char* out, size_t out_size)
{
    if (panel->reset_hold > 0.0f)
    {
        retro_ui_hold_label(piccolo_text(state->strings, Str::core_options_reset_all), panel->reset_hold, out, out_size);
        return;
    }
    std::snprintf(out, out_size, "%s", piccolo_text(state->strings, Str::image_hold_reset_all));
}

// After its button: the hold (a tap does nothing).
static void hold_reset(AdjustPanel* panel, const AdjustPanelState* state, AdjustPanelAction* action)
{
    bool done = false;
    panel->reset_hold = retro_ui_item_hold(static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f, &done);
    panel->reset_focused = retro_ui_item_focused();
    action->reset_all = action->reset_all || done;
    retro_ui_item_help(piccolo_text(state->strings, Str::core_options_reset_all), state->reset_all_help);
}

// Side by side; one over the other where their words don't fit (Spanish, upright).
static bool buttons_side_by_side(const AdjustPanelState* state, float width)
{
    float half = std::floor((width - GAP) * 0.5f);
    float original = touch_ui_text_width(&g_ui, piccolo_text(state->strings, Str::image_hold_original), TouchText::smaller);
    float reset = touch_ui_text_width(&g_ui, piccolo_text(state->strings, Str::image_hold_reset_all), TouchText::smaller);
    return (original > reset ? original : reset) + 2.0f * SCOPE_PADDING <= half;
}

static float buttons_height(const AdjustPanelState* state, float width)
{
    return !state->has_original || buttons_side_by_side(state, width) ? BUTTON : 2.0f * BUTTON + GAP;
}

static void draw_buttons(AdjustPanel* panel, const AdjustPanelState* state, AdjustPanelAction* action)
{
    bool beside = state->has_original && buttons_side_by_side(state, g_buttons.width);
    float width = beside ? std::floor((g_buttons.width - GAP) * 0.5f) : g_buttons.width;
    if (panel->focus_buttons)
    {
        panel->focus_buttons = false;
        touch_ui_focus_next_quiet();
    }
    panel->buttons_focused = false;
    if (state->has_original)
    {
        touch_ui_button(&g_ui, "##original", g_buttons.x, g_buttons.y, width, BUTTON,
                        piccolo_text(state->strings, Str::image_hold_original), TouchButton::normal, TouchText::smaller);
        panel->original = retro_ui_item_held();
        panel->buttons_focused = retro_ui_item_focused();
        retro_ui_item_help(piccolo_text(state->strings, Str::image_original), piccolo_text(state->strings, Str::image_hold_original_help));
    }
    char words[128] = {};
    reset_label(panel, state, words, sizeof(words));
    touch_ui_button(&g_ui, "##reset_all", g_buttons.x + g_buttons.width - width, g_buttons.y + g_buttons.height - BUTTON, width, BUTTON,
                    words, TouchButton::normal, TouchText::smaller);
    hold_reset(panel, state, action);
    panel->buttons_focused = panel->buttons_focused || panel->reset_focused;
}

// A console's last row.
// (The gamepad has no button for it; HOLD: ORIGINAL has.)
static void draw_reset_row(AdjustPanel* panel, const AdjustPanelState* state, AdjustPanelAction* action)
{
    char words[128] = {};
    reset_label(panel, state, words, sizeof(words));
    char label[160] = {};
    std::snprintf(label, sizeof(label), "%s###reset_all", words);   // (the same button while its words change)
    retro_ui_button_sized(label, retro_ui_width_left(), retro_ui_line_height());
    hold_reset(panel, state, action);
    panel->list_first = panel->list_first || (!panel->list_drawn && panel->reset_focused);
    panel->list_last = panel->reset_focused;
}

// ---------------------------------------------------------------------------
// The rows

bool adjust_panel_row_begin(AdjustPanel* panel, float name_width, float value_width)
{
    bool over = panel->stacked || name_width > panel->label_width || value_width > panel->value_room;
    retro_ui_set_rows_stacked(over);
    return over;
}

static void list_item(AdjustPanel* panel, bool focused)
{
    panel->list_last = focused;
    panel->list_first = panel->list_first || (!panel->list_drawn && focused);
    panel->list_drawn = true;
}

void adjust_panel_row_end(AdjustPanel* panel, bool enabled)
{
    retro_ui_set_rows_stacked(panel->stacked);
    if (enabled)
    {
        list_item(panel, retro_ui_row_focused());
    }
}

bool adjust_panel_section(AdjustPanel* panel, const char* id, const char* label)
{
    bool open = retro_ui_section_header(id, label, true);
    list_item(panel, retro_ui_item_focused());
    return open;
}

// The arrows between the parts (the scopes, the list, the buttons under it), from
// where last frame's focus was; within each the toolkit moves the focus.
static void cross_with_arrows(AdjustPanel* panel)
{
    if (retro_ui_finger_area_focused())
    {
        if (panel->list_first && retro_ui_take_arrow(RetroUiMove::up))
        {
            panel->focus_scope = true;
        }
        else if (panel->list_last && !retro_ui_console() && retro_ui_take_arrow(RetroUiMove::down))
        {
            panel->focus_buttons = true;
        }
        return;
    }
    if (panel->buttons_focused)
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
        if (panel->scope_focused)
        {
            retro_ui_focus_finger_area();
        }
        else
        {
            panel->focus_scope = true;
        }
    }
}

static float reset_width(const AdjustPanelState* state)
{
    return retro_ui_button_width(piccolo_text(state->strings, Str::reset)) + retro_ui_item_spacing();
}

static void begin_list(AdjustPanel* panel, const AdjustPanelState* state, const Area* area)
{
    float block = static_cast<float>(g_ui.scale);
    float start = retro_ui_text_width("C") + retro_ui_item_spacing() + state->names_width;
    float scroll_bar = SCROLL_BAR_ROOM * block;   // (always: the rows don't change when it shows)
    bool console = retro_ui_console();
    // The controls under their labels where a column of these would leave
    // them too little (Andrés, testing round 1: they were about 30 pixels, "1.").
    bool narrow = start + reset_width(state) + CONTROL_MIN_WIDTH * block + scroll_bar > area->width * block;
    panel->stacked = retro_ui_page_upright() || (!console && narrow);
    panel->label_width = state->names_width;
    panel->value_room = area->width * block - scroll_bar - start - (console ? 0.0f : reset_width(state));
    panel->list_first = false;
    panel->list_drawn = false;
    retro_ui_set_rows_stacked(panel->stacked);
    retro_ui_set_cursor_x(area->x * block);
    retro_ui_down_to(area->y * block);
    g_visible = retro_ui_begin_finger_area("controls", area->width * block, area->height * block);
    if (g_visible && console)
    {
        retro_ui_push_close_rows();
    }
}

// ---------------------------------------------------------------------------
// Its place

void adjust_panel_game_area(float screen_width, float screen_height, float game_aspect, float* width, float* height)
{
    constexpr float PANEL_SHARE = 0.48f;     // sideways: the panel's part of the width
    constexpr float UPRIGHT_SHARE = 0.42f;   // upright: the game's part of the height, at most
    *width = screen_width;
    *height = screen_height;
    if (screen_height <= screen_width)
    {
        *width = std::floor(screen_width * (1.0f - PANEL_SHARE));
        return;
    }
    float aspect = game_aspect > 0.1f ? game_aspect : 4.0f / 3.0f;
    float whole = std::floor(screen_width / aspect);
    float most = std::floor(screen_height * UPRIGHT_SHARE);
    *height = whole < most ? whole : most;
}

// The least width (retro pixels) that cuts none of the rows' controls: their names
// beside them on a console, over them elsewhere.
static float list_min_width(const AdjustPanelState* state)
{
    float block = static_cast<float>(g_ui.scale);
    float control = CONTROL_MIN_WIDTH * block;
    float start = retro_ui_text_width("C") + retro_ui_item_spacing();
    if (retro_ui_console())
    {
        control = CONSOLE_CONTROL * block + state->names_width;   // (a value that doesn't fit beside goes under)
    }
    else
    {
        control = (control > state->values_width ? control : state->values_width) + reset_width(state);
        control = control > state->names_width ? control : state->names_width;
    }
    control = control > state->values_width ? control : state->values_width;
    return std::ceil((start + control) / block) + SCROLL_BAR_ROOM;
}

static float panel_min_width(const AdjustPanelState* state)
{
    float title = 0.0f;
    float widths[SCOPES] = {};
    uint32_t count = 0;
    float width = scope_widths(state, &title, widths, &count);
    float list = list_min_width(state);
    float header = touch_ui_text_width(&g_ui, state->title, TouchText::normal) + HEADER;
    width = width > list ? width : list;
    width = width > header ? width : header;
    return width + 2.0f * MARGIN;
}

// What the panel leaves of the screen to the game.
static void place(const AdjustPanelState* state, RetroUiWindow* frame)
{
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    float block = static_cast<float>(g_ui.scale);
    if (state->game_width <= 0.0f)
    {
        return;
    }
    if (state->game_width >= screen_width)
    {
        frame->page_top = std::ceil(state->game_height / block) * block;
        return;
    }
    float most = std::floor(screen_width / block) - panel_min_width(state);
    float left = std::floor(state->game_width / block);
    left = left < most ? left : most;
    frame->page_left = left > 0.0f ? left * block : 0.0f;
}

// ---------------------------------------------------------------------------
// The frame

static void begin_contents(AdjustPanel* panel, const AdjustPanelState* state, AdjustPanelAction* action)
{
    float block = static_cast<float>(g_ui.scale);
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
    cross_with_arrows(panel);
    draw_scope(panel, state, left + MARGIN, above + top, width - 2.0f * MARGIN, action);
    Area list;   // (from the window's top left: the others are the screen's)
    list.x = MARGIN;
    list.y = top + SCOPE_HEIGHT + 4.0f;
    list.width = width - 2.0f * MARGIN;
    g_buttons.x = left + list.x;
    g_buttons.width = list.width;
    g_buttons.height = buttons_height(state, list.width);
    g_buttons.y = above + bottom - g_buttons.height;
    list.height = bottom - list.y - (retro_ui_console() ? 2.0f : g_buttons.height + 4.0f);
    if (!panel->was_open)
    {
        retro_ui_focus_finger_area_first();
    }
    // (The list first: it goes at the window's own cursor, which only goes down.)
    begin_list(panel, state, &list);
    action->rows = g_visible;
}

static bool g_open = false;   // the window began visible

void adjust_panel_begin(AdjustPanel* panel, const AdjustPanelState* state, RetroUiFont* pixel_font, int32_t scale,
                        AdjustPanelAction* action)
{
    *action = AdjustPanelAction{};
    g_ui = TouchUi{};
    g_ui.font = pixel_font;
    g_ui.scale = scale;
    g_ui.palette = *retro_ui_palette();
    RetroUiWindow frame = {};
    frame.id = state->id;
    frame.title = state->title;
    frame.full_screen = true;
    frame.scrolls = false;
    frame.focus_on_open = true;
    frame.no_help_bar = !state->has_help;
    place(state, &frame);
    panel->panel_left = frame.page_left;
    g_open = retro_ui_window_begin(&frame, scale, &action->closed);
    if (g_open)
    {
        begin_contents(panel, state, action);
    }
}

void adjust_panel_end(AdjustPanel* panel, const AdjustPanelState* state, AdjustPanelAction* action)
{
    if (g_open)
    {
        bool console = retro_ui_console();
        if (g_visible && console)
        {
            draw_reset_row(panel, state, action);
            retro_ui_pop_close_rows();
        }
        retro_ui_end_finger_area();
        retro_ui_set_rows_stacked(false);
        panel->original = false;
        if (!console)
        {
            draw_buttons(panel, state, action);
        }
        panel->value_taken = retro_ui_value_taken();
        panel->was_open = true;
    }
    action->reset_all = action->reset_all || panel->pad_reset_all;   // RESET held
    retro_ui_window_end();
    panel->pad_reset = false;
    panel->pad_reset_all = false;
}

// The frame of IMAGE SETTINGS and PARAMETERS (adjust_panel.h): the scopes and the
// buttons in retroui's touch look (retro pixels).

#include "adjust_panel.h"

#include "imgui.h"   // the panel's alpha

#include <cmath>
#include <cstdio>

#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_HOLD_RING
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"   // settings_ui_scope_name
#include "settings_view.h"
#include "touch_ui.h"
#include "ui_toolkit.h"

// Retro pixels.
constexpr float MARGIN = 6.0f;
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

constexpr uint32_t SCOPES = SETTINGS_SCOPES;

// Those there are, in order: GLOBAL, CORE, FOLDER, GAME (as every SCOPE row;
// from the QUICK MENU no GLOBAL).
static uint32_t list_scopes(const AdjustPanelState* state, SettingLayer layers[SCOPES])
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < SCOPES; i++)
    {
        SettingLayer layer = SETTINGS_SCOPE_LAYERS[i];
        if (settings_view_scope_exists(layer, state->has_core, state->has_folder, state->has_game) &&
            settings_view_scope_offered(layer, state->quick_menu))
        {
            layers[count] = SETTINGS_SCOPE_LAYERS[i];
            count++;
        }
    }
    return count;
}

// Their widths; returns all of it.
static float scope_widths(const AdjustPanelState* state, float* title, float widths[SCOPES], uint32_t* count)
{
    SettingLayer layers[SCOPES] = {};
    *count = list_scopes(state, layers);
    *title = touch_ui_text_width(&g_ui, piccolo_text(state->strings, Str::scope), TouchText::normal) + SCOPE_PADDING;
    float width = *title;
    for (uint32_t i = 0; i < *count; i++)
    {
        widths[i] = touch_ui_text_width(&g_ui, settings_ui_scope_name(state->strings, layers[i]), TouchText::normal) + 2.0f * SCOPE_PADDING;
        width += widths[i] + 1.0f;
    }
    return width;
}

// ... drawn from `x`, sharing out `room`.
static void draw_scope(const AdjustPanelState* state, float x, float y, float room, AdjustPanelAction* action)
{
    SettingLayer layers[SCOPES] = {};
    list_scopes(state, layers);
    const char* title = piccolo_text(state->strings, Str::scope);
    float title_width = 0.0f;
    float widths[SCOPES] = {};
    uint32_t count = 0;
    float width = scope_widths(state, &title_width, widths, &count);
    float more = count > 0 && room > width ? std::floor((room - width) / static_cast<float>(count)) : 0.0f;
    touch_ui_text(&g_ui, x, touch_ui_centered_text_y(&g_ui, y, SCOPE_HEIGHT, TouchText::normal), title, g_ui.palette.text_disabled,
                  TouchText::normal);
    x += title_width;
    for (uint32_t i = 0; i < count; i++)
    {
        TouchButton style = layers[i] == state->scope ? TouchButton::primary : TouchButton::normal;
        char id[24];
        std::snprintf(id, sizeof(id), "##scope%u", static_cast<unsigned>(i));
        if (touch_ui_button(&g_ui, id, x, y, widths[i] + more, SCOPE_HEIGHT, settings_ui_scope_name(state->strings, layers[i]), style,
                            TouchText::normal))
        {
            action->set_scope = true;
            action->scope = layers[i];
        }
        retro_ui_item_help(title, piccolo_text(state->strings, Str::scope_help));
        x += widths[i] + more + 1.0f;
    }
}

// ---------------------------------------------------------------------------
// HOLD: ORIGINAL and RESET ALL (Andrés, 2026-12-17: one RESET ALL with the
// ring, every row off SCOPE; a row's RESET is a press)

static float buttons_height(const AdjustPanelState* state)
{
    return state->has_original || state->has_reset_all ? BUTTON : 0.0f;
}

static void draw_buttons(AdjustPanel* panel, const AdjustPanelState* state)
{
    float x = g_buttons.x;
    float width = g_buttons.width;
    if (state->has_original && state->has_reset_all)
    {
        width = std::floor((g_buttons.width - 2.0f) * 0.5f);
    }
    if (state->has_original)
    {
        // HIDE, held: the panel away while it is; the hold's ring before it, as every held action's.
        char original[160] = {};
        std::snprintf(original, sizeof(original), "%s %s", PIXEL_FONT_UTF8_HOLD_RING, piccolo_text(state->strings, Str::image_original));
        touch_ui_button(&g_ui, "##original", x, g_buttons.y, width, BUTTON, original, TouchButton::normal, TouchText::smaller);
        panel->original = retro_ui_item_held();
        retro_ui_item_help(piccolo_text(state->strings, Str::image_original), piccolo_text(state->strings, Str::image_hold_original_help));
        x = g_buttons.x + g_buttons.width - width;
    }
    if (state->has_reset_all)
    {
        // The ring fills while it's held (last frame's progress: the label is drawn first).
        char reset_all[160] = {};
        retro_ui_hold_label(piccolo_text(state->strings, Str::reset_all), panel->reset_all_progress, reset_all, sizeof(reset_all));
        touch_ui_button(&g_ui, "##reset_all", x, g_buttons.y, width, BUTTON, reset_all, TouchButton::normal, TouchText::smaller);
        bool done = false;
        panel->reset_all_progress = retro_ui_item_hold(SETTINGS_UI_RESET_HOLD_SECONDS, &done);
        panel->reset_all_pending = panel->reset_all_pending || done;
        retro_ui_item_help(piccolo_text(state->strings, Str::reset_all),
                           piccolo_text(state->strings, state->scope == SettingLayer::global ? Str::reset_all_help_global
                                                                                           : Str::reset_all_help_override));
    }
}

// ---------------------------------------------------------------------------
// The rows

bool adjust_panel_hidden(const AdjustPanel* panel)
{
    return panel != nullptr && (panel->original || panel->pad_compare);
}

bool adjust_panel_row_begin(AdjustPanel* panel, float name_width, float value_width)
{
    bool over = panel->stacked || name_width > panel->label_width || value_width > panel->value_room;
    retro_ui_set_rows_stacked(over);
    return over;
}

void adjust_panel_row_end(AdjustPanel* panel)
{
    retro_ui_set_rows_stacked(panel->stacked);
}

bool adjust_panel_section(AdjustPanel* panel, const char* id, const char* label)
{
    (void)panel;
    return retro_ui_section_header(id, label, true);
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
    draw_scope(state, left + MARGIN, above + top, width - 2.0f * MARGIN, action);
    Area list;   // (from the window's top left: the others are the screen's)
    list.x = MARGIN;
    list.y = top + SCOPE_HEIGHT + 4.0f;
    list.width = width - 2.0f * MARGIN;
    g_buttons.x = left + list.x;
    g_buttons.width = list.width;
    g_buttons.height = buttons_height(state);
    g_buttons.y = above + bottom - g_buttons.height;
    bool buttons = !retro_ui_console() && g_buttons.height > 0.0f;
    list.height = bottom - list.y - (buttons ? g_buttons.height + 4.0f : 2.0f);
    if (!panel->was_open)
    {
        retro_ui_focus_finger_area_first();
    }
    // (The list first: it goes at the window's own cursor, which only goes down.)
    begin_list(panel, state, &list);
    action->rows = g_visible;
}

static bool g_open = false;      // the window began visible
static bool g_skipped = false;   // HIDE held: not begun at all this frame

void adjust_panel_begin(AdjustPanel* panel, const AdjustPanelState* state, RetroUiFont* pixel_font, int32_t scale,
                        AdjustPanelAction* action)
{
    *action = AdjustPanelAction{};
    panel->reset_all = panel->reset_all_pending || panel->pad_reset_held;
    panel->reset_all_pending = false;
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
    // HIDE held (Andrés, 2026-12-17): nothing of the panel drawn, not even what it
    // paints in its own colors; it stays away until the press that held it ends
    // (its button isn't there to stay held).
    if (panel->original)
    {
        const ImGuiIO& io = ImGui::GetIO();
        panel->original = io.MouseDown[0] || ImGui::IsKeyDown(ImGuiKey_Space) || ImGui::IsKeyDown(ImGuiKey_Enter) ||
                          ImGui::IsKeyDown(ImGuiKey_KeypadEnter) || ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown);
    }
    g_skipped = adjust_panel_hidden(panel);
    if (g_skipped)
    {
        g_open = false;
        return;
    }
    // A little see-through over the game (Andrés, 2026-12-17).
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ADJUST_PANEL_ALPHA);
    g_open = retro_ui_window_begin(&frame, scale, &action->closed);
    if (g_open)
    {
        begin_contents(panel, state, action);
    }
}

void adjust_panel_end(AdjustPanel* panel, const AdjustPanelState* state)
{
    if (g_skipped)
    {
        g_skipped = false;
        panel->pad_reset = false;
        panel->pad_reset_held = false;
        return;
    }
    if (g_open)
    {
        bool console = retro_ui_console();
        if (g_visible && console)
        {
            retro_ui_pop_close_rows();
        }
        retro_ui_end_finger_area();
        retro_ui_set_rows_stacked(false);
        panel->original = false;
        if (!console)
        {
            draw_buttons(panel, state);
        }
        panel->value_taken = retro_ui_value_taken();
        panel->was_open = true;
    }
    retro_ui_window_end();
    ImGui::PopStyleVar();
    panel->pad_reset = false;
    panel->pad_reset_held = false;
}

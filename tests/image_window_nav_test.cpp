// PICTURE SETTINGS walked with the arrows, as a gamepad or the keyboard does it:
// the scopes and every row of the list, and back, and RESET on a row (ImGui,
// no window or GPU). Console (1920 x 1080), desktop, and a phone
// both ways. And PARAMETERS, in the same frame.

#include <cmath>
#include <cstdio>
#include <cstring>

#include "image_window.h"
#include "params_window.h"
#include "imgui.h"
#include "imgui_internal.h"   // what has the focus
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"
#include "retro_ui.h"
#include "ui_toolkit.h"

static int g_failures = 0;
static const char* g_screen = "";

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL %s: %s\n", g_screen, what);
        g_failures++;
    }
}

static void no_callback(const ImDrawList* list, const ImDrawCmd* command)
{
    (void)list;
    (void)command;
}

// What PICTURE SETTINGS asks of the toolkit.
void ui_toolkit_nav_key(UiNavKey key, bool down)
{
    (void)key;
    (void)down;
}

void ui_toolkit_screen_size(float* width, float* height)
{
    *width = ImGui::GetIO().DisplaySize.x;
    *height = ImGui::GetIO().DisplaySize.y;
}

float ui_toolkit_window_width(float retro_width, int32_t scale)
{
    return retro_width * static_cast<float>(scale);
}

float ui_toolkit_window_height(float retro_height, int32_t scale)
{
    return retro_height * static_cast<float>(scale);
}

static Settings     g_settings;
static Localization g_strings;
static ImageWindow  g_window;
static ImFont*      g_font = nullptr;
static int32_t      g_scale = 1;
static float        g_game_width = 0.0f;   // the game's room
static float        g_game_height = 0.0f;
static ImageWindowAction g_action;   // the last frame's, applied

static void frame()
{
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::NewFrame();
    retro_ui_set_help_bar(true);
    ImageWindowState state;
    image_window_state(&state, &g_settings, &g_strings, SettingLayer::global, true, true);
    state.controls_available = true;
    state.game_width = g_game_width;
    state.game_height = g_game_height;
    g_action = ImageWindowAction{};
    image_window_draw(&g_window, &state, g_font, g_scale, &g_action);
    image_window_apply(&g_action, &g_settings);
    ImGui::Render();
}

static void frames(int count)
{
    for (int i = 0; i < count; i++)
    {
        frame();
    }
}

static void press(ImGuiKey key)
{
    ImGui::GetIO().AddKeyEvent(key, true);
    frame();
    ImGui::GetIO().AddKeyEvent(key, false);
    frames(4);
}

static ImRect focus()
{
    const ImGuiContext* context = ImGui::GetCurrentContext();
    return ImGui::WindowRectRelToAbs(context->NavWindow, context->NavWindow->NavRectRel[ImGuiNavLayer_Main]);
}

static ImGuiID focused()
{
    return ImGui::GetCurrentContext()->NavId;
}

// In the list: the only part of the window that scrolls.
static const ImGuiWindow* g_list = nullptr;   // the list, as last seen with the focus in it
static ImGuiID g_first_row = 0;               // its first row: where the window opens

static bool in_list()
{
    const ImGuiWindow* window = ImGui::GetCurrentContext()->NavWindow;
    bool inside = window != nullptr && (window->Flags & ImGuiWindowFlags_ChildWindow) != 0;
    g_list = inside ? window : g_list;
    return inside;
}

// Out of the list, over it (the scopes) or under it (the buttons).
static bool on_scopes()
{
    return !in_list() && g_list != nullptr && focus().Max.y <= g_list->Pos.y + 1.0f;
}

static bool on_buttons()
{
    return !in_list() && g_list != nullptr && focus().Min.y >= g_list->Pos.y + g_list->Size.y - 1.0f;
}

// The window opens on the list's first row: kept to know it again.
static bool opens_on_first_row()
{
    g_first_row = in_list() ? focused() : 0;
    return g_first_row != 0;
}

static void open_window(const char* screen, float width, float height, int32_t scale, bool page, bool console)
{
    g_screen = screen;
    g_scale = scale;
    g_window = ImageWindow{};
    g_window.open = true;
    adjust_panel_game_area(width, height - 16.0f * static_cast<float>(scale), 4.0f / 3.0f, &g_game_width, &g_game_height);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(width, height);
    retro_ui_set_page_mode(page);
    retro_ui_set_console(console);
    retro_ui_set_bottom_reserved(16.0f * static_cast<float>(scale));
    ImGui::ClosePopupsOverWindow(nullptr, false);
    ImGui::SetNavCursorVisible(true);
    frames(8);
}

// Where BRIGHTNESS comes from, seen from `layer`.
static SettingLayer brightness_from(SettingLayer layer)
{
    SettingLayer source = SettingLayer::defaults;
    settings_get_at(&g_settings, layer, PICCOLO_IMAGE_BRIGHTNESS, &source);
    return source;
}

// RESET (the UI action) on the focused row, BRIGHTNESS: a tap off the scope
// edited (GLOBAL here); held, RESET ALL: every row off that scope only
// (Andrés, 2026-12-17: "Solo el scope actual").
static void pad_reset_row()
{
    press(ImGuiKey_DownArrow);   // from COLOR SETTINGS, past GEOMETRY, to BRIGHTNESS
    press(ImGuiKey_DownArrow);
    settings_set(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS, "0.5");
    settings_set(&g_settings, SettingLayer::core, PICCOLO_IMAGE_BRIGHTNESS, "0.25");
    settings_set(&g_settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP, "8");
    g_window.panel.pad_reset = true;
    frames(2);
    check(brightness_from(SettingLayer::global) == SettingLayer::defaults && brightness_from(SettingLayer::core) == SettingLayer::core,
          "RESET tapped: the focused row off GLOBAL only");
    check(settings_get_int(&g_settings, PICCOLO_VIDEO_CROP_TOP) == 8, "... only that row");
    settings_set(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS, "0.5");
    g_window.panel.pad_reset_held = true;
    frames(2);
    SettingLayer crop = SettingLayer::global;
    settings_get_at(&g_settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP, &crop);
    check(brightness_from(SettingLayer::global) == SettingLayer::defaults && crop == SettingLayer::defaults,
          "RESET held: RESET ALL, every row off GLOBAL");
    check(brightness_from(SettingLayer::core) == SettingLayer::core, "... only GLOBAL: CORE's kept");
    settings_reset(&g_settings, SettingLayer::core, PICCOLO_IMAGE_BRIGHTNESS);
    check(ImGui::GetCurrentContext()->OpenPopupStack.Size == 0, "no question");
    press(ImGuiKey_UpArrow);   // back on the first row
    press(ImGuiKey_UpArrow);
}

// The whole list, from its first row: down to its last and back up, always seen.
static void walk_list(int rows)
{
    for (int i = 0; i < rows + 2 && in_list(); i++)
    {
        press(ImGuiKey_UpArrow);   // (it was left elsewhere)
    }
    check(on_scopes(), "up past the first row: the scopes over the list");
    press(ImGuiKey_DownArrow);
    check(in_list() && focused() == g_first_row, "down: the first row");
    ImGuiID first = focused();
    int moves = 0;
    for (int i = 0; i < rows - 1; i++)
    {
        ImGuiID before = focused();
        press(ImGuiKey_DownArrow);
        moves += focused() != before ? 1 : 0;
        const ImGuiWindow* list = ImGui::GetCurrentContext()->NavWindow;
        ImRect item = focus();
        check(in_list(), "down: still in the list");
        check(item.Min.y >= list->Pos.y - 1.0f && item.Max.y <= list->Pos.y + list->Size.y + 1.0f, "the row with the focus is seen");
    }
    check(moves == rows - 1, "down goes through every row");
    for (int i = 0; i < rows - 1; i++)
    {
        press(ImGuiKey_UpArrow);
    }
    check(focused() == first, "up goes back to the first");
}

// From the list's first row (BRIGHTNESS) to COLOR PROFILE's.
static void to_profile()
{
    for (int i = 0; i < 7; i++)   // (COLOR and GEOMETRY SETTINGS first)
    {
        press(ImGuiKey_DownArrow);
    }
}

// COLOR PROFILE's row on a console: a card, its name over its values, the
// same whatever is picked, and the next row's the same way.
static void test_value_row()
{
    to_profile();
    ImRect list = ImGui::GetCurrentContext()->NavWindow->Rect();
    ImRect before = focus();
    check(before.Min.x - list.Min.x < 10.0f * static_cast<float>(g_scale), "the profile's list starts at the left: its name is over it");
    const SettingDescriptor* profile = settings_find(&g_settings, PICCOLO_IMAGE_COLOR_PROFILE);
    for (uint32_t i = 0; i < profile->value_count; i++)
    {
        settings_set_enum(&g_settings, SettingLayer::global, PICCOLO_IMAGE_COLOR_PROFILE, i);
        frames(3);
        check(focus().GetWidth() == before.GetWidth() && focus().Min.x == before.Min.x, "... whatever is picked");
    }
    settings_set_enum(&g_settings, SettingLayer::global, PICCOLO_IMAGE_COLOR_PROFILE, 0);
    press(ImGuiKey_DownArrow);
    // A card each (Andrés, 2026-12-20): the next row's control is under its title too.
    check(focus().Min.x == before.Min.x, "the next row's control is under its title too");
}

// COLOR PROFILE's full screen list over it: every key is the list's. `accept`:
// the keyboard's Enter, or the key a gamepad's A sends.
static void test_list_over(ImGuiKey accept)
{
    const ImGuiContext* context = ImGui::GetCurrentContext();
    const SettingDescriptor* profile = settings_find(&g_settings, PICCOLO_IMAGE_COLOR_PROFILE);
    const uint32_t checked = profile->value_count - 2;   // far down: the list must scroll to it
    settings_set_enum(&g_settings, SettingLayer::global, PICCOLO_IMAGE_COLOR_PROFILE, checked);
    to_profile();
    ImGuiID row = focused();
    const ImGuiWindow* behind = context->NavWindow;
    float behind_scroll = behind->Scroll.y;
    press(accept);
    const ImGuiWindow* list = context->NavWindow;
    // The choice's page (a popup), its list scrolling in an area of its own.
    check(context->OpenPopupStack.Size == 1 && list != nullptr && (list->RootWindow->Flags & ImGuiWindowFlags_Popup) != 0,
          "the list opens, with the keys");
    check(list->Scroll.y > 0.0f, "... on the checked row: it scrolled to it");
    ImGuiKey keys[] = {ImGuiKey_DownArrow, ImGuiKey_UpArrow, ImGuiKey_UpArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
    {
        press(keys[i]);
        check(context->NavWindow == list, "every arrow stays in the list");
        ImRect item = focus();
        check(item.Min.y >= list->Pos.y && item.Max.y <= list->Pos.y + list->Size.y, "its row is seen");
    }
    check(behind->Scroll.y == behind_scroll, "what is behind doesn't scroll");
    press(ImGuiKey_Escape);
    check(context->OpenPopupStack.Size == 0 && focused() == row, "back closes it, on the row that opened it");
    check(settings_get_enum(&g_settings, PICCOLO_IMAGE_COLOR_PROFILE) == checked, "and changes nothing");
    press(accept);
    press(ImGuiKey_UpArrow);
    press(accept);
    check(context->OpenPopupStack.Size == 0 && focused() == row, "a pick closes it, on the same row");
    check(settings_get_enum(&g_settings, PICCOLO_IMAGE_COLOR_PROFILE) == checked - 1, "the row over the checked one was picked");
    // Nothing behind moved or was pressed: down goes on from that row.
    press(ImGuiKey_DownArrow);
    press(ImGuiKey_UpArrow);
    check(focused() == row, "the rows behind are as they were");
    settings_set_enum(&g_settings, SettingLayer::global, PICCOLO_IMAGE_COLOR_PROFILE, 0);
}

// What the game leaves: the window starts where the game's room ends, at most a bit over it.
static void check_panel(bool upright)
{
    ImRect rect = ImGui::GetCurrentContext()->NavWindow->RootWindow->Rect();
    float bottom = ImGui::GetIO().DisplaySize.y - retro_ui_bottom_reserved();
    if (upright)
    {
        check(rect.Min.x == 0.0f && rect.Min.y >= g_game_height && rect.Min.y < g_game_height + static_cast<float>(g_scale), "under the game");
    }
    else
    {
        check(rect.Min.y == 0.0f && rect.Min.x > 0.0f && rect.Min.x <= g_game_width, "right of the game");
    }
    check(rect.Max.x == ImGui::GetIO().DisplaySize.x && rect.Max.y == bottom, "to the screen's edges");
}

// A console: the sliders in one list, nothing under it.
static void walk_console(int rows)
{
    check(opens_on_first_row(), "it opens on the list's first row");
    check_panel(false);
    walk_list(rows);
    press(ImGuiKey_UpArrow);
    check(on_scopes(), "up from the first row: the scopes");
    press(ImGuiKey_DownArrow);
    check(in_list() && focused() == g_first_row, "down: the list again");
    pad_reset_row();
}

// A phone either way, or the desktop: the list from BRIGHTNESS to the buttons.
static void walk_buttons(int rows, bool upright)
{
    check_panel(upright);
    check(opens_on_first_row(), "it opens on the list's first row");
    walk_list(rows);
    // The first row is COLOR SETTINGS, a checkbox: left goes nowhere.
    ImGuiID first = focused();
    press(ImGuiKey_LeftArrow);
    check(focused() == first, "left: there is nothing there");
    // Two down, BRIGHTNESS, a slider: the arrows slide it with the focus on it
    // (Andrés, 2026-12-17), A takes it as before.
    press(ImGuiKey_DownArrow);
    press(ImGuiKey_DownArrow);
    ImGuiID brightness = focused();
    press(ImGuiKey_RightArrow);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) > 0.0 && focused() == brightness,
          "BRIGHTNESS: right raises it, the focus stays");
    press(ImGuiKey_LeftArrow);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) < 0.001, "... left lowers it back");
    press(ImGuiKey_Space);   // (a gamepad's A; the keyboard's Enter types a number)
    check(g_window.panel.value_taken, "A takes the slider");
    press(ImGuiKey_RightArrow);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) > 0.0, "... right raises it");
    press(ImGuiKey_Space);
    settings_reset(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS);
    frames(3);
    press(ImGuiKey_UpArrow);
    press(ImGuiKey_UpArrow);
    check(focused() == first, "back up to the first row");
    press(ImGuiKey_UpArrow);
    check(on_scopes(), "up from the first row: the scopes");
    press(ImGuiKey_DownArrow);
    check(focused() == first, "down: back to it");
    for (int i = 0; i < rows; i++)
    {
        press(ImGuiKey_DownArrow);
    }
    check(on_buttons(), "down past the last row: HOLD: HIDE under it");
    press(ImGuiKey_UpArrow);
    check(in_list(), "and back up");
    for (int i = 0; i < rows - 1; i++)
    {
        press(ImGuiKey_UpArrow);
    }
    check(focused() == first, "up to the first row");
    pad_reset_row();
}

// The game's room is at the left, or on an upright screen at the top.
static void test_game_area()
{
    float width = 0.0f;
    float height = 0.0f;
    adjust_panel_game_area(1920.0f, 1000.0f, 4.0f / 3.0f, &width, &height);
    check(width < 1920.0f * 0.6f && width > 1920.0f * 0.4f && height == 1000.0f, "sideways: about half, all its height");
    adjust_panel_game_area(1080.0f, 2340.0f, 4.0f / 3.0f, &width, &height);
    check(width == 1080.0f && height == 810.0f, "upright: all its width, as tall as the game");
    adjust_panel_game_area(1080.0f, 2340.0f, 0.5f, &width, &height);
    check(width == 1080.0f && height < 2340.0f * 0.5f, "upright, a tall game: the list keeps its room");
    adjust_panel_game_area(1080.0f, 2340.0f, 0.0f, &width, &height);
    check(height == 810.0f, "no shape known: 4:3");
}

// PARAMETERS in the same frame: a title, a long name, and two sliders.
static ParamsWindow g_params;

static void params_frame(const std::vector<ShaderParam>* params)
{
    static const std::string shader = "crt/test";
    ParamsWindowState state;
    state.strings = &g_strings;
    state.params = params;
    state.shader = &shader;
    state.has_core = true;
    state.game_width = g_game_width;
    state.game_height = g_game_height;
    params_window_update(&g_params, &state, &g_settings);
    ParamsWindowAction action;
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::NewFrame();
    retro_ui_set_help_bar(true);
    params_window_draw(&g_params, &state, g_font, g_scale, &action);
    params_window_apply(&action, &state, &g_settings);
    ImGui::Render();
}

static void params_press(const std::vector<ShaderParam>* params, ImGuiKey key, int held)
{
    ImGui::GetIO().AddKeyEvent(key, true);
    for (int i = 0; i < held; i++)
    {
        params_frame(params);
    }
    ImGui::GetIO().AddKeyEvent(key, false);
    for (int i = 0; i < 4; i++)
    {
        params_frame(params);
    }
}

static bool near(float a, float b)
{
    return a - b < 0.001f && b - a < 0.001f;
}

static void test_params(const char* screen, float width, float height, int32_t scale, bool page, bool console)
{
    const std::vector<ShaderParam> params = {
        {"TITLE", "A title", 0.0f, 0.0f, 0.0f, 0.0f},
        {"SMALL", "Small step", 0.5f, 0.0f, 1.0f, 0.01f},
        {"LONG", "A name that is much too long for a line of its own anywhere", 2.0f, 0.1f, 5.0f, 0.5f},
        {"WHOLE", "Whole", 3.0f, 1.0f, 100.0f, 1.0f},
    };
    open_window(screen, width, height, scale, page, console);
    g_window.open = false;
    frames(4);
    g_params = ParamsWindow{};
    g_params.open = true;
    for (int i = 0; i < 8; i++)
    {
        params_frame(&params);
    }
    check(g_params.values.size() == 4 && g_params.values[1] == 0.5f, "the preset's own values");
    check(opens_on_first_row(), "PARAMETERS opens on its first slider");
    {
        // No band for help; under the list only RESET ALL's button (none on a console: RESET held).
        const ImGuiWindow* list = ImGui::GetCurrentContext()->NavWindow;
        float bottom = list->Pos.y + list->Size.y;
        float end = list->RootWindow->Pos.y + list->RootWindow->Size.y;
        bool band = end - bottom >= 14.0f * static_cast<float>(scale);
        check(console ? !band : band, console ? "no empty band under it" : "RESET ALL's button under it");
    }
    params_press(&params, ImGuiKey_Space, 2);
    check(g_params.panel.value_taken, "A takes it");
    params_press(&params, ImGuiKey_RightArrow, 1);
    check(near(g_params.values[1], 0.51f) && g_params.here[1], "right: one step of its own");
    params_press(&params, ImGuiKey_LeftArrow, 1);
    params_press(&params, ImGuiKey_LeftArrow, 1);
    check(near(g_params.values[1], 0.49f), "left: one step back each");
    params_press(&params, ImGuiKey_Space, 2);
    params_press(&params, ImGuiKey_DownArrow, 1);
    params_press(&params, ImGuiKey_Space, 2);
    params_press(&params, ImGuiKey_RightArrow, 1);
    check(near(g_params.values[2], 2.6f) || near(g_params.values[2], 2.5f), "a step bigger than the toolkit's");
    params_press(&params, ImGuiKey_Space, 2);
    g_params.panel.pad_reset = true;
    params_frame(&params);
    params_frame(&params);
    check(!g_params.here[2] && near(g_params.values[2], 2.0f), "the gamepad's reset: the one with the focus");
    check(g_params.here[1], "... only that one");
    params_press(&params, ImGuiKey_Space, 2);
    params_press(&params, ImGuiKey_RightArrow, 1);
    params_press(&params, ImGuiKey_Space, 2);
    check(g_params.here[2], "changed again");
    g_params.panel.pad_reset_held = true;
    params_frame(&params);
    params_frame(&params);
    check(!g_params.here[2] && near(g_params.values[2], 2.0f) && !g_params.here[1],
          "the gamepad's reset held: RESET ALL, every parameter off the scope");
    params_press(&params, ImGuiKey_UpArrow, 1);
    g_params.panel.pad_reset_held = true;
    params_frame(&params);
    params_frame(&params);
    check(!g_params.here[1] && near(g_params.values[1], 0.5f), "... and the one over it");
    params_frame(nullptr);
    check(!g_params.open, "a shader with none closes it");
}

// The tests before end on a phone held upright (page mode: rows as cards,
// no C F G boxes); these two are about the desktop's rows.
static void desktop_screen()
{
    ImGui::GetIO().DisplaySize = ImVec2(1280.0f, 720.0f);
    retro_ui_set_page_mode(false);
    retro_ui_set_console(false);
}

// PICTURE SETTINGS' RESET ALL: the greyed rows off the scope too (COLOR
// SETTINGS off), and a switch that isn't greyed.
static void test_picture_reset_all()
{
    open_window("PICTURE SETTINGS' RESET ALL", 1280.0f, 720.0f, 2, false, false);
    settings_set(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS, "1.2");
    settings_set(&g_settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP, "8");
    settings_set_bool(&g_settings, SettingLayer::global, PICCOLO_IMAGE_COLOR, false);
    frames(2);
    g_window.panel.reset_all_pending = true;
    frames(2);
    check(settings_get_layer(&g_settings, SettingLayer::global, PICCOLO_IMAGE_COLOR) == nullptr, "a switch is reset");
    check(settings_get_layer(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS) == nullptr, "a greyed row too");
    check(settings_get_layer(&g_settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP) == nullptr, "and the crop's");
    g_window.open = false;
    frames(4);
}

// RESET ALL reaches a folded section's rows too, without drawing them; the
// section stays folded (piccolo-review, 2026-12-17).
// SCOPE's RESET ALL held with the mouse, as PICTURE's in the QUICK MENU: the
// rows under it off the scope (GAME here), the end button's hold going off.
static void test_scope_reset_all()
{
    g_screen = "SCOPE's RESET ALL";
    desktop_screen();
    settings_set_context(&g_settings, "Core", "Game", "Folder");
    settings_set(&g_settings, SettingLayer::game, PICCOLO_VIDEO_FILTER, "nearest");
    SettingLayer scope = SettingLayer::game;
    ImVec2 button = {};
    bool held_once = false;
    for (int i = 0; i < 200; i++)
    {
        SettingsUiEdit edit;
        SettingsUiContext ui;
        ui.settings = &g_settings;
        ui.strings = &g_strings;
        ui.scope = scope;
        ui.edit = &edit;
        ImGuiIO& io = ImGui::GetIO();
        io.DeltaTime = 0.016f;
        if (i == 2)
        {
            io.AddMousePosEvent(button.x, button.y);
        }
        if (i == 3)
        {
            io.AddMouseButtonEvent(0, true);
        }
        ImGui::NewFrame();
        settings_ui_set_reset(false, false);
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(900.0f, 400.0f));
        ImGui::Begin("scope reset");
        settings_ui_scope(&g_settings, &g_strings, &scope, true);
        ImVec2 min = ImGui::GetItemRectMin();
        ImVec2 max = ImGui::GetItemRectMax();
        button = ImVec2((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        held_once = held_once || settings_ui_reset_all();
        settings_ui_row(&ui, PICCOLO_VIDEO_FILTER, nullptr);
        ImGui::End();
        ImGui::Render();
        settings_ui_apply_edit(&g_settings, &edit);
    }
    ImGui::GetIO().AddMouseButtonEvent(0, false);
    frames(2);
    check(held_once, "held: RESET ALL goes off");
    check(settings_get_layer(&g_settings, SettingLayer::game, PICCOLO_VIDEO_FILTER) == nullptr, "... FILTER off GAME");
    settings_set_context(&g_settings, "", "", "");
}

// A click on a row's lit G box: its value off GAME, the other layers kept.
static void test_box_click()
{
    g_screen = "C F G box";
    desktop_screen();
    settings_set_context(&g_settings, "Core", "Game", "Folder");
    settings_set(&g_settings, SettingLayer::game, PICCOLO_VIDEO_FILTER, "nearest");
    settings_set(&g_settings, SettingLayer::core, PICCOLO_VIDEO_FILTER, "nearest");
    ImVec2 corner = {};
    for (int i = 0; i < 6; i++)
    {
        SettingsUiEdit edit;
        SettingsUiContext ui;
        ui.settings = &g_settings;
        ui.strings = &g_strings;
        ui.scope = SettingLayer::global;
        ui.edit = &edit;
        ImGuiIO& io = ImGui::GetIO();
        io.DeltaTime = 0.016f;
        float text = 8.0f;   // set below, from the frame's font
        if (i == 2)
        {
            io.AddMousePosEvent(corner.x, corner.y);
        }
        if (i == 3)
        {
            io.AddMouseButtonEvent(0, true);
        }
        if (i == 4)
        {
            io.AddMouseButtonEvent(0, false);
        }
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(900.0f, 400.0f));
        ImGui::Begin("box click");
        text = ImGui::GetTextLineHeight();
        float pixel = std::floor(text / 8.0f) > 1.0f ? std::floor(text / 8.0f) : 1.0f;
        float box = ImGui::CalcTextSize("W").x + 2.0f * pixel;
        ImVec2 at = ImGui::GetCursorScreenPos();
        corner = ImVec2(at.x + 2.0f * (box + pixel) + box * 0.5f, at.y + ImGui::GetFrameHeight() * 0.5f);   // G
        settings_ui_row(&ui, PICCOLO_VIDEO_FILTER, nullptr);
        ImGui::End();
        ImGui::Render();
        settings_ui_apply_edit(&g_settings, &edit);
    }
    check(settings_get_layer(&g_settings, SettingLayer::game, PICCOLO_VIDEO_FILTER) == nullptr, "clicked: off GAME");
    check(settings_get_layer(&g_settings, SettingLayer::core, PICCOLO_VIDEO_FILTER) != nullptr, "... CORE's kept");
    settings_reset(&g_settings, SettingLayer::core, PICCOLO_VIDEO_FILTER);
    settings_set_context(&g_settings, "", "", "");
}

static void test_folded_reset()
{
    g_screen = "folded section";
    settings_set(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS, "0.5");
    settings_set(&g_settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP, "8");
    settings_set(&g_settings, SettingLayer::core, PICCOLO_VIDEO_CROP_TOP, "4");
    for (int i = 0; i < 3; i++)
    {
        bool held = i == 1;
        SettingsUiEdit edit;
        SettingsUiContext ui;
        ui.settings = &g_settings;
        ui.strings = &g_strings;
        ui.scope = SettingLayer::global;
        ui.edit = &edit;
        ImGui::GetIO().DeltaTime = 0.016f;
        ImGui::NewFrame();
        settings_ui_set_reset(false, held);
        ImGui::Begin("folded");
        settings_ui_row(&ui, PICCOLO_IMAGE_BRIGHTNESS, nullptr);
        bool open = settings_ui_section("folded", "FOLDED", nullptr, false);
        if (open)
        {
            float before = ImGui::GetCursorPosY();
            uint32_t vertices = static_cast<uint32_t>(ImGui::GetWindowDrawList()->VtxBuffer.Size);
            settings_ui_row(&ui, PICCOLO_VIDEO_CROP_TOP, nullptr);
            bool pressed = !settings_ui_unseen() && ImGui::Button("MEASURE");   // a section's own button, as REWIND's
            check(ImGui::GetCursorPosY() == before &&
                      static_cast<uint32_t>(ImGui::GetWindowDrawList()->VtxBuffer.Size) == vertices,
                  "... nothing in it drawn or laid out");
            check(!pressed, "... no button in it");
        }
        check(open == held, held ? "RESET ALL: the folded section's rows run" : "folded: nothing in it");
        ImGui::End();
        settings_ui_set_reset(false, false);
        ImGui::Render();
        settings_ui_apply_edit(&g_settings, &edit);
    }
    check(brightness_from(SettingLayer::global) == SettingLayer::defaults, "RESET ALL: the open row off GLOBAL");
    SettingLayer source = SettingLayer::global;
    settings_get_at(&g_settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP, &source);
    check(source == SettingLayer::defaults, "... and the folded one");
    settings_get_at(&g_settings, SettingLayer::core, PICCOLO_VIDEO_CROP_TOP, &source);
    check(source == SettingLayer::core, "... CORE's kept");
    settings_reset(&g_settings, SettingLayer::core, PICCOLO_VIDEO_CROP_TOP);
}

int main()
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;   // nothing is drawn
    ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest = no_callback;
    ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear = no_callback;
    pixel_font_init();
    g_font = pixel_font_imgui_add();
    check(settings_init(&g_settings, piccolo_settings_table(), piccolo_settings_count()), "the table is valid");
    settings_set_context(&g_settings, "core", "game");
    check(localization_init(&g_strings, piccolo_strings_table(), text_id(Str::count)), "the English texts");
    open_window("desktop", 1280.0f, 720.0f, 2, false, false);
    walk_buttons(21, false);
    g_window.open = false;
    frames(4);
    test_folded_reset();
    g_window.open = false;
    frames(4);
    open_window("console, a list over it, keyboard", 1920.0f, 1080.0f, 5, true, true);
    test_list_over(ImGuiKey_Enter);
    g_window.open = false;
    frames(4);
    open_window("console, a list over it, gamepad", 1920.0f, 1080.0f, 5, true, true);
    test_list_over(ImGuiKey_Space);
    g_window.open = false;
    frames(4);
    open_window("console, the profile", 1920.0f, 1080.0f, 5, true, true);
    test_value_row();
    g_window.open = false;
    frames(4);
    open_window("console", 1920.0f, 1080.0f, 5, true, true);
    walk_console(21);
    g_window.open = false;
    frames(4);
    open_window("console, scale 4", 1440.0f, 810.0f, 4, true, true);
    walk_console(21);
    g_window.open = false;
    frames(4);
    open_window("console, 1280 x 720", 1280.0f, 720.0f, 3, true, true);
    walk_console(21);
    g_window.open = false;
    frames(4);
    open_window("phone sideways", 2160.0f, 1080.0f, 5, true, false);
    walk_buttons(21, false);
    g_window.open = false;
    frames(4);
    open_window("phone upright", 1080.0f, 2340.0f, 5, true, false);
    walk_buttons(21, true);
    test_game_area();
    test_params("PARAMETERS, console", 1920.0f, 1080.0f, 5, true, true);
    test_params("PARAMETERS, desktop", 1280.0f, 720.0f, 2, false, false);
    test_params("PARAMETERS, phone upright", 1080.0f, 2340.0f, 5, true, false);
    test_picture_reset_all();
    test_scope_reset_all();
    test_box_click();
    if (g_failures == 0)
    {
        std::printf("image window arrows: all checks passed\n");
    }
    return g_failures;
}

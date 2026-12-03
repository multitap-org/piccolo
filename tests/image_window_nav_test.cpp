// IMAGE SETTINGS walked with the arrows, as a gamepad or the keyboard does it:
// every knob, the scopes and every row of the list down to RESET ALL, and
// back (ImGui, no window or GPU). Console (1920 x 1080), desktop, and a phone
// both ways.

#include <cstdio>
#include <cstring>

#include "image_window.h"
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

// What IMAGE SETTINGS asks of the toolkit.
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

static Settings     g_settings;
static Localization g_strings;
static ImageWindow  g_window;
static ImFont*      g_font = nullptr;
static int32_t      g_scale = 1;
static bool         g_open = true;
static bool         g_tv = true;
static float        g_game_width = 0.0f;   // the mobile GUI: the game's room
static float        g_game_height = 0.0f;
static float        g_reset_x = 0.0f;   // RESET ALL's middle, on a phone
static float        g_reset_y = 0.0f;
static ImageWindowAction g_action;   // the last frame's, applied

static void frame()
{
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::NewFrame();
    retro_ui_set_help_bar(true);
    ImageWindowState state;
    image_window_state(&state, &g_settings, &g_strings, SettingLayer::global, true, true, nullptr);
    state.source.controls_available = true;
    state.tv = g_tv;
    state.game_width = g_game_width;
    state.game_height = g_game_height;
    g_action = ImageWindowAction{};
    image_window_draw(&g_open, &g_window, &state, g_font, g_scale, &g_action);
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
static bool in_list()
{
    const ImGuiWindow* window = ImGui::GetCurrentContext()->NavWindow;
    return window != nullptr && (window->Flags & ImGuiWindowFlags_ChildWindow) != 0;
}

static void open_window(const char* screen, float width, float height, int32_t scale, bool page, bool console)
{
    g_screen = screen;
    g_scale = scale;
    g_window = ImageWindow{};
    g_open = true;
    g_tv = !page;
    g_game_width = 0.0f;
    g_game_height = 0.0f;
    if (page)
    {
        image_window_game_area(width, height - 16.0f * static_cast<float>(scale), 4.0f / 3.0f, &g_game_width, &g_game_height);
    }
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(width, height);
    retro_ui_set_page_mode(page);
    retro_ui_set_console(console);
    retro_ui_set_bottom_reserved(16.0f * static_cast<float>(scale));
    ImGui::ClosePopupsOverWindow(nullptr, false);
    ImGui::SetNavCursorVisible(true);
    frames(8);
}

// RESET ALL with the focus: a tap does nothing, held a second it resets, once.
static void hold(ImGuiKey key)
{
    settings_set(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS, "0.5");
    settings_set(&g_settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP, "8");
    press(key);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) == 0.5, "a tap does nothing");
    ImGui::GetIO().AddKeyEvent(key, true);
    frames(55);   // 0.88 s
    check(g_window.reset_hold > 0.8f && settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) == 0.5, "held, not yet a second: nothing");
    frames(10);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) == 0.0 && settings_get_int(&g_settings, PICCOLO_VIDEO_CROP_TOP) == 0,
          "a second: every setting back");
    settings_set(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS, "0.5");
    frames(80);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) == 0.5, "once a hold");
    ImGui::GetIO().AddKeyEvent(key, false);
    frames(4);
    settings_reset(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS);
    check(ImGui::GetCurrentContext()->OpenPopupStack.Size == 0, "no question");
}

// ... with the mouse or a finger, on its button under the list.
static void hold_pointer(bool finger, float x, float y)
{
    ImGuiIO& io = ImGui::GetIO();
    settings_set(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS, "0.5");
    io.AddMouseSourceEvent(finger ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
    io.AddMousePosEvent(x, y);
    frames(3);
    io.AddMouseButtonEvent(0, true);
    frames(4);
    io.AddMouseButtonEvent(0, false);
    frames(4);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) == 0.5, "a tap on it does nothing");
    io.AddMouseButtonEvent(0, true);
    frames(40);
    io.AddMousePosEvent(x, y - 400.0f);
    frames(40);
    io.AddMouseButtonEvent(0, false);
    frames(4);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) == 0.5, "moved off it: nothing");
    io.AddMousePosEvent(x, y);
    frames(3);
    io.AddMouseButtonEvent(0, true);
    frames(70);
    io.AddMouseButtonEvent(0, false);
    frames(4);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) == 0.0, "held a second on it: back");
    io.AddMousePosEvent(-1.0f, -1.0f);
    frames(3);
}

// The whole list, from its first row: down to its last and back up, always seen.
static void walk_list(int rows)
{
    for (int i = 0; i < rows && !g_window.list_first; i++)
    {
        press(ImGuiKey_UpArrow);   // (it was left elsewhere)
    }
    check(g_window.list_first, "up to the first row");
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
    for (int i = 0; i < 5; i++)
    {
        press(ImGuiKey_DownArrow);
    }
}

// COLOR PROFILE's row on a console: its values don't fit beside its name, so
// the name goes over it, the same whatever is picked.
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
    check(focus().Min.x - list.Min.x > 60.0f * static_cast<float>(g_scale), "the next row keeps one line");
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
    check(context->OpenPopupStack.Size == 1 && list != nullptr && (list->Flags & ImGuiWindowFlags_Popup) != 0, "the list opens, with the keys");
    check(list->Scroll.y > 0.0f, "... on the checked row: it scrolled to it");
    ImGuiKey keys[] = {ImGuiKey_DownArrow, ImGuiKey_UpArrow, ImGuiKey_UpArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_UpArrow};
    for (ImGuiKey key : keys)
    {
        press(key);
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

// TV at the left, list at the right and the two buttons under it. `rows`: the list's.
static void walk_desktop(int rows)
{
    ImGuiID knobs[4] = {};
    check(g_window.knob_focused && g_window.last_knob == 0, "it opens on the first knob");
    for (int i = 0; i < 4; i++)
    {
        knobs[i] = focused();
        check(g_window.knob_focused && g_window.last_knob == i, "right: the next knob");
        if (i < 3)
        {
            press(ImGuiKey_RightArrow);
        }
    }
    press(ImGuiKey_DownArrow);
    check(focused() == knobs[3], "down from a knob: nothing is under it");
    press(ImGuiKey_RightArrow);
    check(in_list(), "right past the last knob: the list");
    walk_list(rows);
    // Back to the knob, and to the row.
    for (int i = 0; i < 4; i++)
    {
        press(ImGuiKey_DownArrow);   // GAMMA
    }
    ImGuiID row = focused();
    press(ImGuiKey_LeftArrow);
    check(focused() == knobs[3], "left from a row: the knob it was on");
    press(ImGuiKey_RightArrow);
    check(focused() == row, "right: the row it was on");
    // A slider taken keeps left and right.
    press(ImGuiKey_Enter);
    check(g_window.value_taken, "enter takes the slider");
    press(ImGuiKey_LeftArrow);
    check(focused() == row && in_list(), "taken: left is its own");
    press(ImGuiKey_Enter);
    check(!g_window.value_taken, "and lets it go");
    press(ImGuiKey_LeftArrow);
    check(focused() == knobs[3], "left leaves it again");
    // From the scopes.
    press(ImGuiKey_UpArrow);
    check(g_window.scope_focused, "up from the knobs: the scopes");
    press(ImGuiKey_UpArrow);
    check(!g_window.scope_focused && !in_list(), "up there: X");
    press(ImGuiKey_DownArrow);
    check(g_window.scope_focused, "down: the scopes again");
    press(ImGuiKey_DownArrow);
    check(focused() == row, "down from a scope: the list, where it was");
    for (int i = 0; i < rows; i++)
    {
        press(ImGuiKey_DownArrow);
    }
    check(!in_list() && g_window.buttons_focused, "down past the last row: the buttons under it");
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

// Dragged by its title: it moves, by whole retro pixels; with no room for its size it gets smaller.
static void test_window()
{
    ImGuiIO& io = ImGui::GetIO();
    const ImGuiWindow* window = ImGui::GetCurrentContext()->NavWindow->RootWindow;
    ImVec2 size = window->Size;
    check(size.x < io.DisplaySize.x && size.y < io.DisplaySize.y, "an ordinary window, not the whole screen");
    float x = window->Pos.x;
    float y = window->Pos.y;
    io.AddMousePosEvent(x + 60.0f, y + 8.0f);
    frames(3);
    io.AddMouseButtonEvent(0, true);
    frames(2);
    io.AddMousePosEvent(x + 60.0f - 31.0f, y + 8.0f + 17.0f);
    frames(3);
    io.AddMouseButtonEvent(0, false);
    frames(2);
    check(window->Pos.x == x - 32.0f && window->Pos.y == y + 16.0f, "its title drags it");
    // Its corner, dragged as far as it goes.
    io.AddMousePosEvent(window->Pos.x + size.x - 3.0f, window->Pos.y + size.y - 3.0f);
    frames(3);
    io.AddMouseButtonEvent(0, true);
    frames(2);
    io.AddMousePosEvent(window->Pos.x + 20.0f, window->Pos.y + 20.0f);
    frames(3);
    io.AddMouseButtonEvent(0, false);
    frames(2);
    check(window->Size.x < size.x && window->Size.x >= 700.0f && window->Size.y >= 400.0f, "its smallest size");
    io.AddMousePosEvent(-1.0f, -1.0f);
    frames(3);
}

// A console: the sliders and RESET ALL in one list, nothing under it.
static void walk_console(int rows)
{
    check(in_list() && g_window.list_first && !g_window.knob_focused, "it opens on the list's first row");
    check_panel(false);
    walk_list(rows);
    press(ImGuiKey_UpArrow);
    check(g_window.scope_focused, "up from the first row: the scopes");
    press(ImGuiKey_DownArrow);
    check(in_list(), "down: the list again");
    for (int i = 0; i < rows; i++)
    {
        press(ImGuiKey_DownArrow);
    }
    check(in_list() && g_window.reset_focused, "the last row is RESET ALL");
    hold(ImGuiKey_Space);
    hold(ImGuiKey_Enter);
}

// A phone, either way: no knobs, the list from BRIGHTNESS to the buttons.
static void walk_phone(int rows, bool upright)
{
    check_panel(upright);
    check(in_list() && g_window.list_first && !g_window.knob_focused, "it opens on the list's first row");
    walk_list(rows);
    // The first row is BRIGHTNESS, a slider.
    press(ImGuiKey_Space);   // (a gamepad's A; the keyboard's Enter types a number)
    check(g_window.value_taken, "A takes the first row's slider");
    press(ImGuiKey_RightArrow);
    check(settings_get_real(&g_settings, PICCOLO_IMAGE_BRIGHTNESS) > 0.0, "... BRIGHTNESS: right raises it");
    press(ImGuiKey_Space);
    settings_reset(&g_settings, SettingLayer::global, PICCOLO_IMAGE_BRIGHTNESS);
    frames(3);
    ImGuiID first = focused();
    press(ImGuiKey_LeftArrow);
    check(focused() == first, "left: there is nothing there");
    press(ImGuiKey_UpArrow);
    check(g_window.scope_focused, "up from the first row: the scopes");
    press(ImGuiKey_DownArrow);
    check(focused() == first, "down: back to it");
    for (int i = 0; i < rows; i++)
    {
        press(ImGuiKey_DownArrow);
    }
    check(!in_list() && g_window.buttons_focused, "down past the last row: the buttons under it");
    press(ImGuiKey_UpArrow);
    check(in_list(), "and back up");
    press(ImGuiKey_DownArrow);
    press(ImGuiKey_RightArrow);
    check(g_window.reset_focused, "right of the first: RESET ALL");
    g_reset_x = focus().GetCenter().x;
    g_reset_y = focus().GetCenter().y;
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
    test_window();
    walk_desktop(15);
    g_open = false;
    frames(4);
    open_window("console, a list over it, keyboard", 1920.0f, 1080.0f, 5, true, true);
    test_list_over(ImGuiKey_Enter);
    g_open = false;
    frames(4);
    open_window("console, a list over it, gamepad", 1920.0f, 1080.0f, 5, true, true);
    test_list_over(ImGuiKey_Space);
    g_open = false;
    frames(4);
    open_window("console, the profile", 1920.0f, 1080.0f, 5, true, true);
    test_value_row();
    g_open = false;
    frames(4);
    open_window("console", 1920.0f, 1080.0f, 5, true, true);
    walk_console(20);
    g_open = false;
    frames(4);
    open_window("console, scale 4", 1440.0f, 810.0f, 4, true, true);
    walk_console(20);
    g_open = false;
    frames(4);
    open_window("console, 1280 x 720", 1280.0f, 720.0f, 3, true, true);
    walk_console(20);
    g_open = false;
    frames(4);
    open_window("phone sideways", 2160.0f, 1080.0f, 5, true, false);
    walk_phone(19, false);
    hold_pointer(true, g_reset_x, g_reset_y);
    hold_pointer(false, g_reset_x, g_reset_y);
    g_open = false;
    frames(4);
    open_window("phone upright", 1080.0f, 2340.0f, 5, true, false);
    walk_phone(19, true);
    hold_pointer(true, g_reset_x, g_reset_y);
    hold_pointer(false, g_reset_x, g_reset_y);
    if (g_failures == 0)
    {
        std::printf("image window arrows: all checks passed\n");
    }
    return g_failures;
}

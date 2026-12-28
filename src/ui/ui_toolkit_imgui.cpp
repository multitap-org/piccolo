// ui_toolkit.h answered by ImGui.

#include "ui_toolkit.h"

#include <cfloat>
#include <string>

#include "imgui.h"
#include "imgui_internal.h"   // ConfigNavEnableTabbing

#include "hd_font_imgui.h"
#include "pixel_font_imgui.h"
#include "retro_ui.h"
#include "touch_ui.h"   // touch_ui_scale_with_offset

static std::string g_layout_file;   // ImGui keeps a pointer to it

RetroUiFont* ui_toolkit_start()
{
    // Tab is the keyboard's RESET (Andrés, 2026-12-04): ImGui's own Tab
    // (focus to the next field) is off.
    ImGui::GetCurrentContext()->ConfigNavEnableTabbing = false;
    retro_ui_start_text_shadows();   // the theme's text shadows, added to what ImGui is about to draw
    return pixel_font_imgui_add();
}

void ui_toolkit_add_hd_font()
{
    retro_ui_set_hd_font(hd_font_imgui_add());
}

void ui_toolkit_set_layout_file(const char* path)
{
    if (path == nullptr)
    {
        ImGui::GetIO().IniFilename = nullptr;
        return;
    }
    g_layout_file = path;
    ImGui::GetIO().IniFilename = g_layout_file.c_str();
}

void ui_toolkit_set_scale(int32_t scale)
{
    retro_ui_set_text_shadow_scale(scale);
}

void ui_toolkit_set_help_size_offset(int32_t offset)
{
    retro_ui_set_help_size_offset(offset);
}

int32_t ui_toolkit_scale_for_screen(float width, float height)
{
    return retro_ui_scale_for_window(width, height);
}

int32_t ui_toolkit_scale_with_offset(int32_t automatic, int32_t offset)
{
    return retro_ui_scale_with_offset(automatic, offset);
}

int32_t ui_toolkit_scale_for_phone(float width, float height, int32_t offset)
{
    return touch_ui_scale_with_offset(width, height, offset);
}

void ui_toolkit_set_phone(bool on)
{
    retro_ui_set_page_mode(on);
}

void ui_toolkit_set_palette(const RetroUiPalette* palette)
{
    retro_ui_set_palette(palette);
}

void ui_toolkit_center_windows()
{
    retro_ui_center_windows();
}

void ui_toolkit_page_request(int delta)
{
    retro_ui_set_page_request(delta);
}

static ImGuiKey imgui_key(UiNavKey key)
{
    switch (key)
    {
    case UiNavKey::up:
        return ImGuiKey_UpArrow;
    case UiNavKey::down:
        return ImGuiKey_DownArrow;
    case UiNavKey::left:
        return ImGuiKey_LeftArrow;
    case UiNavKey::right:
        return ImGuiKey_RightArrow;
    case UiNavKey::accept:
        return ImGuiKey_Space;
    case UiNavKey::back:
        return ImGuiKey_Escape;
    }
    return ImGuiKey_None;
}

bool ui_toolkit_has_popup()
{
    return ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
}

int32_t ui_toolkit_popup_count()
{
    return ImGui::GetCurrentContext()->OpenPopupStack.Size;
}

void ui_toolkit_close_popups()
{
    if (ui_toolkit_popup_count() > 0)
    {
        ImGui::ClosePopupToLevel(0, false);
    }
}

bool ui_toolkit_wants_text()
{
    return ImGui::GetIO().WantTextInput;
}

void ui_toolkit_set_console(bool on)
{
    retro_ui_set_console(on);
}

bool ui_toolkit_console()
{
    return retro_ui_console();
}

bool ui_toolkit_mouse_used()
{
    const ImGuiIO& io = ImGui::GetIO();
    return io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || io.MouseWheel != 0.0f ||
           ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
}

void ui_toolkit_take_pointer(UiPointer* pointer)
{
    ImGuiIO& io = ImGui::GetIO();
    pointer->there = ImGui::IsMousePosValid();
    pointer->pressed = io.MouseClicked[ImGuiMouseButton_Left];
    pointer->x = io.MousePos.x;
    pointer->y = io.MousePos.y;
    io.MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
    io.MouseWheel = 0.0f;
    for (int button = 0; button < ImGuiMouseButton_COUNT; button++)
    {
        io.MouseClicked[button] = false;   // (at the frame's end too: a click outside an open menu closes it)
        io.MouseReleased[button] = false;
    }
    ImGui::GetCurrentContext()->HoveredWindow = nullptr;   // found before this frame's drawing
}

void ui_toolkit_return_pointer(const UiPointer* pointer)
{
    ImGui::GetIO().MousePos = ImVec2(pointer->x, pointer->y);
}

void ui_toolkit_set_help_bar(bool on)
{
    retro_ui_set_help_bar(on);
}

void ui_toolkit_nav_key(UiNavKey key, bool down)
{
    ImGui::GetIO().AddKeyEvent(imgui_key(key), down);
}

void ui_toolkit_clear_keys()
{
    ImGui::GetIO().ClearInputKeys();
}

void ui_toolkit_screen_size(float* width, float* height)
{
    const ImGuiIO& io = ImGui::GetIO();
    *width = io.DisplaySize.x;
    *height = io.DisplaySize.y;
}

constexpr float WINDOW_MARGIN_X = 8.0f;    // retro pixels, both sides together
constexpr float WINDOW_MARGIN_Y = 24.0f;

float ui_toolkit_window_width(float retro_width, int32_t scale)
{
    float block = static_cast<float>(scale);
    float most = ImGui::GetIO().DisplaySize.x - WINDOW_MARGIN_X * block;
    return retro_width * block < most ? retro_width * block : most;
}

float ui_toolkit_window_height(float retro_height, int32_t scale)
{
    float block = static_cast<float>(scale);
    float most = ImGui::GetIO().DisplaySize.y - WINDOW_MARGIN_Y * block;
    return retro_height * block < most ? retro_height * block : most;
}

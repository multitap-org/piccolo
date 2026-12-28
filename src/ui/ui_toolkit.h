#pragma once

#include <cstdint>

// What the frame loop asks and tells the GUI toolkit, without knowing which
// one it is. The loop (src/app/) routes input with these answers; only
// ui_toolkit_imgui.cpp knows they come from ImGui. A second toolkit would
// write its own ui_toolkit_*.cpp with the same functions.

#include "retro_ui.h"   // RetroUiPalette
#include "retro_ui_font.h"

// Starts the toolkit's side of piccolo once the window and GPU are up (after
// app_shell_create): the pixel font, the theme's text shadows. Returns the
// pixel font as the toolkit holds it (for retroui), or nullptr if it failed.
RetroUiFont* ui_toolkit_start();

// Adds the HD font (the pixel font drawn rounded and smooth, compiled in) for
// the themes that ask for it (the palette's hd_font). If it fails (logged),
// those themes keep the pixel font.
void ui_toolkit_add_hd_font();

// Where the toolkit keeps its window layout between runs (imgui.ini);
// nullptr: nowhere.
void ui_toolkit_set_layout_file(const char* path);

// The retro UI's scale this frame (the text shadows follow it).
void ui_toolkit_set_scale(int32_t scale);
// UI HELP SIZE: the help bars this many of UI SIZE's steps from the windows'
// size (-2 .. +2; never under 1x).
void ui_toolkit_set_help_size_offset(int32_t offset);

// The retro UI's scale (window pixels per retro pixel) for a screen this
// size, in the toolkit's units.
int32_t ui_toolkit_scale_for_screen(float width, float height);
// That scale moved by UI SIZE's steps, never below 1.
int32_t ui_toolkit_scale_with_offset(int32_t automatic, int32_t offset);
// The phone UI's scale (touch sized, as piccoletto's): the short side holds
// about 195 retro pixels.
int32_t ui_toolkit_scale_for_phone(float width, float height, int32_t offset);

// The phone UI on or off (PICCOLO_MOBILE, --mobile): every window becomes a
// full-screen page (retroui's page mode). Before the frame's first window.
void ui_toolkit_set_phone(bool on);

// The interface's colors (the theme), from now on. At the frame's start,
// before the toolkit's frame begins.
void ui_toolkit_set_palette(const RetroUiPalette* palette);

// The screen changed size (a phone turned, the window resized): the open
// windows go back to the middle, or they'd keep their old place, half off
// the screen.
void ui_toolkit_center_windows();

// PAGE LEFT / RIGHT this loop: the focused window's tabs move by `delta`
// (-1, 0, 1) when they're next drawn.
void ui_toolkit_page_request(int delta);

// The interface keys a gamepad drives the menus and dialogs with, as the
// keyboard does: move, activate, and back (closes an open list or popup).
enum class UiNavKey
{
    up,
    down,
    left,
    right,
    accept,
    back,
};

// A list or popup is open: it takes BACK / Escape before any window does.
bool ui_toolkit_has_popup();
int32_t ui_toolkit_popup_count();   // open one inside another: a menu and the one its item opened are two
void ui_toolkit_close_popups();

// A text field is being typed in: keys are text, not commands.
bool ui_toolkit_wants_text();
// The mouse moved, clicked or turned its wheel this frame (a finger counts).
bool ui_toolkit_mouse_used();
// The pointer kept from everything drawn after this, until it is given back
// (the tour, over the menus it shows). Inside the frame.
struct UiPointer
{
    bool  there = false;
    bool  pressed = false;   // its button (or a finger) went down this frame
    float x = 0.0f;
    float y = 0.0f;
};
void ui_toolkit_take_pointer(UiPointer* pointer);
void ui_toolkit_return_pointer(const UiPointer* pointer);
// The device is a console, not a phone (once, at the start).
void ui_toolkit_set_console(bool on);
bool ui_toolkit_console();   // ...as it was set
// A gamepad or the keyboard drives the UI: help bars in place of tooltips. Every frame.
void ui_toolkit_set_help_bar(bool on);

// An interface key went down or up (from a gamepad; the keyboard reaches the
// toolkit through its own events).
void ui_toolkit_nav_key(UiNavKey key, bool down);

// Nothing held acts any more: every key the toolkit thinks is down is let go.
void ui_toolkit_clear_keys();

// The size of the screen the toolkit draws on, in its units.
void ui_toolkit_screen_size(float* width, float* height);
// A window `retro_width` / `retro_height` retro pixels big at `scale`, in those
// units: never bigger than the screen less a margin (4 retro pixels a side,
// 12 above and below).
float ui_toolkit_window_width(float retro_width, int32_t scale);
float ui_toolkit_window_height(float retro_height, int32_t scale);


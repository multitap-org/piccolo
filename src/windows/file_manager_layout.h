#pragma once

// TOOLS > FILE MANAGER's layout (Andrés, 2026-12-04, after the X1: "el file
// manager es inutilizable en el X1 por el tamaño"). The desktop keeps its two
// panes side by side. A phone, the X1 and any screen too small for the two
// panes show one list at a time, with big rows: a switch on top picks THIS
// PICCOLO or the other side (L / R on a gamepad), and the actions go into one
// menu (ALTERNATE). No GUI here (tests/file_manager_layout_test.cpp).

#include <cstdint>

// The two panes' window, in retro pixels, and the room every window keeps
// around it (ui_toolkit_window_width).
constexpr float FILE_MANAGER_WIDTH = 560.0f;
constexpr float FILE_MANAGER_HEIGHT = 300.0f;
constexpr float FILE_MANAGER_MARGIN_X = 8.0f;
constexpr float FILE_MANAGER_MARGIN_Y = 24.0f;
// A row of the one list, in retro pixels: a finger's size, read from the couch.
constexpr float FILE_MANAGER_ROW = 22.0f;

enum class FileManagerLayout
{
    two_panes,   // the desktop
    one_list,    // a phone, the X1, a small window
};

// `page_mode`: the phone UI (retro_ui_page_mode: windows fill the screen);
// the screen in window pixels and `scale` window pixels per retro pixel.
// One list in page mode, or when the two panes' window and its margins don't fit.
FileManagerLayout file_manager_layout_for(bool page_mode, float screen_width, float screen_height, int32_t scale);

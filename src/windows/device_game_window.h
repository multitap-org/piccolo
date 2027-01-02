#pragma once

// A game of another device on its way here (Andrés, 2027-01-01), and why it
// can't start:
//
//   +- LOAD GAME ---------------------------------+
//   | COPYING METROID FUSION                      |
//   | [##################............]            |
//   | 5.0 MB OF 8.0 MB · 95.0 MBIT/S              |
//   |                                    [CANCEL] |
//   +---------------------------------------------+
//
// Split like every window: device_game_window_state makes its texts (no GUI,
// tests/device_game_window_test.cpp), device_game_window_draw draws it and
// records the answer. What an answer does is app_devices.cpp's.

#include <cstdint>
#include <string>
#include <vector>

#include "device_game.h"
#include "localization.h"

#include "retro_ui_font.h"

enum class DeviceGameAnswered
{
    none,
    cancel,         // CANCEL, OK or the ×
    again,          // TRY AGAIN
    without_save,   // START WITHOUT IT
};

// What it is about, as app_devices.cpp knows it.
struct DeviceGameWindowFacts
{
    const DeviceGameStatus* status = nullptr;
    std::string             game;            // "Metroid Fusion"
    std::string             device;          // "Living room"
    bool                    link_busy = false;   // `away` because FILE MANAGER is copying
    uint32_t                rate_kbps = 0;   // 0 = not known yet
    uint64_t                free_bytes = 0;  // no_space: what's free here
};

struct DeviceGameWindowState
{
    const Localization*      strings = nullptr;
    std::vector<std::string> lines;          // paragraphs
    std::vector<std::string> files;          // the ones missing, in a list
    bool                     bar = false;
    float                    progress = 0.0f;   // 0..1
    std::string              under;          // the line under the bar
    bool                     again = false;          // TRY AGAIN
    bool                     without_save = false;   // START WITHOUT IT
    bool                     only_ok = false;        // nothing to choose: OK
};

struct DeviceGameWindowAction
{
    DeviceGameAnswered answer = DeviceGameAnswered::none;
};

void device_game_window_state(DeviceGameWindowState* state, const DeviceGameWindowFacts* facts, const Localization* strings);
// The same everywhere: centered on the desktop, a page's modal on a phone, a console or a TV.
void device_game_window_draw(const DeviceGameWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                             DeviceGameWindowAction* action);

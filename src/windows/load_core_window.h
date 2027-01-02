#pragma once

// The core for a game loaded from FILE MANAGER, when several can load it
// (Andrés, 2027-01-01):
//
//   +- CORE -------------------------------------+
//   | SEVERAL CORES CAN LOAD METROID FUSION.GBA. |
//   | +----------------------------------------+ |
//   | | MGBA 0.10.3                            | |
//   | | GPSP 1.0                               | |
//   | +----------------------------------------+ |
//   |                            [LOAD] [CANCEL] |
//   +--------------------------------------------+
//
// On the desktop; a phone, a console or a TV has a page instead (load_page.h).
// Split like every window: the state is what app_load.cpp has, the drawing
// records what was pressed, app_load.cpp acts on it.

#include <cstdint>
#include <string>
#include <vector>

#include "core_catalog.h"
#include "localization.h"

#include "retro_ui_font.h"

struct LoadCoreWindowState
{
    const Localization*         strings = nullptr;
    const CoreCatalog*          catalog = nullptr;
    const std::vector<int32_t>* cores = nullptr;   // indices into the catalog, the last one used first
    int32_t                     selected = 0;      // into `cores`
    std::string                 file;              // "Metroid Fusion.gba"
};

struct LoadCoreWindowAction
{
    int32_t selected = -1;   // another core clicked
    bool    load = false;
    bool    cancel = false;
};

void load_core_window_draw(const LoadCoreWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                           LoadCoreWindowAction* action);

#pragma once

// TOOLS > CORE MANAGER: the core downloader's window (core_updater.h in
// frontend-libretro does the work).
//
// A card per core (Andrés, 2026-12-27: "con tarjetas como otras cosas en lugar
// de una lista simple"; mockup: piccolo-agents docs/mockups/core-manager, A):
//
//   SYSTEM [ALL SYSTEMS                                          v]
//   +---------------------------------------------------------------+
//   | [its       ]  SameBoy  (EXPERIMENTAL) (NON-FREE)    INSTALLED |
//   | [controller]  Game Boy, Game Boy Color, Super...    [REMOVE ] |
//   |               v1.0.5   MIT   126 KB                           |
//   |               OPENS gb gbc                                    |
//   +---------------------------------------------------------------+
//   ...
//   [REFRESH] [UPDATE ALL]
//   SHOW: [ ] NON-FREE  [ ] OLDER VERSIONS  [ ] EXPERIMENTAL
//   status: what the downloader did last, or the download's progress
//
// The buttons are the card's own, so nothing has to be picked first; while its
// core downloads, the progress takes their place. The controller is the
// remapper's drawing (pad_pictures.h). On an upright phone the card is stacked:
// the controller beside the name, the rest under them, the buttons as wide as
// the card. An update shows both versions; an installed core says which files
// it opens (the catalog asked it). The notes (what NON-FREE means, a file put
// there by hand) are the help of the tags and of the buttons.
//
// SYSTEM (Andrés, 2026-12-31) shows only the cores for one system, from the
// index; its list has the systems of the cores the SHOW switches allow.
// UPDATE ALL still updates every listed core, whatever SYSTEM says, and CAN'T
// BE USED shows with ALL SYSTEMS (those files don't say theirs).
//
// Opening it gets the list (REFRESH); the list only lives while piccolo
// runs. The running core can't be updated or removed (the downloader
// refuses it and says so).
//
// SHOW NON-FREE CORES (Andrés, 2026-11-20): off by default, so the list has
// only free-licensed cores; turning it on asks for confirmation first,
// explaining what non-free means. Non-free cores already installed are
// always listed (so they can be removed). Store builds never offer them
// (core_updater's free_only).
//
// Core types (Andrés, 2026-11-20): the index's `type` (multitap-org/cores
// chooses it). OLDER VERSIONS (legacy: Snes9x 2005, ...) and EXPERIMENTAL
// are off by default and need no confirmation. Installed cores are always
// listed, whatever the switches say. The three switches are one SHOW row.
//
// Under the list, CAN'T BE USED: the files in the cores folder that aren't
// usable cores, greyed, each under its file name with the catalog's reason
// (a bad file, an unsupported libretro API, missing symbols, a crash while it
// was inspected), so the reason isn't only in the log. Builds without a
// downloader show them too. The reason is ours for
// each code (core_unusable_text), else the catalog's words, else NOT A USABLE
// CORE.
//
// Split like every window: cores_window_state fills what the window shows (no GUI), cores_window_draw
// draws it and records what was pressed, and cores_window_apply acts on it
// (no GUI): the downloader's jobs and the SHOW settings. UPDATE ALL is a job
// of its own (core_update_all.h) that the app keeps and steps; this window
// starts and stops it.

#include <cstdint>
#include <string>
#include <vector>

#include "core_update_all.h"
#include "core_updater.h"
#include "localization.h"
#include "pad_pictures.h"
#include "settings.h"

#include "retro_ui_font.h"

struct CoresWindow
{
    bool    open = false;
    bool    was_refreshing = false;   // last frame's updater state
    bool    focus_first = false;      // a refresh just ended: the keys start at the first core
    float   bottom_height = 0.0f;   // what's under the list, measured last frame (the list takes the rest)
    bool    confirm_non_free = false;   // the NON-FREE confirmation is up
    std::string system;                 // SYSTEM: only its cores are shown ("" ALL SYSTEMS; kept until piccolo closes)
    std::vector<std::string> systems;   // what SYSTEM's list offers, filled while it is open
};

struct CoresWindowState
{
    const Localization* strings = nullptr;
    const CoreUpdater*  updater = nullptr;   // the index and what the downloader does; only read
    const CoreCatalog*  catalog = nullptr;   // the cores folder: what an installed core opens
    const PadPictureTable* pictures = nullptr;   // the controllers drawn on the cards
    const InputLayouts* layouts = nullptr;
    CoreUnusable        unusable[CORE_CATALOG_MAX] = {};   // CAN'T BE USED (points into the catalog)
    int32_t             unusable_count = 0;
    bool                available = false;   // this build has a downloader
    CoresShow           show;
    int64_t             received = 0;        // the download's progress (total 0: unknown)
    int64_t             total = 0;
};

enum class CoresWindowPress
{
    none,
    install,      // INSTALL / UPDATE / REPLACE the selected core
    remove,       // REMOVE the selected core
    refresh,
    update_all,
    cancel,
};

struct CoresWindowAction
{
    CoresWindowPress press = CoresWindowPress::none;
    int32_t          entry = -1;           // the card's core, for install and remove
    CoresShow        show;                 // the SHOW switches after this frame
    bool             show_changed = false;
};

// Opens the window and asks for the list (the updater must be set up first).
void cores_window_open(CoresWindow* window, CoreUpdater* updater, CoreUpdateAll* job);

// The SHOW switches as the settings have them (the window's list and UPDATE ALL use the same).
CoresShow cores_window_show(const Settings* settings);

// Before drawing, every frame: after a refresh the keys go back to the first core.
void cores_window_update(CoresWindow* window, const CoreUpdater* updater);
// `updater` isn't changed: core_updater_progress only takes it non-const.
// `catalog`: the cores folder's. `pictures` and `layouts`: which controller each core has.
void cores_window_state(CoresWindowState* state, CoreUpdater* updater, const CoreCatalog* catalog,
                        const PadPictureTable* pictures, const InputLayouts* layouts, const Settings* settings,
                        const Localization* strings);
void cores_window_draw(CoresWindow* window, const CoresWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                       CoresWindowAction* action);
// Starts the job pressed (UPDATE ALL's is `job`) and stores changed SHOW
// switches. True when the settings changed (app_ui.cpp saves them).
bool cores_window_apply(const CoresWindowAction* action, CoreUpdater* updater, CoreUpdateAll* job,
                        Settings* settings, const char* running_file);

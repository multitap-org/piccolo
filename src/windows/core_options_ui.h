#pragma once

// piccolo's core options UI (decided by Andrés, 2026-11-14): the running
// core's options, in QUICK MENU and CORE SETTINGS, and the CORE SETTINGS
// MANAGER window, which lists and deletes what is stored for any core. Both
// drawn from here. The manager:
//
//   CORE     [ SNES9X (RUNNING)                v ]
//   v STORED VALUES                                       any core, even one that won't start
//     v GENERAL                                           one foldable section per layer
//       [RESET]
//       CONSOLE REGION = PAL                 [RESET]
//     > GAME: SUPER MARIO WORLD (USA)
//     [RESET ALL]
//
// RESET removes what is stored (the core's default applies again). The
// sections open on the running game's when it has values for the selected
// core, GENERAL otherwise (testing round 1); folders and other games start
// folded.
//
// The running core's options are edited live, at the chosen layer (core,
// content folder, game; core_options_store.h), with the settings' override
// squares (settings_ui.h). STORED VALUES lists what core_options.cfg keeps for
// the chosen core, labelled from the definitions cache
// (core_options_cache.h), so a core whose options make it crash on start can
// be put right without loading it. Keys the core no longer declares are
// marked.
//
// Split like every window: core_options_ui_state fills what both show (no
// GUI; the store, the cache and the running core's options as read-only
// pointers), the drawing records what was done in an action (the panel's
// CoreOptionsUiAction, the manager's CoreOptionsManagerAction), and
// core_options_ui_apply / core_options_manager_apply act on it (no GUI).

#include <string>
#include <vector>

#include "core_options_cache.h"
#include "core_options_store.h"
#include "localization.h"

struct CoreSession;
struct LibretroOption;
struct LibretroOptions;
#include "retro_ui_controls.h"
#include "retro_ui_font.h"

// What the panel and the manager keep between frames (one for both).
struct CoreOptionsUi
{
    std::string     selected_core;          // "" = the running one (or the first cached)
    CoreOptionLayer layer = CoreOptionLayer::core;
    bool            choose_layer = true;    // back to the core's layer on the next draw (just opened)
    std::string     section;                // category key shown; "" = the options without a category
    bool            choose_sections = true; // the manager's STORED VALUES: open the sections that
                                            // matter on the next draw (just opened, another core)
    bool            reset_all_asking = false;   // RESET ALL pressed: its NO / YES question is up
};

struct CoreOptionsUiState
{
    const Localization*     strings = nullptr;
    // Read only, under the drawing: what's stored at each layer, the markers,
    // STORED VALUES (big lists, read where they're drawn).
    const CoreOptionsStore* store   = nullptr;
    const CoreOptionsCache* cache   = nullptr;
    const LibretroOptions*  options = nullptr;   // the running core's; nullptr = no core runs
    const char*             running_core = "";   // short name, "" = none
    const char*             folder = "";         // the running content's folder name ("" = none)
    const char*             game = "";           // the running content's name ("" = none)
    bool                    has_folder = false;  // SAVE TO offers the folder (a content runs)
    bool                    has_game = false;    // SAVE TO offers the game
    bool                    folder_has_values = false;   // the folder / the game has values of its own
    bool                    game_has_values = false;
};

// The running core's options: one change a frame.
struct CoreOptionsUiAction
{
    bool        set = false;      // `key` = `value` at the edited layer
    bool        reset = false;    // RESET: `key` leaves the edited layer
    int         clear = -1;       // its override box clicked: `key` leaves that layer (0 core, 1 folder, 2 game)
    const char* key = nullptr;    // the running core's (LibretroOption)
    const char* value = nullptr;
};

enum class CoreOptionsManagerPress
{
    none,
    delete_section,   // RESET of a section: `section` is deleted
    delete_entry,     // RESET of a row: `key` in `section` is deleted
    delete_all,       // RESET ALL: everything stored for the selected core
};

struct CoreOptionsManagerAction
{
    CoreOptionsManagerPress press = CoreOptionsManagerPress::none;
    std::string section;
    std::string key;
};

// `session`: live editing while its core runs (`running_core` not ""). The
// rest as CoreOptionsUiState says.
void core_options_ui_state(CoreOptionsUiState* state, const Localization* strings, const CoreSession* session,
                           const CoreOptionsStore* store, const CoreOptionsCache* cache, const char* running_core,
                           const char* folder, const char* game);

// Only the running core's options (SAVE TO and the options), e.g. for the
// quick menu. Nothing when no core runs. `label_width`: SAVE TO / SECTION's
// labels (the options size their own column).
void core_options_ui_draw_running(CoreOptionsUi* ui, const CoreOptionsUiState* state, float label_width,
                                  CoreOptionsUiAction* action);
// What both show of the running core's options, with no GUI (QUICK MENU's CORE
// OPTIONS draws its own rows with these).
// SAVE TO: the core's when asked (choose_layer: just opened), and
// falls back to the core's when the layer is gone.
void core_options_ui_fix_layer(CoreOptionsUi* ui, const CoreOptionsUiState* state);
const char* core_options_ui_layer_name(const CoreOptionsUiState* state, CoreOptionLayer layer, char* buffer, size_t size);
// SECTION: a section that no longer exists goes to the first one. Returns
// whether there are options without a category (GENERAL).
bool core_options_ui_fix_section(CoreOptionsUi* ui, const LibretroOptions* options);
bool core_options_ui_in_section(const LibretroOptions* options, const LibretroOption* option, const char* section);
const char* core_options_ui_option_label(const LibretroOption* option, bool in_category);
const char* core_options_ui_value_label(const LibretroOption* option, uint32_t index);
// The value as it resolves at the edited layer (or the core's default).
uint32_t core_options_ui_current(const CoreOptionsUi* ui, const CoreOptionsUiState* state, const LibretroOption* option);
bool core_options_ui_stored_here(const CoreOptionsUi* ui, const CoreOptionsUiState* state, const LibretroOption* option);
// Its override squares: which of the core, the folder and the game store a value (`set`: 3).
void core_options_ui_layers_set(const CoreOptionsUiState* state, const char* key, bool* set);

// The running core's option changed or reset, live.
void core_options_ui_apply(const CoreOptionsUi* ui, const CoreOptionsUiAction* action, CoreSession* session);

// RESET ALL's question (W28: it deleted every stored section of the core on
// one press): NO / YES, NO first, as FILE MANAGER's DELETE. Call it every frame.
RetroUiAnswer core_options_reset_all_question(const Localization* strings, const char* core, bool asking);

// The manager's contents: CORE (any core the cache or the store knows) and
// its STORED VALUES, labels `label_width` wide. Inside a themed window.
void core_options_ui_draw(CoreOptionsUi* ui, const CoreOptionsUiState* state, float label_width,
                          CoreOptionsManagerAction* action);

// The manager's cores: the running one first, then any the cache or the store
// knows. One of them is always picked (ui->selected_core, returned; "": none).
const char* core_options_manager_cores(CoreOptionsUi* ui, const CoreOptionsUiState* state, std::vector<std::string>* cores);

// What the cache knows of `key` (nullptr: nothing), for a stored value's label.
const CachedCoreOption* core_options_ui_cached(const std::vector<CachedCoreOption>* cached, const char* key);
// The title of `section` of core_options.cfg, one of `core`'s: CORE, FOLDER: its folder, GAME: its name.
void core_options_ui_section_title(const Localization* strings, const char* section, const char* core, char* out, size_t size);

// The CORE OPTIONS MANAGER window. Opening it starts on the running core.
void core_options_manager_open(bool* open, CoreOptionsUi* ui);
void core_options_manager_draw(bool* open, CoreOptionsUi* ui, const CoreOptionsUiState* state,
                               RetroUiFont* pixel_font, int32_t scale, CoreOptionsManagerAction* action);
// Deletes what was asked from the store; a running core whose values were
// deleted gets what applies now. `session`: nullptr when no core runs.
void core_options_manager_apply(const CoreOptionsUi* ui, const CoreOptionsManagerAction* action,
                                CoreOptionsStore* store, CoreSession* session, const char* running_core);

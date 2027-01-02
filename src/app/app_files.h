#pragma once

// The files piccolo reads at start and keeps up to date: the last used core
// and folder, the settings (and the guard for the ones that could not be
// read), each core's learned latency, the running marker behind SAFE START,
// the frame delays found per game, and the CONTINUE card's records.
// (app_files.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>
#include <vector>

#include "continue_card.h"
#include "core_options_cache.h"
#include "core_options_store.h"
#include "game_choice.h"
#include "input_layouts.h"
#include "libretro.h"
#include "libretro_host.h"
#include "pad_pictures.h"
#include "remap_presets.h"
#include "piccolo_settings.h"
#include "settings_file.h"
#include "ui_themes.h"

struct App;

// The files read at start and kept up to date: what app_files.cpp keeps between frames (app->files).
struct AppFiles
{
    // What was used last (<settings>/last_used.cfg).
    char last_core[LIBRETRO_PATH_MAX]      = {};
    char last_folder[LIBRETRO_PATH_MAX]    = {};
    // The settings' file, <settings>/piccolo.cfg (the settings themselves: app->settings).
    std::string    settings_path;
    // piccolo.cfg exists but settings_load could not read it (review 2026-11-26, H3): the settings
    // are the defaults, and nothing is saved all run so the user's file is not replaced.
    bool           settings_unreadable = false;
    bool           settings_error_open = false;   // its dialog (settings_error_window.h), until OK
    // The same for the other files read at start (a missing file is fine: only "there but not
    // readable" counts). Each one's writers return while its flag is set.
    bool           core_options_unreadable = false;   // core_options.cfg
    bool           input_config_unreadable = false;   // input.cfg
    bool           recent_unreadable = false;         // recent.cfg
    bool           last_used_unreadable = false;      // last_used.cfg
    char           settings_error_files[128] = {};    // "piccolo.cfg, input.cfg": for the dialog, built once at start
    uint32_t       settings_seen = 0;       // save_changed_settings: the last change it saw (Settings::revision)...
    uint64_t       settings_save_ms = 0;    // ...and when it's saved (0: nothing to save)
    std::string input_config_path;   // settings/input.cfg
    InputLayouts layouts = {};       // controller layouts (layouts/*.cfg)
    PadPictureTable pad_pictures;    // which drawing shows a core's device (layouts/pad_pictures.cfg)
    RemapPresets remap_presets;      // INPUT REMAPPING's PRESETS (layouts/remap_presets.cfg)
    std::vector<UiThemeFile> themes;   // interface themes from files (themes/*.cfg)
    // AUTO audio latency learned per core (<settings>/audio_latency.cfg,
    // "core = ms"): state, not a setting. A game on that core starts its
    // automatic target there instead of from the bottom again.
    SettingsFile audio_learned;
    std::string  audio_learned_path;
    bool         audio_learned_dirty = false;
    uint32_t     game_starts = 0;            // counts start_game calls
    uint32_t     learned_for_start = 0;      // the start the values below belong to (0 = none)
    uint32_t     learned_start_ms = 0;       // where this game's AUTO target starts (0 = the default)
    uint32_t     learned_recorded_ms = 0;    // the last target written to audio_learned
    // The locked AUTO delay per game (<settings>/frame_delay.cfg, a section
    // per "core/game", "delay_ms = N"): state, not a setting. A game found
    // before starts locked at it; OPTIMIZE forgets it.
    SettingsFile   frame_delay_saved;
    std::string    frame_delay_saved_path;
    // Core options per core / folder / game (settings/core_options.cfg) and
    // what each core declared (settings/core_options_cache.cfg), for the
    // session and the CORE OPTIONS tab.
    CoreOptionsStore option_store;
    CoreOptionsCache option_cache;
    std::string      option_store_path;
    std::string      option_cache_path;
    // Safe start (safe_start_window.h): settings/running.cfg says a game
    // session is in progress; found at launch, that session didn't end.
    std::string      running_marker_path;
    bool             marker_written = false;          // this run wrote it (a session is on)
    bool             marker_options_changed = false;  // and recorded an option change in it
    std::string      marker_core_path;
    std::string      marker_content_path;             // (a game of another device: its address, device_address.h)
    std::string      played_content_path;             // the same as the file it is here: what the core was given
    std::string      crashed_core;                    // short name of the core whose session didn't end
    bool             crashed_after_options = false;
    bool             safe_start_open = false;
    bool             safe_start_confirmed = false;    // the next start skips the check (answered)
    FilePickerChoice safe_start_pending = {};
    bool           options_window_was_open = false;   // the quick menu or the options manager
    // The CONTINUE card's records (<settings>/continue.cfg), one per game, most recent first
    // (the card, continue_panel.h, reads them; "" path: nothing is kept).
    std::string                 continue_path;
    std::vector<ContinueRecord> continue_records;
};

// Last used core and folder (<settings>/last_used.cfg)
void save_last_used(const App* app);
void load_last_used(App* app);

// Settings: folders, saving, the files that could not be read
std::string folder_setting(const App* app, const char* key, const std::string* default_folder);
void apply_folders(App* app);
void save_input_config(App* app);
void save_input_window_changes(App* app);
void build_settings_error_files(App* app);
void save_settings(App* app);
void save_changed_settings(App* app);
void update_settings_context(App* app);
// The file a content path is in: the path itself, or its archive for "<archive>#<inside>".
std::string content_file(const char* content_path);
// The running content's folder, its name only ("": none).
const char* running_folder_name(const App* app);
void save_core_options(App* app);
void save_after_options_windows(App* app);

// AUTO latency, learned per core
void apply_learned_latency(App* app);
void save_learned_latency(App* app);

// The running marker (SAFE START)
void write_running_marker(App* app);
void remove_running_marker(App* app);
void check_running_marker(App* app);
bool needs_safe_start(App* app, const FilePickerChoice* choice);

// The CONTINUE card's records: a game closed puts its record and writes the file
void continue_record_closed(App* app, const ContinueRecord* record);

// Frame delays found per game (frame_delay.cfg)
std::string frame_delay_section(const App* app);
void save_frame_delay_file(App* app);

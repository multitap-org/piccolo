// The files piccolo reads at start and keeps up to date: the last used core
// and folder, the settings (and the guard for the ones that could not be
// read), each core's learned latency, the running marker behind SAFE START,
// the frame delays found per game, and the CONTINUE card's records.

#include "app_files.h"

#include "app.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

#include "archive.h"
#include "audio_output.h"
#include "core_catalog.h"
#include "continue_card.h"
#include "continue_panel.h"
#include "core_session.h"
#include "host_fs.h"
#include "input_config.h"
#include "platform.h"
#include "rate_control.h"
#include "settings.h"

#include "app_game.h"
#include "app_prepare.h"

// --- Last used core and folder (<settings>/last_used.cfg) -------------------

static std::string last_used_file(const App* app)
{
    return app->paths.settings + "/last_used.cfg";
}

void save_last_used(const App* app)
{
    // last_used.cfg was there but unreadable at start: what is saved now would replace it.
    if (app->files.last_used_unreadable || app->paths.settings.empty())
    {
        return;
    }
    SettingsFile file = {};
    bool ok = settings_file_set(&file, "", "core", app->files.last_core) && settings_file_set(&file, "", "folder", app->files.last_folder);
    if (ok && app->window.has_saved)
    {
        char number[16] = {};
        std::snprintf(number, sizeof(number), "%d", app->window.saved_x);
        ok = settings_file_set(&file, "", "window_x", number);
        std::snprintf(number, sizeof(number), "%d", app->window.saved_y);
        ok = ok && settings_file_set(&file, "", "window_y", number);
        std::snprintf(number, sizeof(number), "%d", app->window.saved_width);
        ok = ok && settings_file_set(&file, "", "window_width", number);
        std::snprintf(number, sizeof(number), "%d", app->window.saved_height);
        ok = ok && settings_file_set(&file, "", "window_height", number);
    }
    if (ok)
    {
        settings_file_save(&file, last_used_file(app).c_str(), "piccolo: last used core and folder");
    }
}

void load_last_used(App* app)
{
    SettingsFile file = {};
    if (app->paths.settings.empty())
    {
        return;
    }
    if (!settings_file_load(&file, last_used_file(app).c_str()))
    {
        app->files.last_used_unreadable = true;   // a missing file loads fine: this is "there, not readable"
        return;
    }
    const char* core = settings_file_get(&file, "", "core");
    const char* folder = settings_file_get(&file, "", "folder");
    if (core != nullptr)
    {
        std::snprintf(app->files.last_core, sizeof(app->files.last_core), "%s", core);
    }
    if (folder != nullptr)
    {
        std::snprintf(app->files.last_folder, sizeof(app->files.last_folder), "%s", folder);
    }
    const char* x = settings_file_get(&file, "", "window_x");
    const char* y = settings_file_get(&file, "", "window_y");
    const char* width = settings_file_get(&file, "", "window_width");
    const char* height = settings_file_get(&file, "", "window_height");
    if (x != nullptr && y != nullptr && width != nullptr && height != nullptr)
    {
        app->window.saved_x = static_cast<int32_t>(std::strtol(x, nullptr, 10));
        app->window.saved_y = static_cast<int32_t>(std::strtol(y, nullptr, 10));
        app->window.saved_width = static_cast<int32_t>(std::strtol(width, nullptr, 10));
        app->window.saved_height = static_cast<int32_t>(std::strtol(height, nullptr, 10));
        app->window.has_saved = app->window.saved_width > 0 && app->window.saved_height > 0;
    }
}

// --- Settings: folders, saving, the files that could not be read ------------

// A folder setting, or the program folder's own when it's empty.
std::string folder_setting(const App* app, const char* key, const std::string* default_folder)
{
    const char* value = settings_get_text(&app->settings, key);
    return value[0] != '\0' ? std::string(value) : *default_folder;
}

// Folders from the settings: the catalog's cores folder now, the others for
// the next game the session starts.
void apply_folders(App* app)
{
    if (app->paths.root.empty())
    {
        return;
    }
    std::string saves = folder_setting(app, PICCOLO_PATH_SAVES, &app->paths.saves);
    std::string states = folder_setting(app, PICCOLO_PATH_STATES, &app->paths.states);
    std::string system = folder_setting(app, PICCOLO_PATH_SYSTEM, &app->paths.system);
    std::snprintf(app->session.saves_directory, sizeof(app->session.saves_directory), "%s", saves.c_str());
    std::snprintf(app->session.states_directory, sizeof(app->session.states_directory), "%s", states.c_str());
    std::snprintf(app->session.system_directory, sizeof(app->session.system_directory), "%s", system.c_str());
    std::snprintf(app->session.cache_directory, sizeof(app->session.cache_directory), "%s", app->paths.cache.c_str());

    // Where cores load only from the app's private storage the CORES setting
    // isn't offered (settings_window.cpp) and is ignored (platform.h).
    std::string cores = PICCOLO_CORES_ONLY_IN_APP_STORAGE ? app->paths.cores
                                                           : folder_setting(app, PICCOLO_PATH_CORES, &app->paths.cores);
    if (cores != app->game.cores_directory)
    {
        app->game.cores_directory = cores;
        std::string cache_path = app->paths.root + "/core_info_cache.cfg";
        uint64_t began_ns = SDL_GetTicksNS();
        core_catalog_init(&app->game.catalog, cores.c_str(), cache_path.c_str());
        core_catalog_scan(&app->game.catalog, nullptr);
        app_start_log("core catalog", began_ns);   // (at start; again when CORES moves)
    }
}

void save_input_config(App* app)
{
    // Every write of input.cfg comes through here (shutdown too, which saves even when nothing
    // changed): a file that was there but unreadable at start left no controller profiles, and
    // saving would replace the user's.
    if (app->files.input_config_unreadable || app->files.input_config_path.empty())
    {
        return;
    }
    input_config_save(&app->input, app->files.input_config_path.c_str());
}

// INPUT closed: input.cfg, if something in it changed there.
void save_input_window_changes(App* app)
{
    InputWindow* window = &app->input_state.input_window;
    if (window->dirty)
    {
        save_input_config(app);
        window->dirty = false;
    }
}

// Adds one file name to the list the dialog shows ("piccolo.cfg, input.cfg").
static void settings_error_files_add(App* app, const char* name)
{
    size_t used = std::strlen(app->files.settings_error_files);
    std::snprintf(app->files.settings_error_files + used, sizeof(app->files.settings_error_files) - used, "%s%s",
                  used > 0 ? ", " : "", name);
}

// Once at start, after every file was read: which ones are there but could not be read, and
// the dialog that says so (no per-frame work: the window only draws this text).
void build_settings_error_files(App* app)
{
    app->files.settings_error_files[0] = '\0';
    if (app->files.settings_unreadable)
    {
        settings_error_files_add(app, "piccolo.cfg");
    }
    if (app->files.core_options_unreadable)
    {
        settings_error_files_add(app, "core_options.cfg");
    }
    if (app->files.input_config_unreadable)
    {
        settings_error_files_add(app, "input.cfg");
    }
    if (app->files.recent_unreadable)
    {
        settings_error_files_add(app, "recent.cfg");
    }
    if (app->files.last_used_unreadable)
    {
        settings_error_files_add(app, "last_used.cfg");
    }
    if (app->files.settings_error_files[0] != '\0')
    {
        app->files.settings_error_open = true;
    }
}

void save_settings(App* app)
{
    // Every write of piccolo.cfg comes through here. A file that exists but could not be read
    // left the settings at their defaults: saving them would replace the user's file (the
    // rename succeeds even when the old file was unreadable).
    if (app->files.settings_unreadable)
    {
        return;
    }
    if (app->settings.dirty && !app->files.settings_path.empty())
    {
        piccolo_settings_save(&app->settings, app->files.settings_path.c_str());
    }
}

// Every loop: settings changed anywhere (SETTINGS, INPUT, QUICK MENU, the
// browser's page, another device) are saved once the changes stop (a slider
// makes many), so a crash doesn't lose them (Andrés, 2026-12-23).
void save_changed_settings(App* app)
{
    constexpr uint64_t SAVE_DELAY_MS = 1000;
    if (!app->settings.dirty)
    {
        app->files.settings_save_ms = 0;
        return;
    }
    uint64_t now = SDL_GetTicks();
    if (app->files.settings_seen != app->settings.revision)
    {
        app->files.settings_seen = app->settings.revision;
        app->files.settings_save_ms = now + SAVE_DELAY_MS;
    }
    if (app->files.settings_save_ms != 0 && now >= app->files.settings_save_ms)
    {
        app->files.settings_save_ms = 0;   // a save that fails waits for the next change
        save_settings(app);
    }
}

std::string content_file(const char* content_path)
{
    std::string archive;
    std::string inside;
    return archive_split_path(content_path, &archive, &inside) ? archive : std::string(content_path);
}

// The core/game layers follow what runs: core = the core's short name,
// game = the content file's name (the same names the save files use).
const char* running_folder_name(const App* app)
{
    const std::string* section = &app->files.option_store.directory_section;
    size_t at = section->find("/dir:");
    return at != std::string::npos ? section->c_str() + at + 5 : "";
}

void update_settings_context(App* app)
{
    app->game.core_name[0] = '\0';
    app->game.game_name[0] = '\0';
    const LibretroHost* host = app->session.host;
    if (core_session_running(&app->session))
    {
        libretro_core_short_name(host->core_path, app->game.core_name, sizeof(app->game.core_name));
        if (host->content_path[0] != '\0')
        {
            host_fs_stem(host->content_path, app->game.game_name, sizeof(app->game.game_name));
        }
    }
    // The folder as the core options name it (core_options_store.h).
    const char* folder = app->game.game_name[0] != '\0' ? running_folder_name(app) : "";
    settings_set_context(&app->settings, app->game.core_name, app->game.game_name, folder);
    level_widget_rebase(&app->picture.levels);   // its VOLUME isn't a change the player made
}

void save_core_options(App* app)
{
    // The options store only: core_options.cfg unreadable at start left it empty, and saving it
    // would replace the user's file. The cache below is rebuilt by the cores and stays free.
    if (app->files.option_store.dirty && !app->files.option_store_path.empty() && !app->files.core_options_unreadable)
    {
        core_options_store_save(&app->files.option_store, app->files.option_store_path.c_str());
    }
    // The cache right away: a core that crashes later can still be cleaned.
    if (app->files.option_cache.dirty && !app->files.option_cache_path.empty())
    {
        core_options_cache_save(&app->files.option_cache, app->files.option_cache_path.c_str());
    }
}

// The quick menu or the options manager closed: what was changed there in
// the core options is written now. (While they are open it waits, so an
// option that crashes the core at once is not kept.)
void save_after_options_windows(App* app)
{
    bool open = app->settings_state.core_options_manager ||
                (app->modes.quick_menu.open && app->modes.quick_menu.config_used);
    if (app->files.options_window_was_open && !open)
    {
        save_core_options(app);
        save_settings(app);   // a port's DEVICE (CONTROLS)
    }
    app->files.options_window_was_open = open;
}

// --- AUTO latency, learned per core -----------------------------------------

// AUTO latency per core: a game starts its automatic target where this core
// ended last time, and where it goes is recorded as it moves (saved with the
// other state: at each game start and on quit).
// A learned AUTO latency at or above this is taken for an anomaly, not this
// core's need, and learned again (AUTO settles around 50 ms on the RK3588,
// 112 ms at worst without GameMode).
constexpr uint32_t LEARNED_LATENCY_ANOMALY_MS = 120;

void apply_learned_latency(App* app)
{
    AudioOutputConfig* config = &app->session.audio_config;
    if (!game_running(app) || !config->automatic_latency || app->game.core_name[0] == '\0')
    {
        app->files.learned_for_start = 0;   // read again if AUTO comes back
        return;
    }
    if (app->files.learned_for_start != app->files.game_starts)
    {
        // This game's start value, read once (the same for the whole game:
        // a new start value restarts the target).
        app->files.learned_for_start = app->files.game_starts;
        const char* value = settings_file_get(&app->files.audio_learned, "", app->game.core_name);
        long ms = value != nullptr ? std::strtol(value, nullptr, 10) : 0;
        app->files.learned_start_ms = ms > 0 && ms <= static_cast<long>(RATE_CONTROL_MAX_TARGET_MS) ? static_cast<uint32_t>(ms) : 0;
        if (app->files.learned_start_ms >= LEARNED_LATENCY_ANOMALY_MS)
        {
            // An anomaly (a session that struggled: a heavy shader in a debug
            // build, a busy machine): learned again from AUTO's own start.
            SDL_Log("Audio latency: learned %u ms for %s ignored (%u ms or more), learning again",
                    app->files.learned_start_ms, app->game.core_name, LEARNED_LATENCY_ANOMALY_MS);
            app->files.learned_start_ms = 0;
        }
        app->files.learned_recorded_ms = app->files.learned_start_ms;
    }
    if (app->files.learned_start_ms > 0)
    {
        config->latency_ms = app->files.learned_start_ms;
    }

    const AudioOutput* audio = &app->session.audio;
    if (audio->stream == nullptr || !audio->rate.automatic)
    {
        return;
    }
    uint32_t now = static_cast<uint32_t>(audio->rate.target_ms + 0.5);
    if (now != app->files.learned_recorded_ms)
    {
        char number[16] = {};
        std::snprintf(number, sizeof(number), "%u", now);
        settings_file_set(&app->files.audio_learned, "", app->game.core_name, number);
        app->files.learned_recorded_ms = now;
        app->files.audio_learned_dirty = true;
    }
}

void save_learned_latency(App* app)
{
    if (app->files.audio_learned_dirty && !app->files.audio_learned_path.empty())
    {
        settings_file_save(&app->files.audio_learned, app->files.audio_learned_path.c_str(),
                           "piccolo: automatic audio latency learned per core (ms)");
        app->files.audio_learned_dirty = false;
    }
}

// --- The running marker (SAFE START) ----------------------------------------

// settings/running.cfg: a game session is on (written before the core
// loads, so a crash while loading is noticed too).
void write_running_marker(App* app)
{
    if (app->files.running_marker_path.empty())
    {
        return;
    }
    SettingsFile file = {};
    settings_file_set(&file, "", "core", app->files.marker_core_path.c_str());
    settings_file_set(&file, "", "content", app->files.marker_content_path.c_str());
    settings_file_set(&file, "", "options_changed", app->files.marker_options_changed ? "true" : "false");
    app->files.marker_written = settings_file_save(&file, app->files.running_marker_path.c_str(),
                                             "piccolo: a game is running (removed when it ends properly)");
}

// The session ended properly.
void remove_running_marker(App* app)
{
    if (app->files.marker_written)
    {
        SDL_RemovePath(app->files.running_marker_path.c_str());
        app->files.marker_written = false;
    }
    app->files.marker_options_changed = false;
}

// At launch: a marker left behind means the last session didn't end.
void check_running_marker(App* app)
{
    SettingsFile file = {};
    if (app->files.running_marker_path.empty() || !host_fs_exists(app->files.running_marker_path.c_str()) ||
        !settings_file_load(&file, app->files.running_marker_path.c_str()))
    {
        return;
    }
    const char* core_path = settings_file_get(&file, "", "core");
    const char* changed = settings_file_get(&file, "", "options_changed");
    char core[256] = {};
    if (core_path != nullptr && libretro_core_short_name(core_path, core, sizeof(core)))
    {
        app->files.crashed_core = core;
        app->files.crashed_after_options = changed != nullptr && std::strcmp(changed, "true") == 0;
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The last session with %s didn't end properly%s", core,
                    app->files.crashed_after_options ? " (its options had been changed)" : "");
    }
}

// Ask before starting the core whose last session didn't end, when it has
// stored options (with none there's nothing to choose).
bool needs_safe_start(App* app, const FilePickerChoice* choice)
{
    char core[256] = {};
    if (app->files.crashed_core.empty() || !libretro_core_short_name(choice->core_path, core, sizeof(core)) ||
        app->files.crashed_core != core)
    {
        return false;
    }
    std::vector<std::string> sections;
    core_options_store_sections_of(&app->files.option_store, core, &sections);
    if (sections.empty())
    {
        app->files.crashed_core.clear();
        return false;
    }
    return true;
}

// --- The CONTINUE card's records (continue.cfg) -----------------------------

// A game was closed: its record kept (and written) for its card.
void continue_record_closed(App* app, const ContinueRecord* record)
{
    continue_records_put(&app->files.continue_records, record);
    continue_panel_records_changed(&app->continue_card.panel);
    if (!app->files.continue_path.empty())
    {
        continue_records_save(&app->files.continue_records, app->files.continue_path.c_str());
    }
}

// --- Frame delays found per game (frame_delay.cfg) --------------------------

// This game's section in frame_delay.cfg: "core/game" ("core" without content).
std::string frame_delay_section(const App* app)
{
    std::string section = app->game.core_name;
    if (app->game.game_name[0] != '\0')
    {
        section += "/";
        section += app->game.game_name;
    }
    return section;
}

void save_frame_delay_file(App* app)
{
    if (!app->files.frame_delay_saved_path.empty())
    {
        settings_file_save(&app->files.frame_delay_saved, app->files.frame_delay_saved_path.c_str(),
                           "piccolo: automatic frame delay found per game (ms)");
    }
}

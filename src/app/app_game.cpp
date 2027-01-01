// A game's life: starting it (from a file, a menu, another device), its
// pause, and the actions on it while it runs.

#include "app_game.h"

#include "app.h"
#include "app_settings.h"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "archive.h"
#include "audio_output.h"
#include "content_archive.h"
#include "content_cache.h"
#include "core_session.h"
#include "frame_delay.h"
#include "host_fs.h"
#include "libretro_input.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "platform.h"
#include "remap_prompt.h"
#include "rewind_setup.h"
#include "settings.h"
#include "ui_mode.h"

#include "app_files.h"
#include "app_guest.h"
#include "app_join.h"
#include "app_rollback.h"
#include "app_menus.h"
#include "app_shaders.h"
#include "app_states.h"
#include "app_ui_modes.h"

// --- What runs, and telling the player --------------------------------------

bool game_running(const App* app)
{
    return core_session_running(&app->session);
}

// The running core asked for a string (TEXT): its box is up, the game paused.
bool text_input_pending(const App* app)
{
    return game_running(app) && app->session.host->text_input.mode == RETRO_EXT_TEXT_INPUT_TEXT;
}

// A message for the player: a HUD card for a few seconds (message_widget.h).
// (The name is the status line's, which these went to before.)
void set_status(App* app, const char* text)
{
    message_widget_post(&app->game.messages, text, SDL_GetTicks());
}

// What the core session reports after an action (a state saved, a game
// started): its failures always; its successes only when `announce` (a state
// saved or loaded, from anywhere; not a game that starts, which is seen).
const char* session_message(App* app)
{
    Str id = {};
    if (app->session.message_key[0] != '\0' && piccolo_text_find(app->session.message_key, &id))
    {
        return piccolo_text(&app->strings, id);
    }
    return app->session.message;
}

void report_session(App* app, bool ok, bool announce)
{
    if (!ok || announce)
    {
        set_status(app, session_message(app));
    }
}

// --- Pause ------------------------------------------------------------------

// The USER pause cause (the PAUSE hotkey, QUICK MENU's PAUSE, GAME > PAUSE):
// only the player lifts it. Paused, the PAUSE icon says so; lifted, PLAY
// shows a moment (no message: testing round 3).
void toggle_user_pause(App* app)
{
    if (!game_running(app) || app_rollback_host_decides(app, true))
    {
        return;
    }
    app->ui.user_paused = !app->ui.user_paused;
    if (!app->ui.user_paused)
    {
        app->game.resumed_ms = SDL_GetTicks();
    }
}

// The game pauses for the causes ui_derive() finds (ui_mode.h), and its
// queued audio is dropped so resuming doesn't play stale sound.
void update_pause(App* app)
{
    app->ui_derived = app_derive(app);
    // A ROLLBACK guest never pauses on its own (its menus, its window behind):
    // the host's pause stands both, and the guest is told of it.
    bool pause = game_running(app) && app->ui_derived.pause != 0 && !app_rollback_host_decides(app, false);
    rollback_play_set_paused(&app->rollback.play, pause);
    if (pause && !app->session.paused)
    {
        audio_output_clear(&app->session.audio);
    }
    app->session.paused = pause;

    // SDL blocks the screensaver; let it through while nothing plays, if allowed.
    bool allow = settings_get_bool(&app->settings, PICCOLO_SCREENSAVER_WHEN_PAUSED) && (!game_running(app) || pause);
    if (allow != app->game.screensaver_allowed)
    {
        app->game.screensaver_allowed = allow;
        if (allow)
        {
            SDL_EnableScreenSaver();
        }
        else
        {
            SDL_DisableScreenSaver();
        }
    }
}

// --- A game ends ---------------------------------------------------------------

// The running game is about to stop (CLOSE GAME, another game taking its
// place, QUIT), or the core just shut down by itself: what is kept of it.
// Before the core stops, so its state can still be saved, and BEFORE
// update_settings_context, so everything lands in this game's own layers.
void app_game_ending(App* app)
{
    guest_netplay_game_ending(app);   // a netplay room's game off the network before the core goes
    app_join_game_ending(app);        // ...and a joined room's: its host is told
    app_second_stop_all(app, "the game is ending");   // between game frames: they stand at a frame edge
    app_second_close_kept(app);
    shader_check_end(app);
    app->input_state.forward_latch.on = false;   // FAST FORWARD left on: for this game only
    save_core_options(app);
    if (game_running(app))
    {
        save_state_on_exit(app);
    }
}

// What was moved or shown by hand, for the game that ran only: the touch
// controls shown or hidden, and where the remapper was.
static void forget_by_hand(App* app)
{
    touch_device_forget(&app->input_state.touch_device);
    remapper_forget_places(&app->input_state.remapper);
}

// The core has stopped and no other game follows (CLOSE GAME, the core shut
// down by itself): nothing of the game stays, and MAIN MENU has the screen.
void app_game_ended(App* app)
{
    app_second_stop_all(app, "the game ended");   // (the core may have shut down by itself)
    app_second_close_kept(app);
    app->game.running_core_file[0] = '\0';
    drop_undos(app);
    remove_running_marker(app);   // a proper end
    update_settings_context(app);
    forget_by_hand(app);
    ui_game_stopped(&app->ui);
    ui_follow_changes(app);
}

// SCOPED SAVES, read at each start: a change counts from the next game.
static SavesScope saves_scope(const App* app)
{
    const char* value = settings_get(&app->settings, PICCOLO_SAVES_SCOPE, nullptr);
    if (value != nullptr && std::strcmp(value, "off") == 0)
    {
        return SavesScope::off;
    }
    if (value != nullptr && std::strcmp(value, "folder") == 0)
    {
        return SavesScope::folder;
    }
    if (value != nullptr && std::strcmp(value, "game") == 0)
    {
        return SavesScope::game;
    }
    return SavesScope::core;
}

// The emulated device on each port, as kept for this core (or game); the
// core's own when it doesn't list the kept one (the plain joypad until another
// is chosen). The remaps made while such a core played as a RetroPad go along.
static void plug_port_devices(App* app)
{
    LibretroHost* host = app->session.host;
    for (unsigned port = 0; port < LIBRETRO_MAX_PORTS; port++)
    {
        int32_t kept = settings_get_int(&app->settings, PICCOLO_INPUT_PORT_DEVICES[port]);
        unsigned device = kept >= 0 ? libretro_input_port_device(&host->input_info, port, static_cast<unsigned>(kept))
                                    : host->port_devices[port];
        if (device != host->port_devices[port])
        {
            libretro_host_set_port_device(host, port, device);
        }
    }
    unsigned own = libretro_input_port_device(&host->input_info, 0, RETRO_DEVICE_JOYPAD);
    if (own != RETRO_DEVICE_JOYPAD)
    {
        input_core_profiles_move(&app->input, app->game.core_name, RETRO_DEVICE_JOYPAD, own);
    }
}

// --- Starting a game --------------------------------------------------------

// Files extracted from zip / 7z archives (content_cache.h) are kept up to
// this much: room for several disc images, small next to what the games
// themselves take. Trimmed after each game starts.
constexpr uint64_t PICCOLO_CONTENT_CACHE_MAX_BYTES = 4ull * 1024ull * 1024ull * 1024ull;

// True if the game started (false also when it waits for SAFE START).
bool start_game(App* app, const FilePickerChoice* choice)
{
    // The last session didn't end (check_running_marker): no AUTO state for
    // the first start after it, in case loading it was the crash (SAFE START
    // only asks for a core with stored options).
    bool after_crash = !app->files.crashed_core.empty();
    if (!app->files.safe_start_confirmed && needs_safe_start(app, choice))
    {
        app->files.safe_start_pending = *choice;
        app->files.safe_start_open = true;   // started (or not) when it's answered
        return false;
    }
    // No resume after HARD RESET (the point is starting over) nor after a
    // crash (SAFE START or not).
    bool resume = !app->savestates.resume_skip && !app->files.safe_start_confirmed && !after_crash;
    app->savestates.resume_skip = false;
    app->files.safe_start_confirmed = false;
    bool same_game = app->files.marker_core_path == choice->core_path && app->files.marker_content_path == choice->content_path;
    if (game_running(app) && !same_game)   // (a HARD RESET keeps them)
    {
        forget_by_hand(app);
    }
    app_game_ending(app);   // the previous game, if any, while its settings are current
    remove_running_marker(app);   // it ended properly
    save_learned_latency(app);   // what the previous game learned
    app->files.game_starts++;
    auto_frame_delay_reset(&app->picture.auto_delay);   // each game finds its own
    app->savestates.quick_slot_stale = true;   // the new game's own quick slot
    drop_undos(app);                // the previous game's
    dvr_widget_new_game(&app->game.dvr);   // the DVR's replace question is asked again
    app->files.marker_core_path = choice->core_path;
    app->files.marker_content_path = choice->content_path;
    write_running_marker(app);
    app->session.saves_scope = saves_scope(app);
    // Who plays here, for cores that name the console after its player
    // (melonDS DS: also its MAC address, so linked consoles tell each other apart).
    std::snprintf(app->session.username, sizeof(app->session.username), "%s", app_user_name(app));
    bool started = core_session_start(&app->session, &app->shell, choice->core_path, choice->content_path);
    update_settings_context(app);
    // Its save file there but unreadable (permissions): the game runs as new
    // and the host never writes over the file this session; said below.
    bool save_unreadable = started && std::strcmp(app->session.message_key, CORE_SESSION_KEY_SAVE_UNREADABLE) == 0;
    if (started)
    {
        rewind_setup_start(&app->game.rewind, &app->session, &app->settings);   // the game's REWIND settings
        remap_prompt_game_started(&app->input_state.remap_prompt);   // nothing asked yet for this game
        app_link_ui_game_changed(app);   // the link cable's card asks again
        plug_port_devices(app);
        if (resume)
        {
            resume_state_on_start(app);
        }
        if (save_unreadable)
        {
            set_status(app, piccolo_text(&app->strings, Str::status_save_unreadable));
        }
    }
    if (!started)
    {
        remove_running_marker(app);   // failed cleanly: not a crash
        if (!game_running(app))
        {
            app->game.running_core_file[0] = '\0';   // the failed start replaced the previous game
        }
    }
    if (started)
    {
        app->files.crashed_core.clear();   // answered (or not this core's turn): it runs again
        app->game.played_with_gamepad = false;   // what plays this game is seen again
        ui_game_started(&app->ui);   // straight into the game, everything closed
        ui_follow_changes(app);
        std::snprintf(app->files.last_core, sizeof(app->files.last_core), "%s", choice->core_path);
        std::snprintf(app->game.running_core_file, sizeof(app->game.running_core_file), "%s", host_fs_file_name(choice->core_path));
        if (choice->content_path[0] != '\0')
        {
            // The folder of the file, for the next LOAD GAME.
            std::snprintf(app->files.last_folder, sizeof(app->files.last_folder), "%s", choice->content_path);
            char* slash = std::strrchr(app->files.last_folder, '/');
            if (slash != nullptr && slash != app->files.last_folder)
            {
                *slash = '\0';
            }
        }
        save_last_used(app);
        remember_recent(app, choice->core_path, choice->content_path);
        // Files extracted from archives: keep the cache bounded, never
        // touching the game that just started.
        std::vector<std::string> open_games = {app->session.host->content_path};
        content_cache_trim(app->session.cache_directory, PICCOLO_CONTENT_CACHE_MAX_BYTES, &open_games);
    }
    report_session(app, started, false);   // "Running ..." isn't news: the game shows
    return started;
}

// The first core in the catalog that takes `path` (by its extension), or nullptr.
static const CoreCatalogEntry* core_for_file(const App* app, const char* path)
{
    for (int32_t i = 0; i < app->game.catalog.count; i++)
    {
        if (libretro_core_info_accepts(&app->game.catalog.entries[i].info, path))
        {
            return &app->game.catalog.entries[i];
        }
    }
    return nullptr;
}

// The folder a content path is in, by name ("games" for
// ".../games/Tetris.gb" and ".../games/gb.zip#Tetris.gb"): SCOPED SAVES'
// folder layer, as core_session.cpp names it.
static std::string content_folder_name(const char* content_path)
{
    std::string path = content_file(content_path);
    size_t end = path.find_last_of('/');
    if (end == std::string::npos || end == 0)
    {
        return "";
    }
    size_t start = path.find_last_of('/', end - 1);
    start = start == std::string::npos ? 0 : start + 1;
    return path.substr(start, end - start);
}

// The save file `choice`'s start reads (and writes): the host's name for it
// (libretro_host_set_memory_files), <saves>/<SCOPED SAVES' folder>/<game>.srm
// with this start's SAVES and SCOPED SAVES. "" when saves aren't kept. The
// browser's join panel puts the save it was given there before the start.
static std::string start_save_path(const App* app, const FilePickerChoice* choice)
{
    char core[256] = {};
    char game[LIBRETRO_PATH_MAX] = {};
    if (app->session.saves_directory[0] == '\0' || choice->content_path[0] == '\0' ||
        !libretro_core_short_name(choice->core_path, core, sizeof(core)) ||
        !content_archive_game_name(choice->content_path, game, sizeof(game)) || game[0] == '\0')
    {
        return "";
    }
    std::string folder = content_folder_name(choice->content_path);
    std::string saves_folder = core_session_saves_folder(saves_scope(app), core, folder.c_str(), game);
    std::string path = app->session.saves_directory;
    if (!saves_folder.empty())
    {
        path += "/" + saves_folder;
    }
    return path + "/" + game + ".srm";
}

bool app_open_locked_picker(App* app, const char* folder, const char* core_path, const char* title_end)
{
    FilePicker* picker = &app->settings_state.picker;
    std::vector<std::string> game_folders;
    piccolo_settings_game_folders(&app->settings, &game_folders);
    file_picker_open(picker, &app->game.catalog, folder, core_path, &game_folders);
    if (app->phone_ui)
    {
        file_picker_on_page(picker);
    }
    char title[128] = {};
    std::snprintf(title, sizeof(title), "%s · %s", piccolo_text(&app->strings, Str::picker_title), title_end);
    if (!file_picker_lock_core(picker, &app->game.catalog, core_path, title))
    {
        picker->open = false;
        return false;
    }
    return true;
}

// A file the page opened (app_loop_on_open, the browser): kept in
// <piccolo>/games (so RECENT finds it again after a reload), then started
// with the first core that takes its extension, like LOAD GAME would.
void app_open_file(void* data, const char* path)
{
    App* app = static_cast<App*>(data);
    std::string kept = app->paths.root.empty() ? std::string(path) : app->paths.root + "/games/" + host_fs_file_name(path);
    if (kept != path)
    {
        std::string folder = app->paths.root + "/games";
        if (!host_fs_make_directories(folder.c_str()) || !host_fs_copy(path, kept.c_str()))
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Can't keep %s in %s: playing it from where it is", path,
                         folder.c_str());
            kept = path;
        }
    }
    // The file itself, or (a zip / 7z) the first file inside that a core takes:
    // "<archive>#<inside>", the path LOAD GAME gives for a file in an archive.
    std::string content = kept;
    const CoreCatalogEntry* core = core_for_file(app, kept.c_str());
    if (core == nullptr && archive_format(kept.c_str()) != ArchiveFormat::none)
    {
        std::vector<ArchiveEntry> entries;
        archive_list(kept.c_str(), &entries);   // failure: logged
        for (size_t i = 0; i < entries.size() && core == nullptr; i++)
        {
            if (!entries[i].is_directory)
            {
                core = core_for_file(app, entries[i].name.c_str());
                content = kept + "#" + entries[i].name;
            }
        }
    }
    app->web.shell.opened_save.clear();
    if (core == nullptr)
    {
        set_status(app, piccolo_text(&app->strings, Str::status_no_core_for_file));
        return;
    }
    app->game.pending_start = FilePickerChoice{};
    core_catalog_path(&app->game.catalog, core, app->game.pending_start.core_path, sizeof(app->game.pending_start.core_path));
    std::snprintf(app->game.pending_start.content_path, sizeof(app->game.pending_start.content_path), "%s", content.c_str());
    app->game.has_pending_start = true;   // started at the top of the next frame, like LOAD GAME
    if (PICCOLO_BROWSER)
    {
        app->web.shell.opened_save = start_save_path(app, &app->game.pending_start);
    }
}

// The actions on the running game that the GAME menu and QUICK MENU share,
// each in one place. Where the UI goes afterwards is the caller's: the
// menu goes back to the game, QUICK MENU may stay.

// SOFT RESET: the core's own reset (the console's reset button), said with a
// card wherever it was asked (Andrés, 2026-12-23).
bool soft_reset(App* app)
{
    if (!game_running(app))
    {
        return false;
    }
    if (!app_rollback_reset(app))
    {
        if (app_rollback_host_decides(app, true))
        {
            return false;
        }
        libretro_host_reset(app->session.host);
    }
    set_status(app, piccolo_text(&app->strings, Str::status_reset));
    return true;
}

// HARD RESET: the core and the game loaded again, as LOAD GAME would load
// them (the same files the game was started from), at the top of the next
// loop (see pending_start). The start stops the running game first.
bool hard_reset(App* app)
{
    if (!game_running(app) || app->game.has_pending_start)
    {
        return false;
    }
    app->game.pending_start = FilePickerChoice{};
    std::snprintf(app->game.pending_start.core_path, sizeof(app->game.pending_start.core_path), "%s",
                  app->files.marker_core_path.c_str());
    std::snprintf(app->game.pending_start.content_path, sizeof(app->game.pending_start.content_path), "%s",
                  app->files.marker_content_path.c_str());
    app->game.has_pending_start = true;
    app->savestates.resume_skip = true;   // starting over: no AUTO state (it's still saved as the game stops)
    return true;
}

// CLOSE GAME: at the top of the next loop (the game's texture may be in this
// frame already).
void close_game(App* app)
{
    if (game_running(app))
    {
        app->game.pending_close_game = true;
    }
}

// --- MEASURE AGAIN ----------------------------------------------------------

bool rewind_measure_possible(const App* app)
{
    CoreRewindState state = app->game.rewind.state;
    return game_running(app) && app->game.rewind.settings.mode == RewindMode::automatic &&
           (state == CoreRewindState::scrub || state == CoreRewindState::snapshots || state == CoreRewindState::measuring);
}

bool rewind_measuring(const App* app)
{
    return app->game.measure_until_ms != 0;
}

void rewind_measure_start(App* app)
{
    if (!rewind_measure_possible(app) || rewind_measuring(app))
    {
        return;
    }
    settings_reset(&app->settings, SettingLayer::game, PICCOLO_REWIND_KNOWN);
    save_settings(app);
    rewind_setup_start(&app->game.rewind, &app->session, &app->settings);   // a new history, measured
    if (app->game.rewind.state != CoreRewindState::measuring)
    {
        return;   // a core AUTO never measures (its states aren't whole)
    }
    cancel_grabs(app);
    app->game.measure_until_ms = SDL_GetTicks() + REWIND_MEASURE_MS;
    SDL_Log("Rewind: MEASURE AGAIN");
}

void rewind_measure_update(App* app)
{
    if (!rewind_measuring(app))
    {
        return;
    }
    if (SDL_GetTicks() < app->game.measure_until_ms && game_running(app) && !app->game.android_background)
    {
        return;
    }
    app->game.measure_until_ms = 0;
    release_input(app);   // what's held now doesn't press anything in the menu that comes back
    SDL_Log("Rewind: MEASURE AGAIN is over%s", app->game.rewind.state == CoreRewindState::measuring ? ", not decided yet" : "");
}

// PORT MANAGER (TOOLS, the page pad's DEVICES), as its hotkey
// opens it (Andrés, 2026-11-27: the widget, not INPUT). Only with a game and
// ports to show.
void open_controllers(App* app)
{
    if (game_running(app) && app->input_state.ports_widget.port_count > 0)
    {
        app_open_widget(app, UiLayer::ports);
    }
}

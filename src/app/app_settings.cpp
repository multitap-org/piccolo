// The glue of SETTINGS, CORE OPTIONS and CORES: what the windows show,
// from the App, and what their choices change.

#include "app_settings.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "app_loop.h"
#include "app_menus.h"
#include "app_shell.h"
#include "audio_output.h"
#include "core_index.h"
#include "core_rewind.h"
#include "core_session.h"
#include "dvr_widget.h"
#include "frame_delay.h"
#include "frame_timing.h"
#include "game_mode.h"
#include "image_window.h"
#include "libretro_host.h"
#include "net_access.h"
#include "net_caps_ui.h"
#include "net_noise.h"
#include "net_service.h"
#include "net_share_link.h"
#include "net_trust.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "rewind_setup.h"
#include "piccolo_version.h"
#include "retro_ui.h"   // retro_ui_console
#include "settings.h"
#include "video_output.h"
#include "video_texture.h"

#include "app_files.h"
#include "app_game.h"
#include "app_net.h"
#include "app_pair.h"
#include "app_picture.h"
#include "app_share.h"
#include "app_ui.h"

// --- Choosing a folder ------------------------------------------------------

// A folder field or GAME FOLDERS' "+" in SETTINGS: CHOOSE FOLDER, starting
// at the folder the setting has (or the default one, or the first game
// folder).
static void choose_folder_start(App* app, const char* key)
{
    if (key == nullptr)
    {
        return;
    }
    std::vector<std::string> game_folders;
    piccolo_settings_game_folders(&app->settings, &game_folders);
    // Not set: where the default is (what the empty field shows).
    const char* start = settings_get_text(&app->settings, key);
    if (start[0] == '\0' && std::strcmp(key, PICCOLO_PATH_CORES) == 0)
    {
        start = app->paths.cores.c_str();
    }
    else if (start[0] == '\0' && std::strcmp(key, PICCOLO_PATH_SYSTEM) == 0)
    {
        start = app->paths.system.c_str();
    }
    else if (start[0] == '\0' && std::strcmp(key, PICCOLO_PATH_SAVES) == 0)
    {
        start = app->paths.saves.c_str();
    }
    else if (start[0] == '\0' && std::strcmp(key, PICCOLO_PATH_STATES) == 0)
    {
        start = app->paths.states.c_str();
    }
    else if (start[0] == '\0' && std::strcmp(key, PICCOLO_PATH_SCREENSHOTS) == 0)
    {
        start = app->paths.screenshots.c_str();
    }
    app->settings_state.choose_folder_key = key;
    file_picker_open_folder(&app->settings_state.picker, start, &game_folders);
    if (app->phone_ui)
    {
        file_picker_on_page(&app->settings_state.picker);
    }
}

static bool is_game_folder_key(const char* key, uint32_t* slot)
{
    for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        if (std::strcmp(key, PICCOLO_PATH_GAMES[i]) == 0)
        {
            *slot = i;
            return true;
        }
    }
    return false;
}

void choose_folder_done(App* app, const FilePickerChoice* picked)
{
    const char* key = app->settings_state.choose_folder_key;
    app->settings_state.choose_folder_key = nullptr;
    if (key == nullptr)
    {
        return;
    }
    uint32_t wanted = 0;
    if (!is_game_folder_key(key, &wanted))
    {
        settings_set(&app->settings, SettingLayer::global, key, picked->content_path);
    }
    else
    {
        // Into that row, or the first empty one: the slots have no gaps, and
        // a row may have been removed while the picker was open.
        uint32_t slot = 0;
        while (slot < wanted && settings_get_text(&app->settings, PICCOLO_PATH_GAMES[slot])[0] != '\0')
        {
            slot++;
        }
        for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
        {
            if (i != slot &&
                std::strcmp(settings_get_text(&app->settings, PICCOLO_PATH_GAMES[i]), picked->content_path) == 0)
            {
                return;   // already in the list
            }
        }
        settings_set(&app->settings, SettingLayer::global, PICCOLO_PATH_GAMES[slot], picked->content_path);
    }
    if (!app->settings_state.settings_window.open)
    {
        apply_folders(app);
        save_settings(app);   // SETTINGS closed (and saved) while the folder was being chosen
    }
}

// --- SETTINGS ---------------------------------------------------------------

void refresh_audio_devices(App* app)
{
    audio_output_list_devices(&app->settings_state.audio_devices);
    app->settings_state.audio_device_pointers.clear();
    for (size_t i = 0; i < app->settings_state.audio_devices.size(); i++)
    {
        app->settings_state.audio_device_pointers.push_back(app->settings_state.audio_devices[i].c_str());
    }
}

// What IMAGE SETTINGS gets from the rest: the game's room, pass 0.
void image_settings_place(const App* app, ImageWindowState* state)
{
    state->controls_available = app->shaders.library.loaded || app->shell.api == GpuApi::gl;
    if (!adjust_panel_room(app, &state->game_width, &state->game_height))
    {
        state->game_width = 0.0f;
        state->game_height = 0.0f;
    }
}

// What the rewind does now, beside REWIND and MEMORY (SETTINGS > GENERAL, the
// window and the web page): settings_state.rewind_note and rewind_memory.
void settings_rewind_notes(App* app)
{
    dvr_widget_note(&app->game.rewind, &app->strings, app->settings_state.rewind_note, sizeof(app->settings_state.rewind_note));
    const char* memory = settings_get(&app->settings, PICCOLO_REWIND_MEMORY, nullptr);
    app->settings_state.rewind_memory[0] = '\0';
    if (memory != nullptr && std::strcmp(memory, "auto") == 0)
    {
        std::snprintf(app->settings_state.rewind_memory, sizeof(app->settings_state.rewind_memory), "%llu MB",
                      static_cast<unsigned long long>(rewind_setup_memory_megabytes(0, SDL_GetSystemRAM())));
    }
    // The mode the running game records in now: "CONTINUOUS",
    // on REWIND's own line (Andrés, 2026-12-02). Measuring or
    // no savestates: that note instead.
    if (game_running(app) && (app->game.rewind.state == CoreRewindState::off ||
                              app->game.rewind.state == CoreRewindState::scrub ||
                              app->game.rewind.state == CoreRewindState::snapshots))
    {
        Str mode = Str::value_rewind_off;
        if (app->game.rewind.state == CoreRewindState::scrub)
        {
            mode = Str::value_rewind_scrub;
        }
        else if (app->game.rewind.state == CoreRewindState::snapshots)
        {
            mode = Str::value_rewind_snapshots;
        }
        std::snprintf(app->settings_state.rewind_note, sizeof(app->settings_state.rewind_note), "%s", piccolo_text(&app->strings, mode));
    }
    // (Only AUTO needs it: the other values say the mode themselves.)
    const char* rewind_value = settings_get(&app->settings, PICCOLO_REWIND, nullptr);
    if (rewind_value == nullptr || std::strcmp(rewind_value, "auto") != 0)
    {
        app->settings_state.rewind_note[0] = '\0';
    }
}

// The latency in use, below AUDIO LATENCY (SETTINGS > LATENCY, the window and the
// web page). Text with numbers: the translated part, then the numbers.
void settings_audio_latency_note(const App* app, char* text, size_t size)
{
    const AudioOutput* audio = &app->session.audio;
    if (audio->stream == nullptr)
    {
        std::snprintf(text, size, "%s", piccolo_text(&app->strings, Str::audio_latency_no_game));
        return;
    }
    std::snprintf(text, size, "%s: %.0f MS%s, %s: %u MS", piccolo_text(&app->strings, Str::audio_latency_now),
                  audio->rate.target_ms, audio->rate.automatic ? " (AUTO)" : "",
                  piccolo_text(&app->strings, Str::audio_latency_minimum), audio->rate.floor_ms);
}

// What the running core does with RUN-AHEAD, below it (SETTINGS > LATENCY, the
// window and the web page).
void settings_run_ahead_note(const App* app, char* text, size_t size)
{
    const LibretroHost* host = app->session.host;
    if (!game_running(app))
    {
        std::snprintf(text, size, "%s", piccolo_text(&app->strings, Str::run_ahead_no_game));
    }
    else if (host->core_run_ahead_max == 0)
    {
        std::snprintf(text, size, "%s", piccolo_text(&app->strings, Str::run_ahead_none));
    }
    else
    {
        std::snprintf(text, size, "%s: %u (%s %u)", piccolo_text(&app->strings, Str::run_ahead_in_use),
                      libretro_host_run_ahead_applied(host), piccolo_text(&app->strings, Str::run_ahead_most),
                      host->core_run_ahead_max);
    }
}

// SETTINGS' state: its notes as text, IMAGE SETTINGS' picture, and the
// NETWORK tab (read under the network lock).
void settings_view(App* app, UiView* view, const AppUiFrame* frame)
{
    // Only the drawing reads this state, and settings_window_draw returns first while both
    // windows are closed: nothing to build, and no network lock taken for the NETWORK tab.
    // (The tab showing is only known after drawing, so the lock stays for "window open".)
    // (TOOLS > DEVICES reads the NETWORK tab's state: built for it too.)
    if (!app->settings_state.settings_window.open && !app->settings_state.settings_window.image_open &&
        !app->settings_state.net_window.devices_open)
    {
        return;
    }
    SettingsWindowNotes notes = {};
    // The NETWORK tab: its state is filled under the network lock, below.
    // FILE MANAGER's connection (our side): read in app_ui_update.
    const NetShareLinkStatus* link = frame->hosts_known ? &view->settings_hosts : nullptr;
    // Text with numbers: the translated part, then the numbers (no formats in translations).
    const char* window_label = piccolo_text(&app->strings, Str::section_window);
    char* window_size = view->settings_text.window_size;
    size_t window_size_max = sizeof(view->settings_text.window_size);
    if (app->window.target_width == 0)
    {
        std::snprintf(window_size, window_size_max, "%s: %s", window_label,
                      piccolo_text(&app->strings, Str::window_sized_when_running));
    }
    else if (app->window.target_scale > 0)
    {
        std::snprintf(window_size, window_size_max, "%s: %u X %u (X%u)", window_label, app->window.target_width,
                      app->window.target_height, app->window.target_scale);
    }
    else
    {
        std::snprintf(window_size, window_size_max, "%s: %u X %u", window_label, app->window.target_width,
                      app->window.target_height);
    }
    notes.window_size = window_size;
    Str present_wait = Str::present_wait_gl;
    if (app->shell.api == GpuApi::vulkan)
    {
        present_wait = app_shell_waits_for_screen(&app->shell) ? Str::present_wait_screen : Str::present_wait_gpu;
    }
    notes.present_wait = piccolo_text(&app->strings, present_wait);
    notes.audio_devices = app->settings_state.audio_device_pointers.data();
    notes.audio_device_count = static_cast<uint32_t>(app->settings_state.audio_device_pointers.size());
    settings_audio_latency_note(app, view->settings_text.audio_latency, sizeof(view->settings_text.audio_latency));
    notes.audio_latency = view->settings_text.audio_latency;
    settings_rewind_notes(app);
    notes.rewind_note = app->settings_state.rewind_note;
    notes.rewind_memory = app->settings_state.rewind_memory;
    // MEASURE AGAIN: while AUTO decides for the running game.
    notes.rewind_can_measure = rewind_measure_possible(app);
    Str game_mode = Str::game_mode_off;
    switch (app->game.game_mode.state)
    {
    case GameModeState::off:
        game_mode = Str::game_mode_off;
        break;
    case GameModeState::active:
        game_mode = Str::game_mode_active;
        break;
    case GameModeState::not_available:
        game_mode = Str::game_mode_not_available;
        break;
    case GameModeState::not_supported:
        game_mode = Str::game_mode_not_supported;
        break;
    }
    notes.game_mode = piccolo_text(&app->strings, game_mode);
    // AUTO's delay now, in FRAME DELAY's own greyed out field (Andrés,
    // 2026-12-20: "ese control deshabilitado indica el valor actual"). While
    // paused (this window pauses the game) it isn't applied: what's shown is
    // what resuming uses.
    const AutoFrameDelay* auto_delay = &app->picture.auto_delay;
    if (game_running(app) && app->session.timing.effective == TimingMode::vsync && auto_delay->started)
    {
        notes.frame_delay_auto_ms = static_cast<int32_t>(auto_delay->delay_ms);
    }
    settings_run_ahead_note(app, view->settings_text.run_ahead, sizeof(view->settings_text.run_ahead));
    notes.run_ahead = view->settings_text.run_ahead;
    notes.frame_delay_can_search = game_running(app) && app->session.timing.effective == TimingMode::vsync && !stream_delay_overrides(app);
    // The NETWORK tab reads the NetAccess: the network thread waits
    // meanwhile. The paired devices are copied (it's drawn without the lock).
    bool network_locked = app->net.running;
    if (network_locked)
    {
        net_service_lock(&app->net_service);
    }
    NetAccess* network_access = app->net.running ? &app->net_service.access : nullptr;
    net_window_state(&view->network, &app->settings, &app->strings, network_access, link, net_listen_failed_port(app),
                     net_discovery_failed_port(app),
                     app->net.fingerprint, &app->remote.speed_results,
                     net_internet_now(app),   // (ENABLE INTERNET DISCOVERY's switch counts)
                     net_app_kind_offers(NetAppKind::piccolo), net_app_kind_uses(NetAppKind::piccolo));
    if (network_locked)
    {
        net_service_unlock(&app->net_service);
    }
    view->network.identity_unreadable = app->net.identity_unreadable;
    settings_window_state(&view->settings, &app->settings_state.scope.layer, &app->settings, &app->strings, &app->paths,
                          app->game.core_name, app->game.game_name, &notes, &app->files.themes, &view->network);
    view->settings.ui_size = &app->ui_size_labels;
    view->settings.size_steps = &app->size_step_labels;
    view->settings.help_steps = &app->help_step_labels;
    view->settings.screen_rows = display_screen_rows(app->window.panel_differs);
    app_panel_strip(app, &view->settings.strip);   // the one panel: the level under it, MAIN MENU, SETTINGS, TOOLS
    image_settings_place(app, &view->settings.image);
    view->settings.image.quick_menu = app->settings_state.settings_window.image_in_quick_menu;
}

// SAVE THEME: into themes/ in piccolo's folder, then listed in CUSTOM THEME
// and piccolo's theme from now on.
void settings_save_theme(App* app, const char* name)
{
    if (app->paths.root.empty() ||
        !piccolo_themes_save(&app->settings, name, (app->paths.root + "/themes").c_str(), &app->files.themes))
    {
        set_status(app, piccolo_text(&app->strings, Str::ui_theme_save_failed));
        return;
    }
    app->settings_state.settings_window.theme.name = name;
    app->settings_state.settings_window.theme.custom = true;
    for (size_t i = 0; i < app->files.themes.size(); i++)
    {
        if (app->files.themes[i].custom && app->files.themes[i].name == name)
        {
            settings_set(&app->settings, SettingLayer::global, PICCOLO_UI_THEME,
                         piccolo_ui_theme_file_id(&app->files.themes[i]).c_str());
        }
    }
    save_settings(app);
}

// What was done in SETTINGS (its NETWORK tab under the network lock: it
// changes the NetAccess, pairing, levels, FORGET).
void settings_apply(App* app, const AppUiFrame* frame, SettingsWindowAction* action)
{
    // Closed and not just closed: the window gave no action, so there is nothing to apply (nor a
    // lock to take). The step that saves on closing below needs this frame's open or last
    // frame's open, so it still runs on the frame it closes.
    // TOOLS > DEVICES' presses come in SETTINGS' NETWORK action (one apply).
    bool open = app->settings_state.settings_window.open || app->settings_state.settings_window.image_open ||
                app->settings_state.net_window.devices_open;
    if (!open && !app->settings_state.settings_window_was_open)
    {
        return;
    }
    bool network_locked = app->net.running;
    if (network_locked)
    {
        net_service_lock(&app->net_service);
    }
    NetAccess* network_access = app->net.running ? &app->net_service.access : nullptr;
    // DEVICES names its devices by key: whatever the network thread changed
    // since drawing, a press reaches the device it was meant for (or none).
    NetShareLinkStatus link_status;
    NetShareLink* link = nullptr;
    if (frame->hosts_known)
    {
        net_share_link_status(&app->share.link, &link_status);
        link = &app->share.link;
    }
    settings_window_apply(action, &app->settings);   // SETTINGS saves on closing
    net_window_apply(&action->network, &app->settings, network_access, link, &link_status);
    if (network_locked)
    {
        net_service_unlock(&app->net_service);
    }
    // CONNECT on a paired device: FILE MANAGER opens, connected to it (the
    // only thing a connection to it is for here), across the internet
    // through BEACON SERVER as FILE MANAGER's own CONNECT does.
    if (action->network.connect && link != nullptr)
    {
        share_connect_paired(app, action->network.key);
    }
    if (action->network.regenerate_identity)
    {
        net_regenerate_identity(app);
    }
    choose_folder_start(app, action->choose_folder);
    if (action->search_frame_delay)
    {
        search_frame_delay_again(app);
    }
    if (action->rewind_measure_again)
    {
        rewind_measure_start(app);
    }
    if (action->save_theme)
    {
        settings_save_theme(app, action->save_theme_name.c_str());
    }

    // Closed (by its button or Esc): apply the folders and save.
    if (app->settings_state.settings_window_was_open && !open)
    {
        apply_folders(app);
        save_settings(app);
        save_core_options(app);
    }
    app->settings_state.settings_window_was_open = open;
}

// --- CORE OPTIONS and CORES -------------------------------------------------

// What the core options UI (CORE CONFIGURATION's options, the manager) shows this frame.
void core_options_state(App* app, CoreOptionsUiState* state)
{
    core_options_ui_state(state, &app->strings, &app->session, &app->files.option_store, &app->files.option_cache,
                          game_running(app) ? app->game.core_name : "", content_folder_name(app), app->game.game_name);
}

// TOOLS > CORES: the downloader is set up again on every open (unless it's
// busy), so a changed CORE SERVER or cores folder applies.
void open_cores_window(App* app)
{
    if (app->settings_state.core_updater.state == CoreUpdaterState::idle && !app->paths.root.empty())
    {
        const char* keys[CORE_UPDATER_MAX_KEYS] = {};
        int32_t key_count = core_updater_key_count();
        key_count = key_count < CORE_UPDATER_MAX_KEYS ? key_count : CORE_UPDATER_MAX_KEYS;
        for (int32_t i = 0; i < key_count; i++)
        {
            keys[i] = core_updater_key_hex(i);
        }
        std::string work = app->paths.cache + "/downloads";
        core_updater_init(&app->settings_state.core_updater, "piccolo/" PICCOLO_VERSION,
                          settings_get_text(&app->settings, PICCOLO_CORE_SERVER),
                          settings_get_bool(&app->settings, PICCOLO_CORE_SERVER_INSECURE), keys, key_count,
                          core_index_build_target(), app->game.cores_directory.c_str(), work.c_str());
    }
    cores_window_open(&app->settings_state.cores_window, &app->settings_state.core_updater, &app->settings_state.update_all);
}

// TESTING AID (Andrés, 2026-12-05: every theme captured quickly on the
// desktop): F12, when piccolo started with --testing, applies the next
// built-in theme as THEME's preset does, saves it, and says which.
void app_next_theme(App* app)
{
    RetroUiTheme theme = piccolo_settings_next_ui_theme(&app->settings);
    app->settings_state.settings_window.theme.name = piccolo_ui_theme_id(theme);
    app->settings_state.settings_window.theme.custom = false;
    save_settings(app);
    char text[96] = {};
    std::snprintf(text, sizeof(text), piccolo_text(&app->strings, Str::theme_next_status),
                  piccolo_text(&app->strings, piccolo_settings_ui_theme_name(theme)));
    set_status(app, text);
}

// Every loop, before core_session_update: the settings the session and the
// window's presents run with, and a streaming device's tuning over them.
void session_update_settings(App* app)
{
    app->session.timing.mode = piccolo_settings_timing(&app->settings);
    if (app->remote.headless.on)
    {
        // No presents (a hidden window gets no frame callbacks): the
        // Exact timer paces the core, frames only go to the stream.
        app->session.timing.mode = TimingMode::exact;
    }
    app->session.timing.catch_up = settings_get_bool(&app->settings, PICCOLO_VIDEO_CATCH_UP);
    app_shell_set_frames_in_flight(&app->shell, piccolo_settings_frames_in_flight(&app->settings));
    // RUN-AHEAD: the setting, or a streaming device's tuning (in memory
    // only) when it isn't "host's".
    {
        int32_t run_ahead = settings_get_int(&app->settings, PICCOLO_LATENCY_RUN_AHEAD);
        if (stream_delay_overrides(app))
        {
            run_ahead = app->remote.stream_tuning.run_ahead;
        }
        if (app->session.host != nullptr)
        {
            libretro_host_set_run_ahead(app->session.host, static_cast<unsigned>(run_ahead > 0 ? run_ahead : 0));
        }
    }
    // A streaming device's frame delay needs present waits (piccolo's
    // frame delay works only that way): turned on here, in memory only.
    // Never in the browser: on GL it's a glFinish after every swap, a stall
    // per frame there, and the browser paces presents itself (app_loop.h).
    app_shell_set_wait_for_present(&app->shell,
                                   app_loop_can_wait() &&
                                       (settings_get_bool(&app->settings, PICCOLO_LATENCY_WAIT_FOR_PRESENT) ||
                                        (stream_delay_overrides(app) &&
                                         app->remote.stream_tuning.delay != NetStreamDelay::off)));
    piccolo_settings_audio(&app->settings, &app->session.audio_config);
    if (app->remote.headless.on)
    {
        app->session.audio_config.muted = true;   // the device plays it
    }
    apply_learned_latency(app);
}

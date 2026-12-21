// piccolo: a libretro frontend for playing games, with a retro-style UI
// (retro_ui.h: the retro-style widgets with piccolo's own pixel font).
//
// The game fills the window. The menu bar (GAME / CONFIG / MISC) is shown
// when nothing runs; while a game runs, Esc shows and hides it, and the game
// pauses while it's shown (or while the LOAD GAME window is open).
//
// Running the core is frontend_libretro's core session, shared with the
// host-libretro test frontend. Cores, saves, states and settings live in
// piccolo's own folder (app_paths.h: ~/.local/share/piccolo on Linux).

#include "app.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "app_debug.h"
#include "button_names.h"   // button_names_set_key_namer
#include "app_files.h"
#include "app_game.h"
#include "idle_pace.h"
#include "app_guest.h"
#include "app_icon.h"
#include "app_input.h"
#include "app_links.h"
#include "app_args.h"
#include "app_console.h"
#include "app_loop.h"
#include "app_menus.h"
#include "app_net.h"
#include "app_share.h"
#include "app_net_remote.h"
#include "app_overlay.h"
#include "app_paths.h"
#include "app_picture.h"
#include "app_prepare.h"
#include "app_screenshots.h"
#include "app_settings.h"
#include "app_shaders.h"
#include "app_shell.h"
#include "debug_ui.h"   // debug_ui_set_zoom: --resolution
#include "app_states.h"
#include "app_storage.h"
#include "app_ui.h"
#include "app_ui_modes.h"
#include "app_views.h"
#include "bundled_files.h"
#include "continue_card.h"
#include "core_config_editors.h"
#include "remap_edit.h"
#include "continue_panel.h"
#include "core_options_cache.h"
#include "core_options_store.h"
#include "core_rewind.h"
#include "core_session.h"
#include "core_updater.h"
#include "picture_settings.h"
#include "dvr_widget.h"
#include "fps_meter.h"
#include "frame_timing.h"
#include "game_mode.h"
#include "guest_window.h"
#include "headless.h"
#include "host_fs.h"
#include "host_log.h"
#include "host_libretro_version.h"
#include "net_http.h"
#include "input_config.h"
#include "input_devices.h"
#include "input_layouts.h"
#include "input_sdl.h"
#include "libretro.h"
#include "libretro_host.h"
#include "localization.h"
#include "menus.h"
#include "net_content.h"
#include "net_device_info.h"
#include "net_stream.h"
#include "net_trust.h"
#include "onscreen_pad.h"
#include "pad_layout.h"
#include "piccolo_settings.h"
#include "platform.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "piccolo_window.h"
#include "hd_font_imgui.h"
#include "pixel_font.h"
#include "quick_menu.h"
#include "recent_games.h"
#include "rewind_setup.h"
#include "remap_prompt.h"
#include "vk_renderer.h"
#include "retro_ui.h"
#include "shader_presets.h"
#include "screenshot_writer.h"
#include "settings.h"
#include "settings_file.h"
#include "vk_shader_chain.h"
#include "state_undo.h"
#include "touch_ui.h"
#include "ui.h"
#include "ui_toolkit.h"
#include "video_output.h"
#include "web_pad.h"

#include <SDL3/SDL_main.h>

// --- The loop ---------------------------------------------------------------

// The browser is leaving (app_loop_on_leave): what piccolo writes at exit,
// written now, since its exit never runs there. Hidden: the game keeps
// running if the page comes back. Unloading: a proper end, so the running
// marker goes too (or the next visit would think the core crashed).
static void app_save_on_leave(void* data, bool unloading)
{
    App* app = static_cast<App*>(data);
    if (app->session.host != nullptr)
    {
        libretro_host_save_memory(app->session.host);
    }
    save_settings(app);
    save_core_options(app);
    if (unloading)
    {
        remove_running_marker(app);
    }
    app_storage_flush();
}

// One turn of piccolo's loop: events, the game's frame, the UI, present.
// False when piccolo should end (QUIT, or a fatal rendering error). Called
// by app_loop_run: a plain loop on desktop, the browser's animation frames
// in the web build (app_loop.h).
// A loop with no game frame to make never runs faster than the display
// (idle_pace.h). A game's own frames keep their timing (vsync or EXACT).
static void idle_pace(App* app, bool idle)
{
    bool paused_or_none = !game_running(app) || app->session.paused ||
                          (SDL_GetWindowFlags(app->shell.window) & SDL_WINDOW_MINIMIZED) != 0;
    if (!idle || !paused_or_none)
    {
        app->idle_loop_end_ns = 0;
        return;
    }
    uint64_t sleep = idle_pace_sleep_ns(app->idle_loop_end_ns, SDL_GetTicksNS(), app_shell_display_refresh_hz(&app->shell));
    if (sleep > 0)
    {
        SDL_DelayNS(sleep);
    }
    app->idle_loop_end_ns = SDL_GetTicksNS();
}

static bool app_frame(App* app)
{
    uint64_t loop_start_ns = SDL_GetTicksNS();   // SHOW FPS: the loop's own work
    app_handle_events(app);
    handle_links(app);
    net_update(app);
    if (app->game.pending_close_game)
    {
        app->game.pending_close_game = false;
        app_game_ending(app);
        core_session_stop(&app->session, &app->shell);   // writes save RAM
        app_game_ended(app);
    }
    if (app->game.has_pending_start)
    {
        app->game.has_pending_start = false;
        bool started = start_game(app, &app->game.pending_start);   // outside any frame: nothing drawn with the old texture yet
        // SAFE START asking: answered once it's decided (below, or the
        // start that follows its answer).
        if (app->net.load_waiting && !app->files.safe_start_open)
        {
            net_answer_load(app, started ? NetContentStatus::ok : NetContentStatus::failed);
        }
    }
    if (app->net.load_refused)
    {
        app->net.load_refused = false;
        net_answer_load_refused(app);
    }
    update_pause(app);
    piccolo_window_gamepad_back(ui_takes_gamepad_back(&app->ui));
    if (app->savestates.quick_slot_stale)
    {
        // Read only after a save or a start, never every frame (a file check).
        app->savestates.quick_slot_stale = false;
        StateSlotInfo info = {};
        app->savestates.quick_slot_used = game_running(app) && core_session_slot_info(&app->session, QUICK_SLOT, &info) && info.used;
        app->savestates.undo_save_checked = UINT32_MAX;   // a save or an undo: its undo file too
    }
    if (app->savestates.undo_save_checked != undo_save_slot(app))
    {
        // GAME > UNDO SAVE STATE's slot changed, or its files did: one file check.
        app->savestates.undo_save_checked = undo_save_slot(app);
        char path[LIBRETRO_PATH_MAX] = {};
        app->savestates.undo_save_ready = game_running(app) &&
                               libretro_host_state_path(app->session.host, app->savestates.undo_save_checked, path, sizeof(path)) &&
                               state_undo_available(path);
    }
    if (app->menus.built_paused != app->ui.user_paused || app->menus.built_running != game_running(app) ||
        app->menus.built_quick_used != app->savestates.quick_slot_used || app->menus.built_undo_save != app->savestates.undo_save_ready ||
        app->menus.built_undo_load != (app->savestates.undo_load_size > 0) ||
        app->menus.built_experimental != settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_FEATURES) ||
        app->menus.built_menu_pauses != menu_pauses_game(app) ||
        app->menus.built_ports != (app->input_state.ports_widget.port_count > 0) || app->menus.built_views != app_views_relevant(app))
    {
        build_menus(app);   // GAME > PAUSE / RESUME, what shows with a game, TOOLS' widgets
    }
    app->session.timing.mode = piccolo_settings_timing(&app->settings);
    if (app->remote.headless.on)
    {
        // No presents (a hidden window gets no frame callbacks): the
        // Exact timer paces the core, frames only go to the stream.
        app->session.timing.mode = TimingMode::exact;
    }
    app->session.timing.catch_up = settings_get_bool(&app->settings, PICCOLO_VIDEO_CATCH_UP);
    update_window(app);
    update_language(app);
    RetroUiPalette palette = {};
    piccolo_settings_palette(&app->settings, &palette);   // the Interface settings, live
    if (piccolo_window_kms_drm())
    {
        // KMS/DRM: the system's cursor needs a hardware cursor plane (many
        // ARM boards have none) and isn't there at all with Vulkan, so
        // the theme's cursor, always (Andrés, 2026-12-17).
        palette.theme_cursor = true;
    }
    ui_toolkit_set_palette(&palette);
    {
        // The browser's page wears the theme too (a no-op elsewhere).
        PadLook pad_look = onscreen_pad_look(&app->settings);
        const float look[4] = {pad_look.fill, pad_look.border, pad_look.labels, pad_look.background};
        web_page_set_theme(&palette, look);
    }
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
    // Held for the whole game, paused or not: a request is a D-Bus call
    // that may block, so not on every pause and resume.
    game_mode_set(&app->game.game_mode, game_running(app) && settings_get_bool(&app->settings, PICCOLO_GAME_MODE));
    app_log_apply(app);   // LOGGING changed: at once
    core_session_update(&app->session, &app->shell, game_has_keyboard(app));
    if (app->files.option_cache.dirty)
    {
        save_core_options(app);   // a core declared new options: on disk before it can crash
    }
    if (app->files.marker_written && !app->files.marker_options_changed && app->files.option_store.dirty)
    {
        app->files.marker_options_changed = true;   // recorded in case this change brings the core down
        write_running_marker(app);
    }
    rewind_measure_update(app);
    app_update_input(app);
    app_second_frame(app);   // each link console its port's controls, before its frame starts
    uint64_t frames_before = app->session.stats.frames;   // SHOW FPS counts what really ran (fast forward too)
    CoreSessionFrame ran = core_session_run_frame(&app->session, &app->shell, &app->input_state.cursor_input, game_has_keyboard(app));
    if (ran == CoreSessionFrame::ran)
    {
        net_stream_frame(app);
        measure_shader_check(app);
    }
    else if (app->remote.stream_frame_owed)
    {
        net_stream_frame(app);   // paused (or the frame not due yet): the shown frame for a new viewer
    }
    // Taps (a key down and up inside one loop) are kept through a loop whose
    // core frame wasn't due yet, so that frame still sees them; otherwise
    // they're done. A paused game (the menu, focus loss) or a minimized
    // window runs no frame at all: kept there, a tap would stay "held" for
    // good, and the router ignores what's held as it enters a layer until
    // it's let go (Escape opened the menu, then neither Escape nor the
    // hotkey closed it: the browser, and the desktop whenever the menu pauses).
    // The DVR's window the same: the game waits (no pause cause), so a
    // LEFT let go stayed "held" and the cursor kept stepping (Andrés,
    // 2026-11-22). It reads its keys in app_update_input, earlier this loop.
    bool minimized = (SDL_GetWindowFlags(app->shell.window) & SDL_WINDOW_MINIMIZED) != 0;
    bool frame_coming = game_running(app) && !app->session.paused && !app->game.dvr.open && !app->game.dvr.rewinding && !minimized;
    if (ran != CoreSessionFrame::skipped || !frame_coming)
    {
        input_devices_end_frame(&app->input.devices);
    }
    // AUTO decided: kept as the game's REWIND KNOWN, so it's measured once.
    RewindMode known = RewindMode::automatic;
    if (rewind_setup_take_verdict(&app->game.rewind, &known))
    {
        settings_set(&app->settings, SettingLayer::game, PICCOLO_REWIND_KNOWN,
                     known == RewindMode::scrub ? "scrub" : "snapshots");
        save_settings(app);
    }
    if (ran == CoreSessionFrame::shut_down)
    {
        // The core shut down on its own: a proper end (its state can't be saved any more).
        app_game_ending(app);
        set_status(app, session_message(app));
        app_game_ended(app);
    }

    if (!app->remote.headless.on && app_shell_begin_frame(&app->shell))
    {
        float screen_width = 0.0f;
        float screen_height = 0.0f;
        ui_toolkit_screen_size(&screen_width, &screen_height);
        // UI SIZE moves the scale by whole steps, on the desktop and on the
        // phone / TV pages alike (the pages stop where they'd stop fitting).
        // Each choice's scale is taken too: SETTINGS and the ZOOM widget name
        // them by it ("2X", "AUTO (3X)"...).
        int32_t ui_size = piccolo_settings_ui_size_offset(&app->settings);
        int32_t automatic = ui_toolkit_scale_for_screen(screen_width, screen_height);
        int32_t scales[UI_SIZE_STEPS] = {};
        for (uint32_t i = 0; i < UI_SIZE_STEPS; i++)
        {
            int32_t offset = UI_SIZE_FIRST_OFFSET + static_cast<int32_t>(i);
            scales[i] = app->phone_ui ? ui_toolkit_scale_for_phone(screen_width, screen_height, offset)
                                      : ui_toolkit_scale_with_offset(automatic, offset);
        }
        ui_size_labels_make(scales, piccolo_text(&app->strings, Str::value_ui_size_auto_scale),
                            piccolo_text(&app->strings, Str::value_ui_size_scale), &app->ui_size_labels);
        app->ui_scale = scales[ui_size_index(ui_size)];
        app->hud_scale = piccolo_settings_hud_scale(&app->settings, app->ui_scale);
        ui_toolkit_set_scale(app->ui_scale);
        int32_t help_offset = piccolo_settings_help_size_offset(&app->settings, app->ui_scale);
        ui_toolkit_set_help_size_offset(help_offset);
        const char* scale_format = piccolo_text(&app->strings, Str::value_ui_size_scale);
        size_step_labels_make(app->ui_scale, scale_format, &app->size_step_labels);
        // UI HELP SIZE's choice reads the size the help is drawn at (its default may be kept at 2x).
        app->help_step_labels = app->size_step_labels;
        uint32_t help_index = settings_get_enum(&app->settings, PICCOLO_HELP_TEXT_SIZE);
        if (SIZE_FIRST_OFFSET + static_cast<int32_t>(help_index) != help_offset)
        {
            int32_t help_scale = app->ui_scale + help_offset;
            size_step_labels_set(&app->help_step_labels, help_index, help_scale > 1 ? help_scale : 1, scale_format);
        }
        // A phone turned (or the window resized): the open windows back to
        // the middle, or they'd keep the old one, half off the screen. Not on
        // the first frame (nothing is up yet).
        bool resized = screen_width != app->ui_display_width || screen_height != app->ui_display_height;
        if (resized && app->ui_display_width > 0.0f)
        {
            ui_toolkit_center_windows();
        }
        app->ui_display_width = screen_width;
        app->ui_display_height = screen_height;

        // The UI: what moves on its own, what the frame shows (plain data),
        // all of it drawn at once (ui.h), then what the user did applied.
        AppUiFrame ui_frame;
        UiView view;
        view.screen_width = screen_width;
        view.screen_height = screen_height;
        app_ui_update(app, &ui_frame, &view);
        app_ui_view(app, &ui_frame, &view);
        UiWindows windows;
        app_ui_windows(app, &windows);
        UiActions actions;
        ui_draw(&view, &windows, app->pixel_font, app->ui_scale, &actions);
        app_apply_ui(app, &view, &ui_frame, &actions);

        dvr_widget_upload(&app->game.dvr, &app->game.rewind, &app->session, &app->shell);   // a thumbnail (moves the core and back)
        core_session_upload_video(&app->session, &app->shell);
        app_second_upload(app);
        quick_menu_upload(&app->modes.quick_menu, &app->shell);
        continue_panel_upload(&app->continue_panel, &app->shell);
        guest_window_upload(&app->guest.guest_window, &app->shell);
        // The loop's work, before the display may make it wait (acquire / present).
        uint64_t now_ns = SDL_GetTicksNS();
        // Every core frame this loop ran: catch-up frames (a late loop runs
        // them too) and fast forward's many (Andrés, testing round 3: SHOW FPS
        // said 60 while fast forwarding).
        uint64_t frames_run = app->session.stats.frames >= frames_before ? app->session.stats.frames - frames_before : 0;
        uint32_t core_frames = ran == CoreSessionFrame::ran ? static_cast<uint32_t>(frames_run) : 0;
        FpsMeterLoop loop = {};
        loop.now_ns = now_ns;
        loop.core_frames = core_frames;
        loop.work_ns = now_ns - loop_start_ns;
        // (The core's picture may already have acquired: without WAIT FOR PRESENT that's where Vulkan waits.)
        loop.wait_ns = app->shell.acquire_wait_ns;
        loop.caught_up = app->session.timing.caught_up_total;
        loop.missed = app->session.timing.missed_total;
        loop.underruns = app->session.audio.underruns;
        fps_meter_loop(&app->picture.fps_meter, &loop);
        if (app_shell_acquire(&app->shell))
        {
            video_output_record(&app->picture.video, &app->shaders.library, &app->shell, &app->session.texture);
        }
        collect_screenshots(app);
        uint32_t back = screen_color(app, &palette);
        ClearColor background = {static_cast<float>((back >> 16) & 0xFFu) / 255.0f,
                                 static_cast<float>((back >> 8) & 0xFFu) / 255.0f, static_cast<float>(back & 0xFFu) / 255.0f,
                                 1.0f};
        if (!app_shell_present(&app->shell, background))
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Fatal rendering error, exiting");
            return false;
        }
        if (!app->first_frame_logged)
        {
            app->first_frame_logged = true;
            app_start_log("first frame (from the start of startup)", app->startup_began_ns);
        }
        if (app_loop_can_wait())
        {
            frame_delay(app);
            idle_pace(app, ran != CoreSessionFrame::ran);
        }
    }
    if (app_loop_can_wait())
    {
        core_session_wait(&app->session);   // the browser paces its own frames (app_loop.h)
    }
    return app->running;
}

static bool app_frame_callback(void* data)
{
    return app_frame(static_cast<App*>(data));
}

// --- Start and quit ---------------------------------------------------------

// The device name other devices see starts as "HOSTNAME" when this
// machine has a name; settings_init and every later read must come after it.
static_assert(PICCOLO_DEVICE_NAME_SIZE == NET_DEVICE_NAME_MAX + 1, "the default name fits what the network carries");

static void app_name_this_device()
{
    char name[PICCOLO_DEVICE_NAME_SIZE];
    if (net_device_default_name_here(name, sizeof(name)))
    {
        piccolo_settings_set_default_name(name);
    }
}

// What the command line asked for.
//
// Desktop testing of the phone UI (Andrés, 2026-11-25): --mobile opens a
// phone-shaped window with HOME, ☰ and the windows as pages (Android
// always has them); --landscape turns it on its side (ROTATE does too).
// --menu NAME runs a menu item at start, by its log name (menus.cpp:
// SOUND, LOAD_GAME); --phone-menu opens ☰; --continue-preview CASE shows
// DEBUG's fake CONTINUE card (resume, no_states, newer_save, vertical).
// For trying screens out.
struct AppOptions
{
    const char* link = nullptr;               // a piccolo:// link among the arguments (app_links_from_args)
    bool        mobile = false;               // --mobile
    bool        landscape = false;            // --landscape
    bool        phone_menu = false;           // --phone-menu
    const char* start_menu = nullptr;         // --menu NAME
    const char* continue_preview = nullptr;   // --continue-preview CASE
    bool        console = false;              // --console: as on a console (no background behind a full screen window's title)
    const char* debug_preview = nullptr;      // --debug-preview NAME: a MENU > DEBUG preview at start (screenshots)
    const char* game_core = nullptr;          // --game CORE CONTENT: that game started first (screenshots)
    bool        testing = false;              // --testing: the testing aids (F12 cycles the themes)
    const char* game_content = nullptr;
    int32_t     phone_width = 0;              // --resolution WxH: the phone window in pixels (0: a phone's
    int32_t     phone_height = 0;             // shape at 2 per retro pixel), to try UI SIZE at a TV's or a phone's
};

// The options, for app_args (and its --help): one line each, in APP_OPTIONS's order.
enum class AppOption : uint32_t
{
    game,
    console,
    mobile,
    landscape,
    phone_menu,
    resolution,
    menu,
    continue_preview,
    debug_preview,
    testing,
};

static const AppArgOption APP_OPTIONS[] = {
    {"--game", "CORE CONTENT", 2, "start CONTENT with the core at CORE (a path to its library)"},
    {"--console", nullptr, 0, "as on a console or a TV: the phone's UI with the console's differences, in this window"},
    {"--mobile", nullptr, 0, "the phone UI in a phone-shaped window (HOME, the menu, pages)"},
    {"--landscape", nullptr, 0, "with --mobile: the phone on its side"},
    {"--phone-menu", nullptr, 0, "with --mobile: open the menu at start"},
    {"--resolution", "WxH", 1, "with --mobile: the phone's screen in pixels (as 1080x2400), shrunk to fit this one"},
    {"--menu", "NAME", 1, "run a menu item at start, by its log name (SOUND, LOAD_GAME...)"},
    {"--continue-preview", "CASE", 1, "show DEBUG's CONTINUE card (resume, no_states, newer_save, vertical)"},
    {"--debug-preview", "NAME", 1, "open a MENU > DEBUG preview at start"},
    {"--testing", nullptr, 0, "the testing aids (F12 cycles the themes)"},
};

// Reads the arguments (pointers into argv: they last as long as the program).
// -1: run on; otherwise the exit code (--help, --version, a wrong option).
static int parse_options(int argc, char** argv, AppOptions* options)
{
    AppArgsSpec spec;
    spec.program = "piccolo";
    spec.version = PICCOLO_VERSION;
    spec.scheme = "piccolo";
    spec.summary = "Plays games with libretro cores, alone or with others over the network.";
    spec.options = APP_OPTIONS;
    spec.option_count = static_cast<uint32_t>(sizeof(APP_OPTIONS) / sizeof(APP_OPTIONS[0]));
    AppArgs args;
    app_args_parse(argc, argv, &spec, &args);
    int exit_code = app_args_finish(&args);
    if (exit_code >= 0)
    {
        return exit_code;
    }
    options->link = args.link;
    for (const AppArgFound& found : args.found)
    {
        switch (static_cast<AppOption>(found.option))
        {
            case AppOption::mobile:           options->mobile = true; break;
            case AppOption::landscape:        options->landscape = true; break;
            case AppOption::phone_menu:       options->phone_menu = true; break;
            case AppOption::menu:             options->start_menu = found.values[0]; break;
            case AppOption::continue_preview: options->continue_preview = found.values[0]; break;
            case AppOption::console:          options->console = true; break;
            case AppOption::testing:          options->testing = true; break;   // the switch for every testing aid
            case AppOption::debug_preview:    options->debug_preview = found.values[0]; break;
            case AppOption::game:
                options->game_core = found.values[0];
                options->game_content = found.values[1];
                break;
            case AppOption::resolution:
            {
                int width = 0;
                int height = 0;
                if (std::sscanf(found.values[0], "%dx%d", &width, &height) == 2 && width > 0 && height > 0)
                {
                    options->phone_width = width;
                    options->phone_height = height;
                }
                break;
            }
        }
    }
    return -1;
}

// --debug-preview remapper_combos / _macros: a combo (Y + B) and a macro of
// the running core, each bound to a key in the remap on the remapper's port
// (screenshots of their rows). Only the preview's run: kept nowhere.
static void debug_remapper_samples(App* app, const Remapper* remapper)
{
    InputSystem* input = &app->input;
    input->core_name = app->game.core_name;   // (as the first frame sets it: the samples are this core's)
    for (size_t k = 0; k < input->combos.size(); k++)
    {
        if (input->combos[k].id == "c_preview")
        {
            return;   // (kept in input.cfg by an earlier preview)
        }
    }
    InputCombo combo;
    combo.core = input->core_name;
    combo.id = "c_preview";
    combo.name = "GRAB";
    combo.buttons = static_cast<uint16_t>((1u << RETRO_DEVICE_ID_JOYPAD_Y) | (1u << RETRO_DEVICE_ID_JOYPAD_B));
    input->combos.push_back(combo);
    InputMacro macro;
    macro.core = input->core_name;
    macro.id = "m_preview";
    macro.name = "SPIN";
    InputMacroStep step;
    step.buttons = static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_DOWN);
    step.frames = 6;
    macro.steps.push_back(step);
    step.buttons = static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_A);
    macro.steps.push_back(step);
    input->macros.push_back(macro);
    InputCoreProfile* profile = remap_edit_profile(input, remapper->controller, remapper->port);
    if (profile == nullptr)
    {
        return;
    }
    InputComboBinding bound;
    bound.combo = combo.id;
    bound.sources[0].type = InputSourceType::key;
    bound.sources[0].code = 0x14;   // Q (HID usage)
    profile->combos.push_back(bound);
    bound.combo = macro.id;
    bound.sources[0].code = 0x1A;   // W
    profile->combos.push_back(bound);
}

// --resolution: the phone's screen in its own pixels, laid out at that size
// and shown in a window that fits this screen, with the same shape (the
// zoom: debug_ui_set_zoom; Andrés, 2026-12-21: "se renderice a la resolución
// nativa y se haga zoom para que quepa en mi pantalla").
// A key's name on the player's layout, for the guide and INPUT (bindings
// are by the key's place: on a Spanish keyboard US [ and ] are ` and +;
// Andrés, 2026-12-21). Only keys named by one character; the others keep
// their names (F1, RETURN...).
static const char* layout_key_name(uint32_t code)
{
    const char* us = input_key_name(code);
    if (us == nullptr || std::strlen(us) != 1)
    {
        return nullptr;
    }
    SDL_Keycode key = SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(code), SDL_KMOD_NONE, false);
    const char* name = SDL_GetKeyName(key);
    if (name == nullptr || name[0] == '\0')
    {
        return nullptr;
    }
    static char text[16] = {};
    std::snprintf(text, sizeof(text), "%s", name);
    return text;
}

static void zoom_phone_window(SDL_Window* window, int32_t width, int32_t height)
{
    float density = SDL_GetWindowPixelDensity(window);
    density = density > 0.0f ? density : 1.0f;
    float points_x = static_cast<float>(width) / density;
    float points_y = static_cast<float>(height) / density;
    float shrink = 1.0f;
    SDL_Rect room = {};
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &room) && room.w > 0 && room.h > 0)
    {
        float fit_x = static_cast<float>(room.w) * 0.9f / points_x;   // (room for the window's frame)
        float fit_y = static_cast<float>(room.h) * 0.9f / points_y;
        shrink = fit_x < shrink ? fit_x : shrink;
        shrink = fit_y < shrink ? fit_y : shrink;
    }
    SDL_SetWindowSize(window, static_cast<int>(std::lround(points_x * shrink)), static_cast<int>(std::lround(points_y * shrink)));
    float aspect = static_cast<float>(width) / static_cast<float>(height);
    SDL_SetWindowAspectRatio(window, aspect, aspect);   // a resize keeps the phone's shape
    debug_ui_set_zoom(static_cast<float>(width), static_cast<float>(height));
    SDL_Log("Phone UI: %dx%d, shown at %.0f%%", static_cast<int>(width), static_cast<int>(height),
            static_cast<double>(shrink * 100.0f));
}

// Everything piccolo needs before its loop: the link hand-over, the window,
// the settings and the other files, shaders, controllers, sound. False when
// piccolo can't go on (or handed its link to the copy already running:
// link_handed_over); app_shutdown() then undoes what was made.
static bool app_startup(App* app, const AppOptions* options)
{
    app->startup_began_ns = SDL_GetTicksNS();
    app->testing = options->testing;
    // A launch with a piccolo:// link hands it to the copy already running
    // and quits before any window; otherwise this copy takes the links.
    if (!app_links_start(&app->links, "piccolo", options->link))
    {
        app->link_handed_over = true;
        return false;
    }
    app_links_register("piccolo", "piccolo");   // Windows: this program opens piccolo:// links (per user)

    AppShellConfig config = {};
    config.name       = "piccolo";
    config.identifier = "site.multitap.piccolo";
    config.icons      = app_icon_images;
    config.icon_count = app_icon_image_count;

    // The options (parse_options) that change how piccolo starts.
    bool landscape = options->landscape;
    const char* start_menu = options->start_menu;
    const char* continue_preview = options->continue_preview;
    const char* debug_preview = options->debug_preview;
    if (options->mobile)
    {
        app->phone_ui = true;
        app->window.phone_window = !PICCOLO_MOBILE;
    }
    piccolo_settings_set_phone_defaults(app->phone_ui);
    if (options->phone_menu)
    {
        app->input_state.mobile_home.menu_open = true;
    }
    if (app->window.phone_window)
    {
        // A phone's shape, the same window as piccoletto's (retroui).
        touch_ui_phone_window_size(landscape, &config.window_width, &config.window_height);
        if (options->phone_width > 0)
        {
            config.window_width = options->phone_width;
            config.window_height = options->phone_height;
        }
        SDL_Log("Phone UI: %s window", landscape ? "landscape" : "portrait");
    }

    remap_prompt_create(&app->input_state.remap_prompt);
    if (!pixel_font_init() || !core_session_create(&app->session))
    {
        return false;
    }
    app_second_startup(app);
    app->shell_tried = true;
    if (!app_shell_create(&app->shell, &config))
    {
        return false;
    }
    // A build from a branch other than main has the branch in its version ("0.3-osk"):
    // show it in the window title, so a test build says which branch opened it.
    constexpr std::string_view version = PICCOLO_VERSION;
    if (version.find('-') != std::string_view::npos)
    {
        SDL_SetWindowTitle(app->shell.window, "piccolo " PICCOLO_VERSION);
    }
    app_loop_prepare_window(app->shell.window);
    if (app->window.phone_window && options->phone_width > 0)
    {
        zoom_phone_window(app->shell.window, options->phone_width, options->phone_height);
    }
    app->pixel_font = ui_toolkit_start();
    // A console or a phone, once: it's the device. (--console pretends on the desktop.)
    PlatformDevice device;
    platform_read_device(&device);
    device.tv = SDL_IsTV();
    bool console = platform_is_console(&device);
    bool named = device.maker[0] != '\0' || device.model[0] != '\0';
    SDL_Log("Device: %s%s%s, TV %s, built-in gamepad %s: %s", named ? device.maker : "unknown",
            device.maker[0] != '\0' && device.model[0] != '\0' ? " " : "", device.model, device.tv ? "yes" : "no",
            device.built_in_gamepad ? "yes" : "no", console ? "a console" : "not a console");
    ui_toolkit_set_console(options->console || console);
    // A console or a TV starts from the phone's UI, HOME and all, as on
    // Android, where it always is (Andrés, 2026-12-21: "usemos el home de
    // movil idéntico ... y de ahí nos vamos desviando"); the console's own
    // differences follow ui_toolkit_console. The window stays the desktop's.
    if ((options->console || console) && !app->phone_ui)
    {
        app->phone_ui = true;
        piccolo_settings_set_phone_defaults(true);   // (the settings are read below)
    }
    ui_toolkit_set_phone(app->phone_ui);
    button_names_set_key_namer(layout_key_name);
    if (app->pixel_font == nullptr)
    {
        return false;
    }

    app_name_this_device();
#if defined(PICCOLO_GUEST_CARD)
    // HTTP's one setup, here on the main thread (curl's isn't thread safe)
    // and before anything downloads: the network's start fetches this build's
    // signed record (net_device_info), which used to come before the first
    // net_http_init ("net_http_init wasn't called" in the log).
    net_http_init("piccolo/" PICCOLO_VERSION);
#endif
    if (!settings_init(&app->settings, piccolo_settings_table(), piccolo_settings_count()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "piccolo's settings table is broken (see above)");
    }
    piccolo_settings_check_ui_keys(&app->settings);
    if (!localization_init(&app->strings, piccolo_strings_table(), text_id(Str::count)))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "piccolo's strings table is broken (see above)");
    }

    // Everything in piccolo's folder.
    // Without it nothing is saved, but games still run.
    bool have_paths = app_paths_init(&app->paths, bundled_files_folder_name());

    // The files that come with piccolo (layouts, themes, shaders): next to the
    // program; on Android a copy out of the APK (frontends-common's app_assets),
    // which an update replaces. The user's own are in piccolo's folder: made
    // empty here, never written to. Lists show both; the same name there wins.
    // The copy and the bundled cores (before the catalog first looks) run
    // with PREPARING FILES up when they're slow (app_prepare.h).
    // shaders: piccolo's own presets + the curated ones.
    constexpr uint32_t USER_FOLDER_COUNT = 3;
    const char* const shipped_folders[USER_FOLDER_COUNT] = {"layouts", "themes", "shaders"};
    std::string program_folder =
        app_prepare_files(app, have_paths ? app->paths.cores.c_str() : nullptr, shipped_folders, USER_FOLDER_COUNT);
    host_fs_forward_slashes(program_folder.data());
    // The rounded version of the pixel font, for the themes that ask for it.
    ui_toolkit_add_hd_font();

    if (have_paths)
    {
        ui_toolkit_set_layout_file((app->paths.settings + "/imgui.ini").c_str());
        app->files.settings_path = app->paths.settings + "/piccolo.cfg";
        if (settings_load(&app->settings, app->files.settings_path.c_str()))
        {
            // Before anything reads the game folders (apply_folders, the share paths).
            piccolo_settings_compact_game_folders(&app->settings);
            piccolo_settings_upgrade(&app->settings);
        }
        else
        {
            app->files.settings_unreadable = true;
            app->files.settings_error_open = true;
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s exists but could not be read: defaults for this run, nothing is saved over it",
                         app->files.settings_path.c_str());
        }
        apply_folders(app);
        load_last_used(app);
        app->menus.recent_path = app->paths.settings + "/recent.cfg";
        app->files.recent_unreadable = !recent_games_load(&app->menus.recent, app->menus.recent_path.c_str());
        app->files.continue_path = app->paths.settings + "/continue.cfg";
        continue_records_load(&app->files.continue_records, app->files.continue_path.c_str());
        app->files.audio_learned_path = app->paths.settings + "/audio_latency.cfg";
        settings_file_load(&app->files.audio_learned, app->files.audio_learned_path.c_str());
        app->files.running_marker_path = app->paths.settings + "/running.cfg";
        check_running_marker(app);
        app->files.option_store_path = app->paths.settings + "/core_options.cfg";
        app->files.option_cache_path = app->paths.settings + "/core_options_cache.cfg";
        app->files.core_options_unreadable = !core_options_store_load(&app->files.option_store, app->files.option_store_path.c_str());
        core_options_cache_load(&app->files.option_cache, app->files.option_cache_path.c_str());
        app->session.option_store = &app->files.option_store;
        app->session.option_cache = &app->files.option_cache;
        app->files.frame_delay_saved_path = app->paths.settings + "/frame_delay.cfg";
        settings_file_load(&app->files.frame_delay_saved, app->files.frame_delay_saved_path.c_str());
        piccolo_window_restore(&app->window, app->shell.window, &app->settings);
    }
    else
    {
        ui_toolkit_set_layout_file(nullptr);   // nowhere to keep it
    }
    app_log_start(app);   // LOGGING (the defaults without a settings file)

    for (uint32_t i = 0; i < USER_FOLDER_COUNT && !app->paths.root.empty(); i++)
    {
        host_fs_make_directories((app->paths.root + "/" + shipped_folders[i]).c_str());   // (a failure is logged)
    }

    // librashader (shader presets): next to the program, in piccolo's folder,
    // or wherever the system finds it (on Android: the APK's native
    // libraries, where dlopen looks for a bare name). Without it, presets are off.
    shader_library_load_default(&app->shaders.library, app->paths.root.c_str());
    // piccolo's own presets: the user's copy in piccolo's folder wins over
    // the ones that come with piccolo (next to the program), like lang/.
    {
        // OpenGL ES: our own presets, in shaders/gl/ (same layout).
        const char* subfolder = app->shell.api == GpuApi::gl ? "shaders/gl/" : "shaders/";
        std::string user_folder = app->paths.root.empty() ? std::string() : app->paths.root + "/" + subfolder;
        std::string bundled_folder = program_folder + subfolder;
        host_fs_forward_slashes(bundled_folder.data());
        // Pass 0 and the final scales are frontends-common's (picture_settings.h; the
        // build copies its shaders/picture here).
        bool gl = app->shell.api == GpuApi::gl;
        const char* names[4] = {picture_pass0_preset(gl), picture_scale_preset(ViewportFilter::nearest, gl),
                                picture_scale_preset(ViewportFilter::bilinear, gl),
                                picture_scale_preset(ViewportFilter::sharp_bilinear, gl)};
        std::string* targets[4] = {&app->shaders.pass0_path, &app->shaders.scale_paths[0], &app->shaders.scale_paths[1],
                                   &app->shaders.scale_paths[2]};
        for (uint32_t i = 0; i < 4; i++)
        {
            std::string user_copy = user_folder.empty() ? std::string() : user_folder + names[i];
            *targets[i] = !user_copy.empty() && host_fs_exists(user_copy.c_str()) ? user_copy : bundled_folder + names[i];
        }
        // The presets to choose from (shader_presets.h): the user's and the
        // curated ones. On OpenGL ES those come from
        // deps/piccolo-shaders-legacy (the build copies them to
        // shaders/gl/presets, like deps/piccolo-shaders to shaders/presets).
        shader_presets_folders(app->paths.root.c_str(), program_folder.c_str(), app->shell.api == GpuApi::gl,
                               &app->shaders.preset_folders);
        app->shaders.presets_folder = bundled_folder + "presets";
    }

    // Controllers: MAP CONTROLLER's mappings are in their profiles (input.cfg);
    // settings/gamecontrollerdb.txt, if the user drops one in (SDL's format),
    // adds to the ones SDL knows.
    std::string database_path = app->paths.settings.empty() ? "" : app->paths.settings + "/gamecontrollerdb.txt";
    // Controller layouts: the ones next to the program, then piccolo's folder's
    // (the same id there wins), and GENERIC built in if neither has it.
    std::string bundled_layouts = program_folder + "layouts";
    host_fs_forward_slashes(bundled_layouts.data());
    input_layouts_load_directory(&app->files.layouts, bundled_layouts.c_str());
    if (!app->paths.root.empty())
    {
        input_layouts_load_directory(&app->files.layouts, (app->paths.root + "/layouts").c_str());
    }
    input_layouts_ensure_generic(&app->files.layouts);
    // Which drawing shows a core's device: the user's own file in piccolo's
    // folder if there is one, else the one next to the program, else the rows
    // built in (logged once: the remapper then still works).
    {
        std::string user_table = app->paths.root.empty() ? "" : app->paths.root + "/layouts/pad_pictures.cfg";
        // (The copy in piccolo's folder is optional: only read when it's there, so its absence logs nothing.)
        if ((user_table.empty() || !host_fs_exists(user_table.c_str()) ||
             !pad_picture_table_load(&app->files.pad_pictures, user_table.c_str())) &&
            !pad_picture_table_load(&app->files.pad_pictures, (bundled_layouts + "/pad_pictures.cfg").c_str()))
        {
            host_log(LogLevel::warning, "layouts/pad_pictures.cfg is missing or unreadable: using the built-in pad pictures");
            pad_picture_table_builtin(&app->files.pad_pictures);
        }
    }
    // Interface themes from files: the ones next to the program, then piccolo's
    // folder's (the same name there wins). The built-in ones are in retro_ui_palette.cpp.
    std::string bundled_themes = program_folder + "themes";
    host_fs_forward_slashes(bundled_themes.data());
    piccolo_themes_load_directory(&app->files.themes, bundled_themes.c_str());
    if (!app->paths.root.empty())
    {
        piccolo_themes_load_directory(&app->files.themes, (app->paths.root + "/themes").c_str());
    }
    // The interface's colors from the theme piccolo.cfg names (never its own colors).
    // It applies the theme's colors with settings_set, which marks the settings dirty although
    // those colors are never written (piccolo_settings_save strips them): that alone must not
    // save at every start. Dirty stays only when it changed ui_theme itself (an old file's colors
    // became a saved theme). The text is copied: the setting's pointer may move.
    bool settings_dirty_before_theme = app->settings.dirty;
    std::string ui_theme_before = settings_get_text(&app->settings, PICCOLO_UI_THEME);
    piccolo_settings_start_ui_theme(&app->settings, &app->files.themes,
                                    app->paths.root.empty() ? "" : (app->paths.root + "/themes").c_str());
    if (ui_theme_before == settings_get_text(&app->settings, PICCOLO_UI_THEME))
    {
        app->settings.dirty = settings_dirty_before_theme;
    }
    // settings/input.cfg first: controllers are made from its profiles as their devices appear.
    app->files.input_config_path = app->paths.settings.empty() ? "" : app->paths.settings + "/input.cfg";
    if (!app->files.input_config_path.empty())
    {
        app->files.input_config_unreadable = !input_config_load(&app->input, app->files.input_config_path.c_str());
        build_settings_error_files(app);
    }
    input_sdl_init(&app->input_state.input_sdl, &app->input, database_path.empty() ? nullptr : database_path.c_str());
    onscreen_pad_init(&app->input_state.onscreen_pad, app->paths.settings.c_str());
    app_overlay_init(app);
    web_pad_attach(&app->input);   // the browser: the page's gamepad goes into this router
    app_web_start(app);            // ... and SETTINGS can be in the page
    const char* show_fps = SDL_getenv("PICCOLO_SHOW_FPS");
    app->picture.fps_from_env = show_fps != nullptr && show_fps[0] == '1';
    update_language(app);

    // SDL's audio subsystem from the start (no device is opened until a core
    // runs): the Sound tab lists the devices and follows hotplug.
    app->audio_ready = SDL_InitSubSystem(SDL_INIT_AUDIO);
    if (!app->audio_ready)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Audio subsystem: %s", SDL_GetError());
    }
    refresh_audio_devices(app);

    if (start_menu != nullptr)
    {
        // "LOAD_GAME" works as "LOAD GAME" (no quotes needed in a shell).
        char wanted[64] = {};
        std::snprintf(wanted, sizeof(wanted), "%s", start_menu);
        for (size_t i = 0; wanted[i] != '\0'; i++)
        {
            wanted[i] = wanted[i] == '_' ? ' ' : wanted[i];
        }
        bool found = false;
        for (int32_t i = 0; i <= static_cast<int32_t>(MenuAction::separator); i++)
        {
            MenuAction action = static_cast<MenuAction>(i);
            if (SDL_strcasecmp(menu_action_name(action), wanted) == 0)
            {
                handle_menu_action(app, action);
                found = true;
            }
        }
        if (!found)
        {
            SDL_Log("--menu %s: no such menu item", start_menu);
        }
    }
    if (continue_preview != nullptr)
    {
        const char* names[] = {"resume", "no_states", "newer_save", "vertical"};
        const ContinuePreview previews[] = {ContinuePreview::resume, ContinuePreview::no_states,
                                            ContinuePreview::newer_save, ContinuePreview::vertical};
        bool found = false;
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        {
            if (SDL_strcasecmp(names[i], continue_preview) == 0)
            {
                continue_panel_preview(&app->continue_panel, previews[i]);
                found = true;
            }
        }
        if (!found)
        {
            SDL_Log("--continue-preview %s: no such card", continue_preview);
        }
    }

    if (options->game_core != nullptr)
    {
        FilePickerChoice choice;
        std::snprintf(choice.core_path, sizeof(choice.core_path), "%s", options->game_core);
        std::snprintf(choice.content_path, sizeof(choice.content_path), "%s", options->game_content);
        if (!start_game(app, &choice))
        {
            SDL_Log("--game %s %s: didn't start", options->game_core, options->game_content);
        }
    }
    if (debug_preview != nullptr)
    {
        // The QUICK MENU's previews by name (more can be added the same way).
        const char* names[] = {"quick_menu", "quick_menu_states", "quick_menu_unreadable", "quick_menu_remote",
                               "quick_menu_invite", "quick_menu_touch", "quick_menu_tabs", "quick_menu_picture", "pair_code", "settings_error", "safe_start",
                               "shader_check", "map_waiting", "map_role", "map_taken", "map_question", "load_game",
                               "load_game_long", "load_game_cores", "load_game_archive", "load_game_standalone", "load_game_locked", "start_core", "choose_folder", "choose_folder_places", "dvr_replace",
                               "image_settings", "image_settings_off", "shader_params", "loading"};
        const DebugPreview previews[] = {DebugPreview::quick_menu, DebugPreview::quick_menu_states,
                                         DebugPreview::quick_menu_unreadable, DebugPreview::quick_menu_remote,
                                         DebugPreview::quick_menu_invite, DebugPreview::quick_menu_touch, DebugPreview::quick_menu_tabs, DebugPreview::quick_menu_picture,
                                         DebugPreview::pair_code_shown, DebugPreview::settings_error, DebugPreview::safe_start,
                                         DebugPreview::shader_check, DebugPreview::map_waiting, DebugPreview::map_role, DebugPreview::map_taken,
                                         DebugPreview::map_question, DebugPreview::load_game,
                                         DebugPreview::load_game_long, DebugPreview::load_game_cores, DebugPreview::load_game_archive,
                                         DebugPreview::load_game_standalone, DebugPreview::load_game_locked, DebugPreview::start_core,
                                         DebugPreview::choose_folder,
                                         DebugPreview::choose_folder_places, DebugPreview::dvr_replace,
                                         DebugPreview::image_settings, DebugPreview::image_settings_off, DebugPreview::shader_params,
                                         DebugPreview::loading};
        bool found = false;
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        {
            if (SDL_strcasecmp(names[i], debug_preview) == 0)
            {
                debug_preview_show(&app->debug.debug_previews, previews[i]);
                found = true;
            }
        }
        // "guide_xbox"...: SETTINGS with the button guide as that controller's.
        const char* guides[] = {"guide_xbox", "guide_playstation", "guide_nintendo", "guide_nes", "guide_keyboard", "guide_mouse", "guide_play", "guide_resume"};
        for (uint32_t i = 0; i < sizeof(guides) / sizeof(guides[0]); i++)
        {
            if (SDL_strcasecmp(guides[i], debug_preview) == 0)
            {
                app->debug.guide_preview = static_cast<ButtonGuidePreview>(i + 1);
                settings_window_open(&app->settings_state.settings_window, SettingsPage::general);
                found = true;
            }
        }
        // The link cable's LINK CABLE (with a pad's help line) and its HOLD START card.
        if (SDL_strcasecmp("link_cable", debug_preview) == 0)
        {
            app->debug.guide_preview = ButtonGuidePreview::xbox;
            debug_preview_show(&app->debug.debug_previews, DebugPreview::link_cable);
            found = true;
        }
        if (SDL_strcasecmp("link_card", debug_preview) == 0)
        {
            app_link_ui_debug_card(app);
            found = true;
        }
        if (SDL_strcasecmp("map_help", debug_preview) == 0)   // MAP CONTROLLER's buttons driven by another controller: the help bar
        {
            app->debug.guide_preview = ButtonGuidePreview::xbox;
            debug_preview_show(&app->debug.debug_previews, DebugPreview::map_taken);
            found = true;
        }
        if (SDL_strcasecmp("image_open", debug_preview) == 0)   // the real IMAGE SETTINGS, over the game given
        {
            app->debug.guide_preview = ButtonGuidePreview::xbox;
            app->settings_state.settings_window.image_open = true;
            found = true;
        }
        if (SDL_strcasecmp("guide_quick", debug_preview) == 0)   // the QUICK MENU with the line in its last row
        {
            app->debug.guide_preview = ButtonGuidePreview::xbox;
            debug_preview_show(&app->debug.debug_previews, DebugPreview::quick_menu);
            found = true;
        }
        // PORT MANAGER, with a pad's line or (ports_touch) as after a tap.
        if (SDL_strcasecmp("ports", debug_preview) == 0 || SDL_strcasecmp("ports_touch", debug_preview) == 0)
        {
            found = true;
            if (app->input.controllers.size() > 0 && input_controller_port(&app->input, 0) == INPUT_NO_PORT)
            {
                input_join(&app->input, 0);
            }
            app->debug.guide_preview = SDL_strcasecmp("ports", debug_preview) == 0 ? ButtonGuidePreview::xbox : ButtonGuidePreview::none;
            if (SDL_strcasecmp("ports_touch", debug_preview) == 0)
            {
                app->input_state.button_guide.driver = ButtonGuideDriver::mouse;
            }
            app_open_widget(app, UiLayer::ports);
        }
        // The remapper's pages (a game given with --game for EDIT MAPPING and the creators).
        const char* remapper_names[] = {"remapper", "remapper_intro", "remapper_edit", "remapper_turbo", "remapper_combos",
                                        "remapper_combo", "remapper_macro", "remapper_macros",
                                        "remapper_combo_list", "remapper_macro_list"};
        for (uint32_t i = 0; i < sizeof(remapper_names) / sizeof(remapper_names[0]); i++)
        {
            if (SDL_strcasecmp(remapper_names[i], debug_preview) != 0)
            {
                continue;
            }
            found = true;
            app->debug.guide_preview = ButtonGuidePreview::xbox;
            if (!debug_open_remapper(app) && !app->input.controllers.empty())
            {
                input_join(&app->input, 0);   // (nothing pressed yet: the first controller joins, as START would)
            }
            if (!remapper_open_now(&app->input_state.remapper) && !debug_open_remapper(app))
            {
                SDL_Log("--debug-preview %s: no controller on a port", debug_preview);
                break;
            }
            Remapper* remapper = &app->input_state.remapper;
            const RemapperItem items[] = {RemapperItem::count, RemapperItem::remap_all, RemapperItem::edit_mapping,
                                          RemapperItem::edit_mapping, RemapperItem::edit_mapping, RemapperItem::combo_creator,
                                          RemapperItem::macro_creator, RemapperItem::edit_mapping, RemapperItem::combo_creator,
                                          RemapperItem::macro_creator};
            if (i == 4 || i == 7 || i == 8 || i == 9)
            {
                debug_remapper_samples(app, remapper);   // a combo and a macro, each bound to a key
            }
            remapper->page = RemapperPage::menu;
            if (items[i] != RemapperItem::count)
            {
                remapper_choose(remapper, &app->input, items[i], SDL_GetTicks());
            }
            remapper->edit_tab = i == 3 ? 1 : (i == 4 ? 2 : (i == 7 ? 3 : 0));
            CoreConfigWindow* remap_config = &app->input_state.remapper_config;
            if (i == 8 || i == 9)
            {
                remapper->creator_list = true;   // the saved ones' list (r2a064)
            }
            else if (remapper->page == RemapperPage::combo)
            {
                open_combo_editor(remap_config, nullptr);
                remap_config->combo_edit_buttons = (1u << RETRO_DEVICE_ID_JOYPAD_Y) | (1u << RETRO_DEVICE_ID_JOYPAD_B);   // something lit
            }
            else if (remapper->page == RemapperPage::macro)
            {
                open_macro_editor(remap_config, nullptr);
                // A move: down, down-right, right + Y, then a pause.
                const uint16_t buttons[4] = {1u << RETRO_DEVICE_ID_JOYPAD_DOWN,
                                             (1u << RETRO_DEVICE_ID_JOYPAD_DOWN) | (1u << RETRO_DEVICE_ID_JOYPAD_RIGHT),
                                             (1u << RETRO_DEVICE_ID_JOYPAD_RIGHT) | (1u << RETRO_DEVICE_ID_JOYPAD_Y), 0};
                const uint16_t frames[4] = {6, 6, 4, 10};
                remap_config->macro_edit_steps.clear();
                for (uint32_t k = 0; k < 4; k++)
                {
                    InputMacroStep step;
                    step.buttons = static_cast<uint16_t>(buttons[k]);
                    step.frames = frames[k];
                    remap_config->macro_edit_steps.push_back(step);
                }
            }
        }
        if (!found)
        {
            SDL_Log("--debug-preview %s: no such preview", debug_preview);
        }
    }

    app->started = true;
    return true;
}

// The end of every run, however far app_startup() got: after a full start,
// what piccolo writes at exit and everything it made, in order; after a
// start that stopped early, only the session, the window and the links.
static void app_shutdown(App* app)
{
    if (app->started)
    {
        headless_leave(&app->remote.headless, app->shell.window);   // the tray icon goes, the window comes back for its size
        piccolo_window_capture(&app->window, app->shell.window);
        app_game_ending(app);   // before the settings are saved: an unanswered slow preset is reverted
        app_second_shutdown(app);   // the link consoles stopped (app_game_ending), then the link bus
        save_last_used(app);
        save_settings(app);
        save_learned_latency(app);
        core_updater_shutdown(&app->settings_state.core_updater);   // cancels a download in progress
        core_session_destroy(&app->session, &app->shell);   // writes save RAM
        dvr_widget_destroy(&app->game.dvr, &app->shell);
        remove_running_marker(app);   // quit properly (a marker found at launch stays if no game ran)
        game_mode_set(&app->game.game_mode, false);
        if (app->audio_ready)
        {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
        screenshot_writer_destroy(&app->screenshots.writer);   // writes what's still waiting
        quick_menu_destroy(&app->modes.quick_menu, &app->shell);
        continue_panel_destroy(&app->continue_panel, &app->shell);
        guest_window_destroy(&app->guest.guest_window, &app->shell);
        video_output_destroy(&app->picture.video, &app->shaders.library, &app->shell);
        shader_library_unload(&app->shaders.library);
        if (!app->files.input_config_path.empty())
        {
            save_input_config(app);
        }
        input_sdl_shutdown(&app->input_state.input_sdl);
        onscreen_pad_shutdown(&app->input_state.onscreen_pad);
        stop_file_manager(app);   // FILE MANAGER's changes: the one running ends first
        net_shutdown_all(app);
    }
    core_session_destroy(&app->session, &app->shell);   // (gone already after a full start: nothing happens)
    if (app->shell_tried)
    {
        app_shell_destroy(&app->shell);
    }
    if (!app->link_handed_over)
    {
        app_links_stop(&app->links);
    }
    app_log_stop(app);   // (SDL's output back before the App it points into goes)
    delete app;
}

int main(int argc, char** argv)
{
    app_console_attach();   // Windows: a GUI program; the terminal that started it, if any
    // --help, --version and a wrong option end here, before anything starts.
    AppOptions options;
    int exit_code = parse_options(argc, argv, &options);
    if (exit_code >= 0)
    {
        return exit_code;
    }
    SDL_Log("piccolo %s, host-libretro %s", PICCOLO_VERSION, HOST_LIBRETRO_VERSION);
    app_storage_init(bundled_files_folder_name());   // the browser: piccolo's folder on OPFS

    // The session, catalog and file picker are large (paths, file lists): off the stack.
    App* app = new App{};
    bool started = app_startup(app, &options);
    if (started)
    {
        app_start_log("startup (window, files, settings, sound)", app->startup_began_ns);
        app->running = true;
        app_loop_on_leave(app_save_on_leave, app);
        app_loop_on_open(app_open_file, app);
        app_loop_run(app_frame_callback, app);
    }
    int result = started || app->link_handed_over ? 0 : 1;
    app_shutdown(app);
    return result;
}

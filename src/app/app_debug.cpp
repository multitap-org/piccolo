// The debug window's glue (MENU > DEBUG): what it shows and what it forces.

#include "app_debug.h"

#include "app.h"

#include <cstdint>
#include <cstdio>

#include <SDL3/SDL.h>

#include "app_shell.h"
#include "audio_output.h"
#include "button_names.h"
#include "continue_panel.h"
#include "continue_window.h"
#include "core_session.h"
#include "frame_timing.h"
#include "host_libretro_version.h"
#include "libretro_host.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "ports_view.h"
#include "remap_prompt.h"
#include "screen_effects.h"
#include "app_vhs.h"
#include "shader_check.h"
#include "snow_view.h"
#include "state_widget.h"
#include "ui_mode.h"
#include "ui_toolkit.h"

#include "app_files.h"
#include "app_game.h"
#include "app_second.h"
#include "app_shaders.h"
#include "app_states.h"
#include "app_ui_modes.h"
#include "input_devices.h"

// --- The debug window -------------------------------------------------------

// The button guide as another controller's: its names in place of the real ones.
void debug_guide_preview(const App* app, ButtonGuideBarState* state)
{
    static const char* const NAMES[static_cast<uint32_t>(ButtonGuidePreview::count)][4] = {
        {"", "", "", ""},   // none
        {"A", "B", "LB", "RB"},
        {BUTTON_NAME_CROSS, BUTTON_NAME_CIRCLE, "L1", "R1"},
        {"B", "A", "L", "R"},
        {"B", "A", "", ""},   // an NES pad: no shoulders
        {"ENTER", "ESC", "PG UP", "PG DN"},
        {"", "", "", ""},   // the mouse
        {"A", "B", "LB", "RB"},   // PRESS ENTER OR START TO PLAY
        {"A", "B", "LB", "RB"},   // PRESS ESC OR HOLD B TO RESUME
    };
    ButtonGuidePreview preview = app->debug.guide_preview;
    if (preview == ButtonGuidePreview::none)
    {
        return;
    }
    state->play = preview == ButtonGuidePreview::play || preview == ButtonGuidePreview::resume;
    state->resume = preview == ButtonGuidePreview::resume;
    if (state->play)
    {
        // PLAY: the pad's START only (the keyboard needs no hint).
        std::snprintf(state->play_keyboard, sizeof(state->play_keyboard), "%s", state->resume ? "ESC" : "");
        std::snprintf(state->play_gamepad, sizeof(state->play_gamepad), "%s", state->resume ? "B" : "START");
    }
    const char* const* names = NAMES[static_cast<uint32_t>(preview)];
    state->driver = preview == ButtonGuidePreview::mouse      ? ButtonGuideDriver::mouse
                    : preview == ButtonGuidePreview::keyboard ? ButtonGuideDriver::keyboard
                                                              : ButtonGuideDriver::gamepad;
    std::snprintf(state->names.accept, sizeof(state->names.accept), "%s", names[0]);
    std::snprintf(state->names.back, sizeof(state->names.back), "%s", names[1]);
    std::snprintf(state->names.page_left, sizeof(state->names.page_left), "%s", names[2]);
    std::snprintf(state->names.original, sizeof(state->names.original), "%s", preview == ButtonGuidePreview::nintendo ? "Y" : "X");
    std::snprintf(state->names.reset, sizeof(state->names.reset), "%s", preview == ButtonGuidePreview::nintendo ? "X" : "Y");
    std::snprintf(state->names.page_right, sizeof(state->names.page_right), "%s", names[3]);
}

// The debug window's text box answers here (a fake TEXT request).
static void debug_text_done(const char* text)
{
    SDL_Log("Debug text box: %s", text != nullptr ? text : "(cancelled)");
}

// The debug window (debug_window.h): what it shows, from the App.
static_assert(DEBUG_WINDOW_ICON_COUNT == STATE_ICON_COUNT, "the debug window forces each state icon");
void debug_window_state(App* app, DebugWindowState* state)
{
    static AppShellGpuInfo gpu = {};   // the strings must outlive this function
    app_shell_gpu_info(&app->shell, &gpu);
    state->piccolo_version = PICCOLO_VERSION;
    state->host_version = HOST_LIBRETRO_VERSION;
    state->gpu_device = gpu.device;
    state->gpu_api = gpu.api;
    state->gpu_swapchain = gpu.swapchain;
    state->gpu_validation = gpu.validation;
    state->ui_scale = app->ui_scale;
    state->screen_hz = app->picture.fps_meter.screen_hz;
    state->work_ms = app->picture.fps_meter.work_ms;
    state->game_running = game_running(app);
    if (state->game_running)
    {
        const CoreSession* session = &app->session;
        state->core_name = session->host->system_info.library_name;
        state->core_fps = session->host->av_info.timing.fps;
        state->timing_mode = frame_timing_mode_name(session->timing.effective);
        state->audio_ratio = session->audio.current_ratio;
        state->audio_queued_ms = audio_output_queued_ms(&session->audio);
        state->audio_target_ms = session->audio.rate.target_ms;
        state->audio_automatic = session->audio.rate.automatic;
        state->audio_underruns = session->audio.underruns;
        state->missed_refreshes = session->timing.missed_total;
        state->caught_up_frames = session->timing.caught_up_total;
    }
    state->frame_delay_ms = app->picture.frame_delay_ms;
    for (uint32_t i = 0; i < DEBUG_WINDOW_ICON_COUNT; i++)
    {
        state->icons_forced[i] = app->picture.state_icons.debug_show[i];
    }
    state->measure_possible = rewind_measure_possible(app);
    state->devices_available = app->input_state.ports_widget.port_count > 0;
    // Any request of the core's (TEXT or KEYS) is left alone: the debug box would overwrite it.
    state->text_box_allowed = state->game_running && app->session.host->text_input.mode == RETRO_EXT_TEXT_INPUT_OFF;
    state->keep_revert_allowed = state->game_running && !shader_check_asking(app);
    state->pair_request_card = app->debug.debug_previews.request_card;
    state->pair_open = app->share.pair_window.open;
    state->devices_unreadable = app->debug.debug_previews.devices_unreadable;
    state->identity_unreadable = app->debug.debug_previews.identity_unreadable;
    state->device_beacon = app->debug.debug_previews.device_beacon;
    state->about_open = app->debug.about_window.open;
    state->link_cable_open = app_link_ui_open(app);
    state->screen_manager_open = app->views.manager_open;
    state->settings_error_open = app->files.settings_error_open;
    state->file_manager_open = app->share.file_manager_window.open;
    state->guest_open = app->guest.guest_window.open;
    state->cores_open = app->settings_state.cores_window.open;
    state->desktop = !app->phone_ui && !ui_toolkit_console();
    state->quick_menu_panel = app->debug.quick_menu_panel;
    state->experimental_features = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_FEATURES);
    state->experimental_label = piccolo_text(&app->strings, Str::experimental_features_setting);
    state->experimental_help = piccolo_text(&app->strings, Str::experimental_features_help);
    state->snow = app->picture.snow_debug;
    state->snow_in_season = app->picture.snow_in_season;
    state->snow_falling = app->picture.snow_was_shown;
    state->snow_params = app->picture.snow.params;
}

// MENU > DEBUG > REMAPPER (and --debug-preview remapper...): the remapper on
// port 1's first gamepad, else any gamepad on a port, else any controller on
// one (the keyboard is often first on port 1: Andrés held the pad and the
// wizard listened to the keyboard). False: no controller on a port.
bool debug_open_remapper(App* app)
{
    bool opened = false;
    for (uint32_t pass = 0; pass < 3 && !opened; pass++)
    {
        for (uint32_t p = 0; p < INPUT_PORT_COUNT && !opened; p++)
        {
            for (size_t c = 0; c < app->input.controllers.size() && !opened; c++)
            {
                uint32_t controller = static_cast<uint32_t>(c);
                const InputDevice* device =
                    input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
                bool gamepad = device != nullptr && device->kind == InputDeviceKind::gamepad;
                if ((pass == 0 && p > 0) || (pass < 2 && !gamepad) || !input_port_has(&app->input, p, controller))
                {
                    continue;
                }
                app_open_remapper(app, p, controller, false);
                opened = true;
            }
        }
    }
    return opened;
}

// What was pressed in the debug window.
void debug_window_apply(App* app, const DebugWindowAction* action)
{
    if (action->closed)
    {
        app->debug.show_debug_window = false;
    }
    for (uint32_t i = 0; i < DEBUG_WINDOW_ICON_COUNT; i++)
    {
        app->picture.state_icons.debug_show[i] = action->icons_forced[i];
    }
    app->picture.snow_debug = action->snow;
    app->debug.quick_menu_panel = action->quick_menu_panel;
    if (action->experimental_features != settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_FEATURES) &&
        settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_EXPERIMENTAL_FEATURES,
                          action->experimental_features))
    {
        save_settings(app);
        app_second_experimental_changed(app);   // off: a second console that runs stops
    }
    snow_view_set_params(&app->picture.snow, &action->snow_params);

    uint64_t now_ms = SDL_GetTicks();
    debug_preview_request_card(&app->debug.debug_previews, action->pair_request_card, now_ms);
    app->debug.debug_previews.devices_unreadable = action->devices_unreadable;
    app->debug.debug_previews.identity_unreadable = action->identity_unreadable;
    app->debug.debug_previews.device_beacon = action->device_beacon;
    if (action->preview != DebugPreview::none)
    {
        debug_preview_show(&app->debug.debug_previews, action->preview);
    }
    static const Str DVR_CARDS[3] = {Str::dvr_hud_off, Str::dvr_hud_unsupported, Str::dvr_hud_nothing};
    uint32_t dvr_card = 3;
    switch (action->press)
    {
    case DebugWindowPress::none:
        break;
    case DebugWindowPress::link_card:
        app_link_ui_debug_card(app);   // (holding START opens LINK CABLE's preview)
        break;
    case DebugWindowPress::remap_card:
        if (!remap_prompt_debug_card(&app->input_state.remap_prompt, &app->input, nullptr, now_ms))
        {
            SDL_Log("Debug: no controller on port 1 for a remap card");
        }
        break;
    case DebugWindowPress::remap_card_long:
        if (!remap_prompt_debug_card(&app->input_state.remap_prompt, &app->input, "8BITDO ULTIMATE WIRELESS CONTROLLER",
                                     now_ms))
        {
            SDL_Log("Debug: no controller on port 1 for a remap card");
        }
        break;
    case DebugWindowPress::effect_snap:
        screen_effects_test_snap(&app->screenshots.screen_effects, SDL_GetTicks());
        break;
    case DebugWindowPress::effect_shutter:
        screen_effects_test_shutter(&app->screenshots.screen_effects, SDL_GetTicks());
        break;
    case DebugWindowPress::statistics_well:
    case DebugWindowPress::statistics_late:
        app->debug.statistics_test = action->press == DebugWindowPress::statistics_well ? 1 : 2;
        app->debug.statistics_test_ms = now_ms;
        break;
    case DebugWindowPress::vhs_connecting:
    case DebugWindowPress::vhs_signal_back:
    {
        bool connecting = action->press == DebugWindowPress::vhs_connecting;
        if (app_second_state(app, 2) == AppConsoleState::running)
        {
            app_second_test_signal(app, 2, connecting ? AppConsoleSignal::connecting : AppConsoleSignal::back);
        }
        else
        {
            app_vhs_test(app, connecting ? VhsMode::connecting : VhsMode::signal_back, now_ms);
        }
        break;
    }
    case DebugWindowPress::vhs_reconnecting:
        app_vhs_test(app, VhsMode::reconnecting, now_ms);
        break;
    case DebugWindowPress::vhs_rewind:
        app_vhs_test(app, VhsMode::rewind, now_ms);
        break;
    case DebugWindowPress::vhs_fast_forward:
        app_vhs_test(app, VhsMode::fast_forward, now_ms);
        break;
    case DebugWindowPress::play_from_here:
        app->game.played_from_ms = now_ms;
        break;
    case DebugWindowPress::dvr_card_off:
        dvr_card = 0;
        break;
    case DebugWindowPress::dvr_card_unsupported:
        dvr_card = 1;
        break;
    case DebugWindowPress::dvr_card_nothing:
        dvr_card = 2;
        break;
    case DebugWindowPress::ports_rise:
    {
        bool changed[PORTS_VIEW_MAX_PORTS] = {};
        for (uint32_t p = 0; p < PORTS_VIEW_MAX_PORTS; p++)
        {
            changed[p] = true;
        }
        ports_view_pop(&app->input_state.ports_widget.view, changed, now_ms);
        break;
    }
    case DebugWindowPress::open_devices:
        app_open_widget(app, UiLayer::ports);
        break;
    case DebugWindowPress::open_dvr:
        app_open_widget(app, UiLayer::dvr);
        break;
    case DebugWindowPress::open_remapper:
        debug_open_remapper(app);
        break;
    case DebugWindowPress::measure_again:
        rewind_measure_start(app);
        break;
    case DebugWindowPress::text_box:
    {
        // Offered only while the core has no request of its own (debug_window_state),
        // so this never replaces one.
        LibretroTextInput* request = &app->session.host->text_input;
        request->mode = RETRO_EXT_TEXT_INPUT_TEXT;
        request->type = RETRO_EXT_TEXT_INPUT_TYPE_TEXT;
        std::snprintf(request->prompt, sizeof(request->prompt), "%s", "NAME (DEBUG)");
        std::snprintf(request->initial, sizeof(request->initial), "%s", "PICCOLO");
        request->max_length = 8;
        request->done = debug_text_done;
        request->serial++;
        break;
    }
    case DebugWindowPress::keep_revert:
        // REVERT goes back to the preset in use now: nothing changes.
        for (uint32_t i = 0; i < 3; i++)
        {
            app->shaders.revert_set[i] = app->shaders.layer_set[i];
            app->shaders.revert_value[i] = app->shaders.layer_value[i];
        }
        app->shaders.check.state = ShaderCheckState::asking;
        app->shaders.check.measured_ns = 1e9 / 41.0;
        app->shaders.check_asked_ms = now_ms;
        break;
    case DebugWindowPress::card_link_copied:
        debug_preview_show_card(&app->debug.debug_previews, DebugCard::link_copied, now_ms);
        break;
    case DebugWindowPress::card_pair_timed_out:
        debug_preview_show_card(&app->debug.debug_previews, DebugCard::pair_timed_out, now_ms);
        break;
    case DebugWindowPress::card_pair_failed:
        debug_preview_show_card(&app->debug.debug_previews, DebugCard::pair_failed, now_ms);
        break;
    case DebugWindowPress::card_pair_refused:
        debug_preview_show_card(&app->debug.debug_previews, DebugCard::pair_refused, now_ms);
        break;
    case DebugWindowPress::card_pair_too_many:
        debug_preview_show_card(&app->debug.debug_previews, DebugCard::pair_too_many, now_ms);
        break;
    case DebugWindowPress::card_forget_here_only:
        debug_preview_show_card(&app->debug.debug_previews, DebugCard::forget_here_only, now_ms);
        break;
    case DebugWindowPress::card_undo_save:
        report_undo_save(app, true, 3);   // the real cards, nothing undone
        break;
    case DebugWindowPress::card_screen_layout:
        app_views_preview_card(app);
        break;
    case DebugWindowPress::card_undo_load:
        report_undo_load(app, true);
        break;
    case DebugWindowPress::card_undo_nothing:
        report_undo_load(app, false);
        break;
    case DebugWindowPress::level_volume:
        level_widget_show(&app->picture.levels, LevelKind::volume, SDL_GetTicks());
        break;
    case DebugWindowPress::level_zoom:
        level_widget_show(&app->picture.levels, LevelKind::zoom, SDL_GetTicks());
        break;
    case DebugWindowPress::card_resumed:
        set_status(app, piccolo_text(&app->strings, Str::status_resumed));
        break;
    case DebugWindowPress::card_resume_failed:
        set_status(app, piccolo_text(&app->strings, Str::status_resume_failed));
        break;
    case DebugWindowPress::card_save_unreadable:
        set_status(app, piccolo_text(&app->strings, Str::status_save_unreadable));
        break;
    case DebugWindowPress::card_state_unreadable:
        set_status(app, piccolo_text(&app->strings, Str::status_state_unreadable));
        break;
    case DebugWindowPress::sleigh_now:
        snow_view_sleigh_now(&app->picture.snow);
        break;
    case DebugWindowPress::guide_next:
    {
        uint32_t next = static_cast<uint32_t>(app->debug.guide_preview) + 1;
        app->debug.guide_preview = static_cast<ButtonGuidePreview>(next % static_cast<uint32_t>(ButtonGuidePreview::count));
        break;
    }
    case DebugWindowPress::snow_restart:
        snow_view_restart(&app->picture.snow);
        break;
    case DebugWindowPress::continue_resume:
        continue_panel_preview(&app->continue_panel, ContinuePreview::resume);
        break;
    case DebugWindowPress::continue_no_states:
        continue_panel_preview(&app->continue_panel, ContinuePreview::no_states);
        break;
    case DebugWindowPress::continue_newer_save:
        continue_panel_preview(&app->continue_panel, ContinuePreview::newer_save);
        break;
    case DebugWindowPress::continue_vertical:
        continue_panel_preview(&app->continue_panel, ContinuePreview::vertical);
        break;
    case DebugWindowPress::continue_phone:
        continue_panel_preview(&app->continue_panel, ContinuePreview::phone);
        break;
    case DebugWindowPress::continue_real:
        continue_panel_preview(&app->continue_panel, ContinuePreview::none);
        break;
    case DebugWindowPress::continue_window:
        continue_window_open(&app->continue_window);   // the fake cards show in it while it's open
        break;
    }
    if (dvr_card < 3)
    {
        std::snprintf(app->game.dvr.hud, sizeof(app->game.dvr.hud), "%s", piccolo_text(&app->strings, DVR_CARDS[dvr_card]));
        app->game.dvr.hud_since_ms = now_ms;
    }
}

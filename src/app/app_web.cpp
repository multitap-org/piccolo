// The page's SETTINGS (app_web.h): what the documents tell from the App, and
// what the page's commands change.

#include "app_web.h"

#include "app.h"

#include <SDL3/SDL_timer.h>

#include "app_files.h"
#include "app_game.h"
#include "app_settings.h"
#include "app_shaders.h"
#include "app_ui_modes.h"
#include "game_mode.h"
#include "net_service.h"
#include "net_window.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_window.h"
#include "platform.h"

// The page has no moment of closing SETTINGS to save at: once the changes
// stop (a slider sends many).
constexpr uint64_t SAVE_DELAY_MS = 1000;

void app_web_start(App* app)
{
    if (!PICCOLO_BROWSER)
    {
        return;
    }
    SettingsLayoutSystem system;
    system.browser = PICCOLO_BROWSER;
    system.game_mode = game_mode_supported();
    system.kms_drm = piccolo_window_kms_drm();
    system.network = true;
    system.input = true;
    web_shell_init(&app->web.shell, &system);
    web_shell_attach(&app->web.shell);
}

// The page's QUICK MENU opens and closes as the native one, the same layer.
static void follow_quick_menu(App* app, const WebQuickAction* action)
{
    QuickMenu* menu = &app->modes.quick_menu;
    if (action->open)
    {
        app_open_quick_menu(app);
        menu->page_draws = quick_menu_up(app);
        menu->pick_latest = menu->page_draws;   // as SAVE STATES opened there
        menu->page = menu->page_draws && !web_quick_draws(menu->page) ? QuickMenuPage::list : menu->page;
    }
    if (action->close)
    {
        app_enter_game(app);
    }
    if (action->tab)
    {
        menu->page_draws = !action->native_tab;
        menu->opening = action->native_tab;
        menu->page = action->page;
        menu->page_changed = true;
    }
    if ((action->open || action->tab) && menu->page == QuickMenuPage::picture)
    {
        settings_view_scope_quick_menu(&app->settings, &app->settings_state.scope);   // as in the native one
    }
    if (action->slot_picked)
    {
        menu->slot = action->slot;
    }
}

// CORE SETTINGS and CONTROLS: at once, so the documents written next have it.
// Saved when the menu closes, as from the native one (save_after_options_windows).
static void apply_core_rows(App* app, const WebQuickAction* action, uint64_t now)
{
    if (action->option.set || action->option.clear >= 0)
    {
        core_options_ui_apply(&app->settings_state.core_options_ui, &action->option, &app->session);
        app->modes.quick_menu.config_used = true;
    }
    if (action->device_picked)
    {
        CoreConfigWindowAction change;
        change.press = CoreConfigPress::port_device;
        change.port = action->port;
        change.device = action->device;
        core_config_window_apply(&app->modes.core_config, &app->modes.remap_capture, &app->modes.macro_recorder, &change,
                                 &app->input, app->session.host, &app->settings, now);
        app->modes.quick_menu.config_used = true;
    }
}

void app_web_press(App* app, QuickMenuAction* action)
{
    const WebQuickAction* web = &app->web.quick;
    if (app->modes.quick_menu.page_draws && (web->press != QuickMenuPress::none || web->slot_picked))
    {
        action->press = web->press;
        action->slot_picked = web->slot_picked;
    }
    app->web.quick = WebQuickAction{};
}

void app_web_update(App* app)
{
    uint64_t now = SDL_GetTicks();
    if (!PICCOLO_BROWSER || (!web_shell_busy(&app->web.shell, now) && app->web.save_ms == 0))
    {
        return;
    }
    settings_rewind_notes(app);
    // The beacon's word is under the network lock: asked only when the
    // documents are about to be written again.
    if (now >= app->web.shell.next_ms)
    {
        app->web.beacon = NetBeaconStatus::off;
        if (app->net.running)
        {
            net_service_lock(&app->net_service);
            app->web.beacon = net_access_internet_status(&app->net_service.access);
            net_service_unlock(&app->net_service);
        }
    }
    WebShellView view;
    view.settings = &app->settings;
    view.strings = &app->strings;
    view.scope = &app->settings_state.scope;
    view.core_name = game_running(app) ? app->game.core_name : "";
    view.game_name = game_running(app) ? app->game.game_name : "";
    view.rewind_note = app->settings_state.rewind_note;
    view.rewind_memory = app->settings_state.rewind_memory;
    view.rewind_can_measure = rewind_measure_possible(app);
    char run_ahead[UI_NOTE_MAX] = {};
    char audio_latency[UI_NOTE_MAX] = {};
    settings_run_ahead_note(app, run_ahead, sizeof(run_ahead));
    settings_audio_latency_note(app, audio_latency, sizeof(audio_latency));
    view.run_ahead_note = run_ahead;
    view.audio_latency_note = audio_latency;
    view.ui_size = &app->ui_size_labels;
    if (app->shell.api == GpuApi::vulkan && !app->shaders.library.loaded)
    {
        view.shader_note = piccolo_text(&app->strings, Str::shader_unavailable);
    }
    view.audio_devices = &app->audio_devices;
    view.themes = &app->files.themes;
    view.theme = &app->settings_state.settings_window.theme;
    view.device_id = app->net.fingerprint[0] != '\0' ? app->net.fingerprint : "-";
    view.beacon_status = piccolo_text(&app->strings, net_window_beacon_text(app->web.beacon));

    QuickMenuState quick_state;
    WebQuickView quick;
    quick.menu = &app->modes.quick_menu;
    quick.state = &quick_state;
    quick.running = game_running(app);
    quick.on_top = quick_menu_up(app);
    if (quick.running)
    {
        app_quick_menu_state(app, &quick_state);
        quick_state.params = shader_preset_params(app);
    }
    quick_state.strings = &app->strings;
    CoreOptionsUiState options;
    core_options_state(app, &options);
    quick.options_ui = &app->settings_state.core_options_ui;
    quick.options = &options;
    quick.host = quick.running ? app->session.host : nullptr;
    quick.ports = quick.host != nullptr ? piccolo_settings_ports(&app->settings, quick.host->input_info.port_count) : 0;
    view.quick = &quick;

    WebShellAction action;
    web_shell_run(&app->web.shell, &view, &app->settings, &app->settings_state.scope, &action);
    follow_quick_menu(app, &action.quick);
    apply_core_rows(app, &action.quick, now);
    quick.on_top = quick_menu_up(app);
    app->web.quick = action.quick;
    if (action.rewind_measure_again)
    {
        rewind_measure_start(app);
    }
    if (!action.save_theme_name.empty())
    {
        settings_save_theme(app, action.save_theme_name.c_str());
    }
    if (action.changed)
    {
        app->web.save_ms = now + SAVE_DELAY_MS;
    }
    if (app->web.save_ms != 0 && now >= app->web.save_ms)
    {
        app->web.save_ms = 0;
        save_settings(app);
    }
    web_shell_write(&app->web.shell, &view, now);
}

// The page's SETTINGS (app_web.h): what the documents tell from the App, and
// what the page's commands change.

#include "app_web.h"

#include "app.h"

#include <SDL3/SDL_timer.h>

#include "app_files.h"
#include "app_game.h"
#include "app_settings.h"
#include "game_mode.h"
#include "net_service.h"
#include "net_window.h"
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
    web_shell_init(&app->web.shell, &system);
    web_shell_attach(&app->web.shell);
}

void app_web_update(App* app)
{
    if (!PICCOLO_BROWSER || !app->web.shell.asked)
    {
        return;
    }
    uint64_t now = SDL_GetTicks();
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
    view.device_id = app->net.fingerprint[0] != '\0' ? app->net.fingerprint : "-";
    view.beacon_status = piccolo_text(&app->strings, net_window_beacon_text(app->web.beacon));

    WebShellAction action;
    web_shell_run(&app->web.shell, &view, &app->settings, &app->settings_state.scope, &action);
    if (action.rewind_measure_again)
    {
        rewind_measure_start(app);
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

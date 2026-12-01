// TOOLS > PAIR and pairing requests: the window's glue (the process itself is
// net/pairing.*, the window windows/pair_window.*). Its state is app->share's
// (app_share.h): PAIR A DEVICE runs on FILE TRANSFER's connection.

#include "app_pair.h"

#include "app.h"

#include <cstddef>
#include <cstdint>

#include <SDL3/SDL.h>

#include "input_bindings.h"
#include "input_devices.h"
#include "net_service.h"
#include "net_share_link.h"
#include "pair_window.h"
#include "piccolo_settings.h"
#include "settings.h"

#include "app_net.h"
#include "app_ui_modes.h"

// TOOLS > PAIR, before drawing: the connection's status, which SHARE reads
// itself while open (pair_window.h).
void pair_update(App* app)
{
    if (net_share_link_started(&app->share.link) && app->share.pair_window.open && !app->share.file_manager_window.open)
    {
        net_share_link_status(&app->share.link, &app->share.status);
    }
}

// TOOLS > PAIR...: what was pressed. PAIR A DEVICE on FILE TRANSFER's
// connection; GENERATE PAIRING CODE (and a device's request) on the
// NetAccess, so under the network lock (the network thread waits meanwhile).
void pair_apply(App* app, const PairWindowAction* action)
{
    // ENABLE NETWORK / ENABLE INTERNET DISCOVERY: for this run, nothing saved.
    if (action->press == PairWindowPress::enable_network)
    {
        net_enable_for_session(app);
    }
    else if (action->press == PairWindowPress::enable_internet)
    {
        net_internet_for_session(app);
    }
    pair_window_apply_device(&app->share.pair_window, &app->share.pairing, action, &app->share.link, &app->share.status,
                             settings_get_text(&app->settings, PICCOLO_NET_BEACON), app->share.file_manager_window.open,
                             SDL_GetTicks());
    if (app->net.running)
    {
        net_service_lock(&app->net_service);
        pair_window_apply_code(&app->share.pair_window, &app->share.pairing, action, &app->net_service.access);
        net_service_unlock(&app->net_service);
    }
    else
    {
        pair_window_apply_code(&app->share.pair_window, &app->share.pairing, action, nullptr);
    }
}

// TOOLS > PAIR...'s waiting steps, every frame (also closed: a request in
// the game waits as a card): 5 minutes at most (pair_window.h). Our own
// code's wait and a request are the NetAccess's, so under the network lock.
void pair_expire(App* app)
{
    uint64_t now_ms = SDL_GetTicks();
    // (The lock only when a NetAccess step waits: not taken every frame for nothing.)
    if (app->net.running && (app->share.pairing.request.active || app->share.pairing.shown.active))
    {
        net_service_lock(&app->net_service);
        pair_window_expire(&app->share.pair_window, &app->share.pairing, &app->share.link, &app->net_service.access, now_ms);
        net_service_unlock(&app->net_service);
    }
    else
    {
        pair_window_expire(&app->share.pair_window, &app->share.pairing, &app->share.link, nullptr, now_ms);
    }
}

// A pairing request shows as a card, not its window (testing round 1): the
// player is in the game with no window over it (pair_window.h).
bool pair_request_in_game(const App* app)
{
    return game_has_keyboard(app) && !app->share.pair_window.open && !app->guest.guest_window.open;
}

// START held on any controller, for the pairing request's card: REMAP on a
// gamepad (START by default, as HOLD START TO REMAP), the keyboard player's
// START (Enter by default: the keyboard has no REMAP key).
bool pair_accept_held(const App* app)
{
    for (size_t i = 0; i < app->input.controllers.size(); i++)
    {
        uint32_t controller = static_cast<uint32_t>(i);
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[i].device_id);
        if (device == nullptr)
        {
            continue;
        }
        InputAction action = device->kind == InputDeviceKind::keyboard ? InputAction::pad_start : InputAction::hotkey_remap;
        if (input_controller_action_held(&app->input, controller, action))
        {
            return true;
        }
    }
    return false;
}

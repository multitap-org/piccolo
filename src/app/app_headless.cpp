// HEADLESS MODE (app_headless.h).

#include "app_headless.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include <SDL3/SDL.h>

#include "android_activity.h"
#include "app_icon.h"
#include "input_net.h"
#include "net_access.h"
#include "net_stream.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "settings.h"

#include "app_game.h"
#include "app_net_remote.h"
#include "app_second.h"

// GO HEADLESS in a game alone (no consoles linked): whoever played port 1 here
// goes on playing on that device, so the controllers of this machine leave
// port 1 and the device's pads take it (one not joined yet: with its START).
// Not when another device plays there.
void headless_take_port1(App* app, uint32_t peer)
{
    if (app_second_linked(app))
    {
        return;   // each console has its own port
    }
    for (uint32_t other = 0; other < NET_MAX_PEERS; other++)
    {
        if (other != peer && input_net_peer_port(&app->net.input_net, &app->input, other) == 0)
        {
            return;
        }
    }
    int32_t port = input_net_peer_port(&app->net.input_net, &app->input, peer);
    if (port == 0)
    {
        return;
    }
    std::vector<uint32_t> here = app->input.ports[0];
    for (size_t m = 0; m < here.size(); m++)
    {
        input_port_remove(&app->input, 0, here[m]);
    }
    if (port != INPUT_NO_PORT)
    {
        input_swap_ports(&app->input, 0, static_cast<uint32_t>(port));
    }
}

// HEADLESS MODE (headless.h, net_stream.h): the state, to every authorized
// device that may stream: whether it took its own console (GO HEADLESS).
void headless_tell(App* app)
{
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        if (app->net_service.access.peers[i].state != NetAccessPeerState::authorized ||
            (net_peer_caps(app, i) & NET_CAP_STREAM) == 0)
        {
            continue;
        }
        uint8_t out[4];
        bool yours = app->remote.headless_asked[i];
        size_t size = net_stream_write_headless_state(out, sizeof(out), yours, yours);
        net_access_send(&app->net_service.access, i, NetChannel::control, out, size);
    }
}

static void say_back(App* app, bool pause)
{
    if (pause && game_running(app))
    {
        app->ui.user_paused = true;   // it stays paused until the player here goes on
        set_status(app, piccolo_text(&app->strings, Str::status_headless_paused));
    }
    else
    {
        set_status(app, piccolo_text(&app->strings, Str::status_headless_back));
    }
    SDL_Log("Headless: back on the window%s", pause ? " (paused)" : "");
}

static void headless_window_away(App* app)
{
    headless_enter(&app->remote.headless, app->shell.window, &app_icon_images[2],
                   piccolo_text(&app->strings, Str::headless_tooltip), piccolo_text(&app->strings, Str::headless_show),
                   piccolo_text(&app->strings, Str::headless_play_here));
}

// Back on piccolo's window. `pause`: the device that had the game is gone
// (or stopped streaming), so nobody plays it: paused until someone here does.
void headless_back(App* app, bool pause)
{
    if (!app->remote.headless.on)
    {
        return;
    }
    headless_leave(&app->remote.headless, app->shell.window);
    if (app->game.android_background)
    {
        // Android 10 and later refuse this without a tap: the game then waits
        // paused, and the notification says so (app_background.h).
        android_activity_to_front();
    }
    say_back(app, pause);
}

bool headless_game_away(const App* app)
{
    return app->remote.headless.on || app->remote.headless_noise;
}

static bool headless_any_asked(const App* app)
{
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (app->remote.headless_asked[peer])
        {
            return true;
        }
    }
    return false;
}

// A device that leaves stops its stream and then closes: this close to each
// other, it didn't go to GAMEPAD.
constexpr uint64_t HEADLESS_LEAVING_MS = 1000;

void headless_peer_gone(App* app, uint32_t peer, bool connected)
{
    if (peer >= NET_MAX_PEERS)
    {
        return;
    }
    uint64_t now_ms = SDL_GetTicks();
    if (!app->remote.headless_asked[peer])
    {
        uint64_t since_ms = app->remote.headless_pad_ms[peer];
        if (!connected && since_ms != 0 && now_ms - since_ms < HEADLESS_LEAVING_MS && !app_second_linked(app) && game_running(app))
        {
            say_back(app, true);
        }
        app->remote.headless_pad_ms[peer] = connected ? since_ms : 0;
        return;
    }
    app->remote.headless_asked[peer] = false;
    bool gamepad = connected && input_net_peer_port(&app->net.input_net, &app->input, peer) != INPUT_NO_PORT;
    app->remote.headless_pad_ms[peer] = gamepad ? now_ms : 0;
    // With the link cable the others may still play: its console comes back
    // (P1 DISCONNECTED). A game alone pauses: nobody plays it.
    bool nobody = !app_second_linked(app) && !headless_any_asked(app) && !gamepad;
    if (app->remote.headless.on)
    {
        if (gamepad || settings_get_bool(&app->settings, PICCOLO_TRAY_RESTORE))
        {
            headless_back(app, nobody);
        }
        else if (nobody && game_running(app))
        {
            app->ui.user_paused = true;   // in the tray still, until SHOW PICCOLO
        }
    }
    else if (nobody && app->remote.headless_noise)
    {
        app->remote.headless_noise = false;
        say_back(app, true);
    }
    headless_tell(app);
}

// Whether every console that runs is off piccolo's screen (P1 CONNECTED has
// played), at least one by GO HEADLESS.
static bool headless_all_away(const App* app)
{
    if (!game_running(app) || !headless_any_asked(app))
    {
        return false;
    }
    if (!app_second_linked(app))
    {
        return true;
    }
    for (uint32_t console = 1; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        const LinkAway* away = &app->second.away[console];
        if (app_second_runs(app, console) && !(away->away && away->wanted))
        {
            return false;
        }
    }
    return true;
}

void headless_follow(App* app)
{
    AppRemote* remote = &app->remote;
    bool back = remote->headless.back_asked || !game_running(app) || headless_window_restored(&remote->headless, app->shell.window);
    remote->headless.back_asked = false;
    if (back && headless_any_asked(app))
    {
        // SHOW PICCOLO, MENU on the noise, or the game ended: played here again.
        for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
        {
            remote->headless_asked[peer] = false;
        }
        headless_tell(app);
    }
    bool given_back = remote->headless_given_back;
    remote->headless_given_back = false;
    if (remote->headless.on)
    {
        // In the tray until asked back, here or by a device that gives its
        // console back; who disconnects: headless_peer_gone. A guest leaving
        // changes nothing while the owner still plays (Andrés, 2026-12-25).
        if (back || given_back)
        {
            headless_back(app, false);
        }
        return;
    }
    bool away = headless_all_away(app);
    bool tray = settings_get_bool(&app->settings, PICCOLO_MINIMIZE_TO_TRAY);
    if (away && tray)
    {
        remote->headless_noise = false;
        headless_window_away(app);
        SDL_Log("Headless: every console is played on a device");
        return;
    }
    if (remote->headless_noise && !away)
    {
        say_back(app, false);
    }
    remote->headless_noise = away;
}

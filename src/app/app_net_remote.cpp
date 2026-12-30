// What connected devices are told and what they ask for: the game's state,
// the actions, controllers and devices, the speed test, the stream, the
// games list.

#include "app_net_remote.h"

#include "app.h"

#include <cstddef>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app_icon.h"
#include "app_shell.h"
#include "core_config_window.h"
#include "core_session.h"
#include "file_picker.h"
#include "frame_pixel_format.h"
#include "host_hash.h"
#include "input_bindings.h"
#include "input_devices.h"
#include "input_net.h"
#include "libretro_host.h"
#include "libretro_input.h"
#include "libretro_video.h"
#include "net_content.h"
#include "net_games.h"
#include "net_input.h"
#include "net_noise.h"
#include "net_service.h"
#include "net_session.h"
#include "net_settings.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "quick_menu.h"
#include "settings.h"
#include "speed_summary.h"
#include "ui_mode.h"

#include "app_files.h"
#include "app_game.h"
#include "app_states.h"
#include "app_link_ui.h"
#include "app_ui_modes.h"

// --- The game's state -------------------------------------------------------

// game_state (what runs now) to one authorized peer, or to all of them
// (NET_NO_PEER).
void net_send_game_state(App* app, uint32_t peer)
{
    size_t size = net_games_write_state(&app->net.games, &app->game.catalog, app->remote.sent_core.c_str(),
                                        app->remote.sent_content.c_str());
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        // A guest hears what runs too (net_access_send lets game_state through to it).
        NetAccessPeerState state = app->net_service.access.peers[i].state;
        if ((peer == NET_NO_PEER || peer == i) && (state == NetAccessPeerState::authorized || state == NetAccessPeerState::guest))
        {
            net_access_send(&app->net_service.access, i, NetChannel::control, app->net.games.reply.data(), size);
        }
    }
}

// Tells every device when what runs changed, however it changed (LOAD GAME,
// the network, CLOSE GAME, a core that quit). Compared every loop, copied
// only on a change.
void net_follow_game_state(App* app)
{
    bool running = game_running(app);
    const char* core = running ? app->files.marker_core_path.c_str() : "";
    const char* content = running ? app->files.marker_content_path.c_str() : "";
    if (app->remote.sent_core == core && app->remote.sent_content == content)
    {
        return;
    }
    app->remote.sent_core = core;
    app->remote.sent_content = content;
    net_send_game_state(app, NET_NO_PEER);
}

static NetRemoteGame net_remote_game(const App* app)
{
    NetRemoteGame game;
    game.running = game_running(app);
    game.slot = app->session.state_slot;
    game.pause = 0;
    if (game.running)
    {
        // The wire's bits (net_settings.h), not UiPause's: a device reads them.
        const uint32_t pause = app->ui_derived.pause;
        if (app->ui.user_paused)
        {
            game.pause |= NET_PAUSE_USER;
        }
        if ((pause & ui_pause_bit(UiPause::menu)) != 0)
        {
            game.pause |= NET_PAUSE_MENU;
        }
        if ((pause & ui_pause_bit(UiPause::focus)) != 0)
        {
            game.pause |= NET_PAUSE_FOCUS;
        }
        if ((pause & ui_pause_bit(UiPause::controllers)) != 0)
        {
            game.pause |= NET_PAUSE_CONTROLLERS;
        }
        if ((pause & ui_pause_bit(UiPause::background)) != 0)
        {
            game.pause |= NET_PAUSE_BACKGROUND;
        }
        if ((pause & ui_pause_bit(UiPause::pairing)) != 0)
        {
            game.pause |= NET_PAUSE_PAIRING;
        }
    }
    return game;
}

// What a connected device may use here now (its grants, what we offer and it uses).
static NetCaps net_peer_caps(const App* app, uint32_t peer)
{
    return net_access_peer_caps(&app->net_service.access, peer);
}

// --- HEADLESS MODE ----------------------------------------------------------

// GO HEADLESS in a game alone (no consoles linked): whoever played port 1 here
// goes on playing on that device, so the controllers of this machine leave
// port 1 and the device's pads take it (one not joined yet: with its START).
// Not when another device plays there.
static void take_port1(App* app, uint32_t peer)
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

// --- Actions ----------------------------------------------------------------

// The actions one authorized peer may trigger (`id` 0: sent unasked), or
// to all of them (NET_NO_PEER), each with its own level.
void net_send_actions(App* app, uint32_t peer, uint32_t id)
{
    if (!app->net.net_remote_ready)
    {
        return;
    }
    NetRemoteGame game = net_remote_game(app);
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        if ((peer == NET_NO_PEER || peer == i) && app->net_service.access.peers[i].state == NetAccessPeerState::authorized)
        {
            app->remote.actions_caps[i] = net_peer_caps(app, i);
            size_t size = net_remote_write_actions(&app->net.net_remote, id, app->remote.peer_language[i],
                                                   app->paths.root.c_str(), app->remote.actions_caps[i], &game);
            net_access_send(&app->net_service.access, i, NetChannel::control, app->net.net_remote.reply.data(), size);
        }
    }
}

// An action from a device, with the same effect as its hotkey or quick
// menu item.
static void net_do_action(App* app, uint32_t peer, const std::string* key, bool pressed, const char* device)
{
    NetRemoteGame game = net_remote_game(app);
    if (!net_remote_action_allowed(key->c_str(), net_peer_caps(app, peer), &game))
    {
        return;
    }
    if (*key == "fast_forward")
    {
        app->remote.fast_forward[peer] = pressed;   // held until released (or the device leaves)
        return;
    }
    if (*key == "slow_motion")
    {
        app->remote.slow_motion[peer] = pressed;
        return;
    }
    if (!pressed)
    {
        return;   // the others act on the press
    }
    if (*key == "save_state")
    {
        save_state_from(app);
    }
    else if (*key == "load_state")
    {
        load_state_from(app);
    }
    else if (*key == "undo_save_state")
    {
        undo_save_from(app);
    }
    else if (*key == "undo_load_state")
    {
        undo_load_from(app);
    }
    else if (*key == "slot_next" || *key == "slot_previous")
    {
        uint32_t slot = app->session.state_slot;
        if (*key == "slot_next")
        {
            slot = slot >= QUICK_MENU_SLOT_LAST ? QUICK_MENU_SLOT_FIRST : slot + 1;
        }
        else
        {
            slot = slot <= QUICK_MENU_SLOT_FIRST ? QUICK_MENU_SLOT_LAST : slot - 1;
        }
        app->session.state_slot = slot;
        app->modes.quick_menu.slot = slot;
        char status[64];
        std::snprintf(status, sizeof(status), "%s %u", piccolo_text(&app->strings, Str::quick_menu_slot), slot);
        set_status(app, status);
    }
    else if (*key == "pause")
    {
        // The USER pause, the same as here: only a player lifts it (this
        // device, another one, or here), even after this device leaves.
        toggle_user_pause(app);
        if (app->ui.user_paused)
        {
            char status[256];
            std::snprintf(status, sizeof(status), "%s %s", piccolo_text(&app->strings, Str::status_paused_remotely),
                          device);
            set_status(app, status);
        }
    }
    else if (*key == "reset")
    {
        if (soft_reset(app))
        {
            app_leave_main_menu(app);
        }
    }
    else if (*key == "close_game")
    {
        close_game(app);
    }
}

// --- Controllers ------------------------------------------------------------

// The ports the core has, as the quick menu's CONTROLS shows them: as many
// as SETTINGS > INPUT > PORTS says, no more than the core describes. 0 when
// no game runs.
static uint32_t net_core_ports(const App* app)
{
    const LibretroHost* host = app->session.host;
    if (!game_running(app) || host == nullptr)
    {
        return 0;
    }
    return piccolo_settings_ports(&app->settings, host->input_info.port_count);
}

// The port a peer's pad plays on, or -1.
static int32_t net_pad_port(const App* app, uint32_t peer, uint32_t pad)
{
    const InputNetPad* entry = &app->net.input_net.pads[peer][pad];
    if (!entry->active)
    {
        return -1;
    }
    int32_t controller = input_first_controller(&app->input, entry->device);
    return controller < 0 ? -1 : input_controller_port(&app->input, static_cast<uint32_t>(controller));
}

// What the core expects on each port, and where this peer's pads play.
static void net_controllers_for(const App* app, uint32_t peer, NetControllers* controllers)
{
    for (uint32_t pad = 0; pad < NET_CONTROLLERS_PADS; pad++)
    {
        controllers->pad_ports[pad] = static_cast<int8_t>(net_pad_port(app, peer, pad));
    }
    controllers->ports.clear();
    uint32_t ports = net_core_ports(app);
    const LibretroHost* host = app->session.host;
    for (uint32_t p = 0; p < ports; p++)
    {
        NetPort port;
        port.device = host->port_devices[p];
        const LibretroInputInfo* info = &host->input_info;
        if (p < info->port_count)
        {
            for (uint32_t t = 0; t < info->ports[p].count; t++)
            {
                NetPortDevice device;
                device.id = info->ports[p].types[t].id;
                device.name = info->ports[p].types[t].description;
                port.devices.push_back(device);
            }
        }
        for (uint32_t d = 0; d < info->descriptor_count; d++)
        {
            const LibretroInputDescriptor* in = &info->descriptors[d];
            if (in->port != p)
            {
                continue;
            }
            NetPortDescriptor descriptor;
            descriptor.device = static_cast<uint8_t>(in->device);
            descriptor.index = static_cast<uint8_t>(in->index);
            descriptor.id = static_cast<uint8_t>(in->id);
            descriptor.name = in->description;
            port.descriptors.push_back(descriptor);
        }
        controllers->ports.push_back(port);
    }
}

// A summary of what net_controllers_for would say, compared every loop
// (no allocation) to know when to send it again.
static uint64_t net_controllers_summary(const App* app, uint32_t peer)
{
    uint64_t summary = HOST_HASH_START;
    uint32_t values[16] = {};
    uint32_t count = 0;
    for (uint32_t pad = 0; pad < NET_CONTROLLERS_PADS; pad++)
    {
        values[count++] = static_cast<uint32_t>(net_pad_port(app, peer, pad) + 1);
    }
    uint32_t ports = net_core_ports(app);
    values[count++] = ports;
    if (ports > 0)
    {
        values[count++] = app->session.host->input_info.controller_serial;
        values[count++] = app->session.host->input_info.descriptor_serial;
        for (uint32_t p = 0; p < ports && count < 16; p++)
        {
            values[count++] = app->session.host->port_devices[p];
        }
    }
    for (uint32_t i = 0; i < count; i++)
    {
        summary = host_hash_mix(summary, values[i]);
    }
    return summary;
}

void net_send_controllers(App* app, uint32_t peer, uint32_t id)
{
    NetControllers controllers;
    net_controllers_for(app, peer, &controllers);
    size_t size = net_settings_write_controllers(app->net.net_remote.reply.data(), app->net.net_remote.reply.size(), id,
                                                 &controllers);
    net_access_send(&app->net_service.access, peer, NetChannel::control, app->net.net_remote.reply.data(), size);
    app->remote.controllers_sent[peer] = net_controllers_summary(app, peer);
}

// port_device: the device on the port this peer's pad plays on, as the
// quick menu's CONTROLS changes it (the core is told; kept for the core).
static void net_change_port_device(App* app, uint32_t peer, uint8_t pad, uint32_t device_id, const char* device)
{
    int32_t port = net_pad_port(app, peer, pad);
    const LibretroHost* host = app->session.host;
    if (port < 0 || static_cast<uint32_t>(port) >= net_core_ports(app) ||
        static_cast<uint32_t>(port) >= host->input_info.port_count)
    {
        return;   // not on a port, or the core offers nothing to choose there
    }
    const LibretroPortControllers* types = &host->input_info.ports[port];
    bool offered = false;
    for (uint32_t t = 0; t < types->count && !offered; t++)
    {
        offered = types->types[t].id == device_id;
    }
    if (!offered)
    {
        return;
    }
    core_config_set_port_device(app->session.host, &app->settings, static_cast<uint32_t>(port), device_id);
    SDL_Log("Network: %s set port %d to device %u", device, port + 1, device_id);
}

// --- Devices ----------------------------------------------------------------

// Who could play on piccolo's ports now (devices): every controller whose
// device is connected, on a port or not (ports 0: DEVICES' DISABLED column,
// where the device can move it from). `peer` is the device asking (its own
// pads are marked).
static void net_devices_for(const App* app, uint32_t peer, std::vector<NetDevice>* devices)
{
    devices->clear();
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        uint8_t ports = 0;
        for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
        {
            if (input_port_has(&app->input, p, controller))
            {
                ports = static_cast<uint8_t>(ports | (1u << p));
            }
        }
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device == nullptr || !device->connected)
        {
            continue;
        }
        NetDevice entry;
        entry.controller = controller;
        entry.device = device->id;
        entry.ports = ports;
        entry.name = input_controller_label(&app->input, controller);
        entry.kind = device->kind == InputDeviceKind::keyboard ? NetDeviceKind::keyboard
                     : device->kind == InputDeviceKind::mouse  ? NetDeviceKind::mouse
                                                                : NetDeviceKind::gamepad;
        // A paired device's pad: whose, and which of its pads.
        for (uint32_t owner = 0; owner < NET_MAX_PEERS; owner++)
        {
            for (uint32_t pad = 0; pad < NET_INPUT_MAX_PADS; pad++)
            {
                const InputNetPad* net_pad = &app->net.input_net.pads[owner][pad];
                if (net_pad->active && net_pad->device == device->id)
                {
                    entry.kind = NetDeviceKind::network;
                    entry.owner = owner == peer ? NetDeviceOwner::yours : NetDeviceOwner::other;
                    entry.pad = static_cast<uint8_t>(pad);
                }
            }
        }
        devices->push_back(entry);
    }
}

// A summary of net_devices_for, compared every loop (no allocation): a
// controller leaving its port or joining one changes it, so it is sent again.
static uint64_t net_devices_summary(const App* app, uint32_t peer)
{
    uint64_t summary = HOST_HASH_START;
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        uint32_t ports = 0;
        for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
        {
            ports |= input_port_has(&app->input, p, controller) ? (1u << p) : 0u;
        }
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device == nullptr || !device->connected)
        {
            continue;
        }
        uint32_t values[3] = {controller, device->id, ports};
        for (uint32_t i = 0; i < 3; i++)
        {
            summary = host_hash_mix(summary, values[i]);
        }
    }
    return host_hash_mix(summary, peer);
}

static void net_send_devices(App* app, uint32_t peer, uint32_t id)
{
    std::vector<NetDevice> devices;
    net_devices_for(app, peer, &devices);
    size_t size = net_settings_write_devices(app->net.net_remote.reply.data(), app->net.net_remote.reply.size(), id, &devices);
    net_access_send(&app->net_service.access, peer, NetChannel::control, app->net.net_remote.reply.data(), size);
    app->remote.devices_sent[peer] = net_devices_summary(app, peer);
}

// device_port: that controller on that port only (-1: on none), as the quick
// menu's CONTROLS does it. Nothing is saved (START joins again next time).
// A stale controller / device pair (the list changed meanwhile) is ignored:
// the summary check sends the device a fresh `devices`.
static void net_move_device(App* app, uint32_t controller, uint32_t device_id, int8_t port, const char* device)
{
    if (controller >= app->input.controllers.size() || app->input.controllers[controller].device_id != device_id ||
        port >= static_cast<int8_t>(INPUT_PORT_COUNT) || port < -1)
    {
        return;
    }
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        input_port_remove(&app->input, p, controller);
    }
    if (port >= 0)
    {
        input_port_add(&app->input, static_cast<uint32_t>(port), controller);
    }
    SDL_Log("Network: %s moved %s to port %d", device, input_controller_label(&app->input, controller).c_str(), port + 1);
}

// --- Following changes, and the remote's messages ---------------------------

// Every loop: settings that changed (from anywhere) go to the devices with SETTINGS,
// and the action lists again when what they show changed.
void net_follow_remote(App* app)
{
    if (!app->net.net_remote_ready)
    {
        return;
    }
    size_t size = net_remote_next_change(&app->net.net_remote, &app->settings);
    while (size > 0)
    {
        for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
        {
            if (app->net_service.access.peers[i].state == NetAccessPeerState::authorized &&
                (net_peer_caps(app, i) & NET_CAP_SETTINGS) != 0)
            {
                net_access_send(&app->net_service.access, i, NetChannel::control, app->net.net_remote.reply.data(), size);
            }
        }
        size = net_remote_next_change(&app->net.net_remote, &app->settings);
    }
    // A device whose permissions changed (DEVICES): its new welcome went out
    // with net_access_set_grants; its action list follows at once, and what it
    // may no longer use stops: remote play and a FAST FORWARD it holds
    // (STREAM since 2026-11-20; a PAUSE it made stays: only a player lifts
    // it). Speed tests and pads are GAMEPAD.
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        if (app->net_service.access.peers[i].state != NetAccessPeerState::authorized ||
            net_peer_caps(app, i) == app->remote.actions_caps[i])
        {
            continue;
        }
        net_send_actions(app, i, 0);
        if ((net_peer_caps(app, i) & NET_CAP_STREAM) == 0)
        {
            app->remote.fast_forward[i] = false;
            app->remote.slow_motion[i] = false;
            headless_peer_gone(app, i, true);   // remote play (and so the game) needs STREAM
            net_service_set_stream(&app->net_service, i, 0);   // remote play needs STREAM
            app->remote.stream_tuning_set[i] = false;
        }
        if ((net_peer_caps(app, i) & NET_CAP_GAMEPAD) == 0)
        {
            // Pads are GAMEPAD: a device that lost it (net_send_actions above
            // already took the new caps as seen) has its pads unplugged.
            input_net_peer_gone(&app->net.input_net, &app->input, i);
        }
    }
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        if (app->remote.devices_wanted[i] && app->net_service.access.peers[i].state == NetAccessPeerState::authorized &&
            (net_peer_caps(app, i) & NET_CAP_SETTINGS) != 0 && net_devices_summary(app, i) != app->remote.devices_sent[i])
        {
            net_send_devices(app, i, 0);   // someone joined, left or moved
        }
    }
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        if (app->net_service.access.peers[i].state == NetAccessPeerState::authorized &&
            net_controllers_summary(app, i) != app->remote.controllers_sent[i])
        {
            net_send_controllers(app, i, 0);   // a pad joined or left a port, another game, another device
        }
    }
    NetRemoteGame game = net_remote_game(app);
    if (game.running != app->remote.actions_sent.running || game.slot != app->remote.actions_sent.slot ||
        game.pause != app->remote.actions_sent.pause)
    {
        app->remote.actions_sent = game;
        net_send_actions(app, NET_NO_PEER, 0);
    }
}

// Settings and actions messages from a device (net_remote.h).
void net_remote_message(App* app, const NetAccessEvent* event, const char* device)
{
    if (!app->net.net_remote_ready)
    {
        return;
    }
    size_t size = net_remote_answer_settings(&app->net.net_remote, &app->settings, app->paths.root.c_str(),
                                             &app->settings_state.audio_devices, event->data, event->size);
    if (size > 0)
    {
        net_access_send(&app->net_service.access, event->peer, NetChannel::control, app->net.net_remote.reply.data(), size);
        uint32_t request_id = 0;
        uint32_t start = 0;
        std::string language;
        if (event->peer < NET_MAX_PEERS &&
            net_settings_read_request(event->data, event->size, &request_id, &start, &language))
        {
            std::snprintf(app->remote.peer_language[event->peer], sizeof(app->remote.peer_language[event->peer]), "%s",
                          language.c_str());
        }
        return;
    }
    uint32_t id = 0;
    std::string language;
    if (net_settings_read_actions_request(event->data, event->size, &id, &language))
    {
        if (event->peer < NET_MAX_PEERS)
        {
            std::snprintf(app->remote.peer_language[event->peer], sizeof(app->remote.peer_language[event->peer]), "%s",
                          language.c_str());
        }
        NetRemoteGame game = net_remote_game(app);
        size = net_remote_write_actions(&app->net.net_remote, id, language.c_str(), app->paths.root.c_str(),
                                        net_peer_caps(app, event->peer), &game);
        net_access_send(&app->net_service.access, event->peer, NetChannel::control, app->net.net_remote.reply.data(), size);
        return;
    }
    std::string key;
    bool pressed = false;
    if (net_settings_read_action(event->data, event->size, &key, &pressed))
    {
        net_do_action(app, event->peer, &key, pressed, device);
        return;
    }
    if (event->peer >= NET_MAX_PEERS)
    {
        return;
    }
    if (net_settings_read_controllers_request(event->data, event->size, &id))
    {
        net_send_controllers(app, event->peer, id);
        return;
    }
    uint8_t pad = 0;
    uint32_t device_id = 0;
    if (net_settings_read_port_device(event->data, event->size, &pad, &device_id))
    {
        net_change_port_device(app, event->peer, pad, device_id, device);
        return;
    }
    // devices / device_port: SETTINGS (net_access let them through only then);
    // devices_watch, the same list read only, at any capability (the ports' tabs).
    if (net_settings_read_devices_request(event->data, event->size, &id) ||
        net_settings_read_devices_watch(event->data, event->size, &id))
    {
        app->remote.devices_wanted[event->peer] = true;
        net_send_devices(app, event->peer, id);
        return;
    }
    uint32_t controller = 0;
    int8_t port = 0;
    if (net_settings_read_device_port(event->data, event->size, &controller, &device_id, &port))
    {
        net_move_device(app, controller, device_id, port, device);
    }
}

// --- Speed test -------------------------------------------------------------

// A speed test request (net_speed.h; net_access let it through only for
// STREAM devices). One at a time: a request during another is ignored.
void net_speed_request(App* app, const NetAccessEvent* event)
{
    uint32_t id = 0;
    NetSpeedDirection direction = NetSpeedDirection::down;
    uint32_t rate = 0;
    uint32_t duration = 0;
    if (!net_speed_read_request(event->data, event->size, &id, &direction, &rate, &duration) ||
        app->remote.speed_sender.active || app->remote.speed_reporting || app->remote.speed_receiver.active)
    {
        return;
    }
    double now = net_seconds();
    if (direction == NetSpeedDirection::down)
    {
        net_speed_sender_start(&app->remote.speed_sender, id, event->peer, rate, duration, now);
    }
    else
    {
        net_speed_receiver_start(&app->remote.speed_receiver, id, event->peer,
                                 now + static_cast<double>(duration) / 1000.0 + NET_SPEED_GRACE_SECONDS);
    }
}

// speed_result: one step of a device's speed test, as it measured it.
// `device_now`: the device's index in the list as it is now (net_trust_find), -1 when it is gone.
void net_speed_result(App* app, const NetAccessEvent* event, int32_t device_now)
{
    NetSpeedResult result;
    if (device_now < 0 || !net_speed_read_result(event->data, event->size, &result))
    {
        return;
    }
    const uint8_t* key = app->net_service.access.paired.trust.devices[static_cast<size_t>(device_now)].key;
    speed_summary_add(&app->remote.speed_results, key, &result);
}

// Every loop: the down test's packets that are due, and the reports.
void net_speed_update(App* app)
{
    double now = net_seconds();
    NetSpeedSender* sender = &app->remote.speed_sender;
    if (sender->active)
    {
        uint8_t packet[NET_SPEED_PACKET_SIZE];
        uint32_t due = net_speed_sender_due(sender, now);
        for (uint32_t i = 0; i < due; i++)
        {
            size_t size = net_speed_write_data(packet, sizeof(packet), sender->id, sender->sent);
            net_access_send(&app->net_service.access, sender->peer, NetChannel::input, packet, size);
            net_speed_sender_sent(sender, size);   // counted as sent even if ENet dropped it here: that's loss too
        }
        app->remote.speed_reporting = !sender->active;
    }
    uint8_t out[64];
    if (app->remote.speed_reporting)
    {
        NetSpeedReport report;
        report.id = sender->id;
        report.direction = NetSpeedDirection::down;
        report.packets = sender->sent;
        report.bytes = sender->sent_bytes;
        report.seconds = sender->duration;
        size_t size = net_speed_write_report(out, sizeof(out), &report);
        net_access_send(&app->net_service.access, sender->peer, NetChannel::control, out, size);
        app->remote.speed_reporting = false;
    }
    NetSpeedReceiver* receiver = &app->remote.speed_receiver;
    if (receiver->active && now >= receiver->until)
    {
        NetSpeedReport report;
        net_speed_receiver_report(receiver, NetSpeedDirection::up, &report);
        size_t size = net_speed_write_report(out, sizeof(out), &report);
        net_access_send(&app->net_service.access, receiver->peer, NetChannel::control, out, size);
        receiver->active = false;
    }
}

// --- The stream -------------------------------------------------------------

// Which streaming device's stream_tuning applies (the newest request of the
// ones still streaming), and what it gives: told to the devices that asked,
// again whenever it changes (AUTO coming down).
void net_follow_stream_tuning(App* app)
{
    int32_t from = -1;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (app->remote.stream_tuning_set[peer] && app->net_service.stream.flags[peer] != 0 &&
            (from < 0 || app->remote.stream_tuning_order[peer] > app->remote.stream_tuning_order[from]))
        {
            from = static_cast<int32_t>(peer);
        }
    }
    bool changed = from != app->remote.stream_tuning_from ||
                   (from >= 0 && (app->remote.stream_tuning_asked[from].delay != app->remote.stream_tuning.delay ||
                                  app->remote.stream_tuning_asked[from].delay_ms != app->remote.stream_tuning.delay_ms));
    if (changed)
    {
        app->remote.stream_auto_delay = AutoFrameDelay{};   // a new request searches from 0
        app->remote.stream_delay_last_ns = 0;
    }
    app->remote.stream_tuning_from = from;
    app->remote.stream_tuning_on = from >= 0;
    if (from >= 0)
    {
        app->remote.stream_tuning = app->remote.stream_tuning_asked[from];
    }
    // What applies, as each asking device should hear it.
    NetStreamTuning result;
    result.delay = app->remote.stream_tuning_on ? app->remote.stream_tuning.delay : NetStreamDelay::host;
    result.delay_ms = static_cast<uint8_t>(app->picture.frame_delay_ms < 255 ? app->picture.frame_delay_ms : 255);
    // What the running core really does (only cores with their own, for now).
    result.run_ahead = app->session.host != nullptr && game_running(app)
                           ? static_cast<uint8_t>(libretro_host_run_ahead_applied(app->session.host))
                           : 0;
    result.flags = app_shell_wait_for_present(&app->shell) ? NET_STREAM_TUNING_WAITS_FOR_PRESENT : 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (!app->remote.stream_tuning_set[peer])
        {
            continue;
        }
        const NetStreamTuning* sent = &app->remote.stream_tuning_sent[peer];
        if (app->remote.stream_tuning_told[peer] && sent->delay == result.delay && sent->delay_ms == result.delay_ms &&
            sent->run_ahead == result.run_ahead && sent->flags == result.flags)
        {
            continue;
        }
        uint8_t out[8];
        size_t size = net_stream_write_tuning(out, sizeof(out), NET_STREAM_TUNING_RESULT, &result);
        net_access_send(&app->net_service.access, peer, NetChannel::control, out, size);
        app->remote.stream_tuning_sent[peer] = result;
        app->remote.stream_tuning_told[peer] = true;
    }
}

static uint32_t net_peer_offer(const App* app, uint32_t peer);   // (below, with the stream's sources)

// stream_start / stream_stop / keyframe_request (net_stream.h; net_access let
// them through only for STREAM devices).
void net_stream_message(App* app, const NetAccessEvent* event, const char* device)
{
    if (event->size == 0)
    {
        return;
    }
    uint8_t type = event->data[0];
    uint8_t flags = 0;
    bool headless_on = false;
    std::string user_name;
    if (net_stream_read_start(event->data, event->size, &flags))
    {
        net_service_set_stream(&app->net_service, event->peer, flags);
        app->remote.stream_frame_owed = true;
        SDL_Log("Network: %s started remote play%s%s", device, (flags & NET_STREAM_WANT_VIDEO) != 0 ? " (video)" : "",
                (flags & NET_STREAM_WANT_AUDIO) != 0 ? " (audio)" : "");
    }
    else if (type == NET_STREAM_STOP && event->size == 1)
    {
        headless_peer_gone(app, event->peer, true);   // it no longer sees the game
        net_service_set_stream(&app->net_service, event->peer, 0);
        if (event->peer < NET_MAX_PEERS)
        {
            app->remote.stream_tuning_set[event->peer] = false;
        }
        SDL_Log("Network: %s stopped remote play", device);
    }
    else if (net_stream_read_user_name(event->data, event->size, &user_name))
    {
        // (A public room's guest keeps the made-up name multitap-net gave it.)
        const NetAccessPeer* guest = net_access_guest(&app->net_service.access, event->peer);
        if (event->peer < NET_MAX_PEERS && (guest == nullptr || !guest->guest_public))
        {
            std::snprintf(app->remote.user_name[event->peer], sizeof(app->remote.user_name[event->peer]), "%s", user_name.c_str());
        }
    }
    else if (type == NET_STREAM_KEYFRAME_REQUEST && event->size == 1)
    {
        net_service_request_keyframe(&app->net_service, event->peer);
        app->remote.stream_frame_owed = true;
    }
    else if (net_stream_read_go_headless(event->data, event->size, &headless_on))
    {
        // Each device takes its own console (Andrés, 2026-12-25), while it
        // streams a running game, and gives it back. Only the owner's own
        // (paired) devices, never an invited guest (Andrés, 2026-12-16).
        // The window follows (headless_follow).
        bool streaming = event->peer < NET_MAX_PEERS && app->net_service.stream.flags[event->peer] != 0;
        bool owner = event->peer < NET_MAX_PEERS &&
                     app->net_service.access.peers[event->peer].state == NetAccessPeerState::authorized;
        if (headless_on && game_running(app) && streaming && owner)
        {
            app->remote.headless_asked[event->peer] = true;
            take_port1(app, event->peer);
            SDL_Log("Headless: %s took its console", device);
        }
        else if (!headless_on && event->peer < NET_MAX_PEERS && app->remote.headless_asked[event->peer])
        {
            app->remote.headless_asked[event->peer] = false;
            app->remote.headless_given_back = true;
        }
        headless_tell(app);   // the asker learns the result either way
    }
    else if (type == NET_STREAM_CONSOLE_START)
    {
        // ▶ GBA N from a paired device: only the console it was offered, still
        // free (net_peer_offer: never a guest).
        uint32_t console = 0;
        if (net_stream_read_console_start(event->data, event->size, &console) && console == net_peer_offer(app, event->peer))
        {
            SDL_Log("Network: %s starts console %u on its port", device, console);
            if (app_second_start(app, console, nullptr))
            {
                app_second_set_port(app, console, console - 1);
            }
        }
    }
    else if (event->peer < NET_MAX_PEERS &&
             net_stream_read_tuning(event->data, event->size, NET_STREAM_TUNING, &app->remote.stream_tuning_asked[event->peer]))
    {
        app->remote.stream_tuning_set[event->peer] = true;
        app->remote.stream_tuning_order[event->peer] = ++app->remote.stream_tuning_count;
        app->remote.stream_tuning_told[event->peer] = false;   // answered with what applies, below
        SDL_Log("Network: %s asks for frame delay mode %u (%u ms), run-ahead %u", device,
                static_cast<unsigned>(app->remote.stream_tuning_asked[event->peer].delay),
                static_cast<unsigned>(app->remote.stream_tuning_asked[event->peer].delay_ms),
                static_cast<unsigned>(app->remote.stream_tuning_asked[event->peer].run_ahead));
    }
}

void net_follow_silence(App* app)
{
    const NetAccess* access = &app->net_service.access;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        // 0 for anything but a real session or a guest (a link, a peer gone).
        bool silent = net_access_peer_silent_ms(access, peer) >= NET_SESSION_SILENT_MS;
        input_net_set_silent(&app->net.input_net, &app->input, peer, silent);
    }
}

// Under the lock, once a loop: where each device's pads join with START and
// whether they drive the menus. The owner's own (paired) devices join as the
// ones here, on the first free port ("si entra un piccoletto owner es igual"),
// so port 1 beside the keyboard when it shares it;
// invited guests from port 2 ("siempre entra en puerto 2, 3, 4"; Andrés,
// 2026-12-27): port 1 is the owner's, played or not. One of the owner's
// devices at a time may drive the menus (Andrés, 2026-12-16).
void net_follow_join(App* app)
{
    const NetAccess* access = &app->net_service.access;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        NetAccessPeerState state = access->peers[peer].state;
        if (state != NetAccessPeerState::authorized && state != NetAccessPeerState::guest)
        {
            continue;
        }
        bool owner = state == NetAccessPeerState::authorized;
        InputNetJoin join;
        // The page's ?invite (TRY NOW): its guests play the game, a one-player one too.
        join.beside = !owner && app->guest.beside;
        join.from = owner || join.beside ? 0 : 1;
        join.interface = owner;
        for (uint32_t other = 0; other < NET_MAX_PEERS && join.interface; other++)
        {
            join.interface = other == peer || access->peers[other].state != NetAccessPeerState::authorized ||
                             !app->net.input_net.join[other].interface;
        }
        input_net_set_join(&app->net.input_net, &app->input, peer, &join);
    }
}

// The console `port` plays (0-based), port 1's console 1 (the game). 0: none.
static uint32_t port_console(const App* app, uint32_t port)
{
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        if (app_second_state(app, console) == LinkConsoleState::running && app_second_port(app, console) == port)
        {
            return console;
        }
    }
    return port == 0 ? 1 : 0;
}

// The console a streaming device plays: port 1's is console 1 (the game),
// another port's the link cable console it plays. 0: none (no pad on a port
// yet, or on a port no console has). Its first pad on a port decides.
static uint32_t net_peer_played(const App* app, uint32_t peer)
{
    int32_t port = input_net_peer_port(&app->net.input_net, &app->input, peer);
    return port == INPUT_NO_PORT ? 0 : port_console(app, static_cast<uint32_t>(port));
}

static uint16_t cursor_bit(LibretroCursorButton button)
{
    return static_cast<uint16_t>(1u << static_cast<uint32_t>(button));
}

static uint16_t cursor_buttons(uint16_t buttons)
{
    static const LibretroCursorButton CURSOR_BUTTONS[] = {LibretroCursorButton::left, LibretroCursorButton::right,
                                                          LibretroCursorButton::middle};   // in NetPointerButton's order
    uint16_t bits = 0;
    for (uint32_t b = 0; b < static_cast<uint32_t>(NetPointerButton::count); b++)
    {
        if ((buttons & (1u << b)) != 0)
        {
            bits = static_cast<uint16_t>(bits | cursor_bit(CURSOR_BUTTONS[b]));
        }
    }
    return bits;
}

void net_apply_pointers(App* app)
{
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        InputNetCursor pointer;
        const uint32_t* frame = app->picture.view_frame;
        if (!input_net_take_pointer(&app->net.input_net, peer, frame[0], frame[1], &pointer))
        {
            continue;
        }
        int32_t port = input_net_peer_port(&app->net.input_net, &app->input, peer);
        if (port < 0 || port >= static_cast<int32_t>(LIBRETRO_MAX_PORTS))
        {
            continue;
        }
        uint32_t console = net_peer_played(app, peer);
        bool linked = console >= 2;
        LibretroCursorState* cursor = linked ? &app->input_state.console_cursor[console] : &app->input_state.cursor_input.cursor[port];
        uint16_t buttons = cursor_buttons(pointer.buttons);
        if (!cursor->off_screen && cursor->buttons != 0 && buttons == 0)
        {
            continue;   // a mouse here presses: one that only points doesn't take it away
        }
        cursor->off_screen = false;
        cursor->x = pointer.x;
        cursor->y = pointer.y;
        cursor->buttons = buttons;
        cursor->mouse_dx = linked ? static_cast<int16_t>(0) : pointer.dx;   // (each of its frames would count the motion again)
        cursor->mouse_dy = linked ? static_cast<int16_t>(0) : pointer.dy;
    }
}

// Whether its pads may take a port: a paired device with GAMEPAD, a guest let
// in to play (it has no caps: net_access_peer_caps is a paired device's).
static bool net_peer_may_play(const App* app, uint32_t peer)
{
    const NetAccessPeer* guest = net_access_guest(&app->net_service.access, peer);
    if (guest != nullptr)
    {
        return guest->guest_level == NetGuestLevel::play;
    }
    return (net_peer_caps(app, peer) & NET_CAP_GAMEPAD) != 0;
}

// The console a streaming device sees (Andrés, 2026-12-16): the one it plays,
// or console 1 when it plays none (Q1: a guest on port 3 with no GBA 3 sees
// GBA 1). One that may play and has no port yet sees the console of the port
// START will give it: the picture is already its own (Andrés, 2026-12-25: "por
// defecto debe conectarse a la pantalla 2 si es que va a ser p2").
static uint32_t net_peer_console(const App* app, uint32_t peer)
{
    uint32_t console = net_peer_played(app, peer);
    bool seated = input_net_peer_port(&app->net.input_net, &app->input, peer) != INPUT_NO_PORT;
    if (!seated && net_peer_may_play(app, peer))
    {
        const InputNetJoin* join = &app->net.input_net.join[peer];
        int32_t port = join->beside ? static_cast<int32_t>(join->from) : input_ports_next_free(&app->input, join->from);
        console = port >= 0 ? port_console(app, static_cast<uint32_t>(port)) : 0;
    }
    return console != 0 ? console : 1;
}

// Whether a gamepad or the keyboard of this machine's own plays on `port`
// (Q2: a console a device streams stays on piccolo's screen only then;
// Andrés, 2026-12-17: "solo funciona cuando tengo un gamepad conectado, con
// teclado no": the keyboard counts, once it joined). The mouse and
// the touch pad don't count, nor do the network's pads.
static bool local_pad_on_port(const App* app, uint32_t port)
{
    if (port >= INPUT_PORT_COUNT)
    {
        return false;
    }
    const std::vector<uint32_t>* members = &app->input.ports[port];
    for (size_t m = 0; m < members->size(); m++)
    {
        uint32_t controller = (*members)[m];
        if (controller >= app->input.controllers.size())
        {
            continue;
        }
        uint32_t device_id = app->input.controllers[controller].device_id;
        const InputDevice* device = input_devices_find_const(&app->input.devices, device_id);
        if (device == nullptr || !device->connected ||
            (device->kind != InputDeviceKind::gamepad && device->kind != InputDeviceKind::keyboard))
        {
            continue;
        }
        bool remote = false;
        for (uint32_t peer = 0; peer < NET_MAX_PEERS && !remote; peer++)
        {
            for (uint32_t pad = 0; pad < NET_INPUT_MAX_PADS && !remote; pad++)
            {
                const InputNetPad* entry = &app->net.input_net.pads[peer][pad];
                remote = entry->active && entry->device == device_id;
            }
        }
        if (!remote)
        {
            return true;
        }
    }
    return false;
}

// The port that plays console `console`: a link console's own, console 1's
// port 1.
static uint32_t console_port(const App* app, uint32_t console)
{
    return console == 1 ? 0 : app_second_port(app, console);
}

void net_follow_people(App* app)
{
    const NetAccess* access = &app->net_service.access;
    SessionWidgetPeople* people = &app->remote.people;
    *people = SessionWidgetPeople{};
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetAccessPeer* guest = net_access_guest(access, peer);
        int32_t device = access->peers[peer].device;
        bool paired = access->peers[peer].state == NetAccessPeerState::authorized && device >= 0 &&
                      static_cast<size_t>(device) < access->paired.trust.devices.size();
        if (guest == nullptr && !paired)
        {
            continue;
        }
        people->guests = people->guests || guest != nullptr;
        const char* name = app->remote.user_name[peer];
        if (name[0] == '\0')
        {
            name = guest != nullptr ? guest->guest_name : access->paired.trust.devices[static_cast<size_t>(device)].name.c_str();
        }
        bool plays = false;
        for (uint32_t pad = 0; pad < NET_INPUT_MAX_PADS; pad++)
        {
            int32_t port = net_pad_port(app, peer, pad);
            if (port >= 0)
            {
                session_widget_add_player(people, static_cast<uint32_t>(port), name);
                plays = true;
            }
        }
        if (!plays && app->net_service.stream.flags[peer] != 0)
        {
            session_widget_add_watcher(people, name);
        }
    }
}

// Under the lock, once a loop: each streaming device on the source of its
// console (a PORT MANAGER move, a console starting or stopping moves it; the
// service then owes it the new console's info, name and a keyframe), and
// which sources someone watches. A link console keeps its sound only while
// watched. A source that becomes watched is named (stream_console: GBA 2).
void net_follow_stream_sources(App* app)
{
    bool watched[NET_SERVICE_MAX_SOURCES] = {};
    bool played[NET_SERVICE_MAX_SOURCES] = {};
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (app->net_service.stream.flags[peer] == 0)
        {
            continue;
        }
        uint32_t source = net_peer_console(app, peer) - 1;
        net_service_set_stream_source(&app->net_service, peer, source);
        watched[source] = true;
        // Only watching (no port yet, a spectator) counts for nobody's screen:
        // console 1's player never notices who comes and goes (Andrés, 2026-12-25).
        played[source] = played[source] || net_peer_played(app, peer) == source + 1;
    }
    bool joined[NET_SERVICE_MAX_SOURCES] = {};
    bool left[NET_SERVICE_MAX_SOURCES] = {};
    for (uint32_t source = 0; source < NET_SERVICE_MAX_SOURCES; source++)
    {
        joined[source] = played[source] && !app->remote.source_played[source];
        left[source] = !played[source] && app->remote.source_played[source];
        app->remote.source_played[source] = played[source];
    }
    for (uint32_t source = 0; source < NET_SERVICE_MAX_SOURCES; source++)
    {
        uint32_t console = source + 1;
        if (watched[source] && !app->remote.source_watched[source])
        {
            NetStreamConsole named;
            named.number = console;
            char text[NET_STREAM_CONSOLE_NAME_MAX + 1];
            if (app_second_linked(app) || console > 1)
            {
                app_link_ui_console_name(app, console, false, text, sizeof(text));
                named.short_name = text;
                app_link_ui_console_name(app, console, true, text, sizeof(text));
                named.full_name = text;
            }
            net_service_set_console(&app->net_service, source, &named);
        }
        if (console >= 2 && console <= APP_LINK_CONSOLES_MAX && watched[source] != app->remote.source_watched[source])
        {
            app_second_set_stream_sound(app, console, watched[source]);
            app->remote.console_serial[console - 2] = 0;   // its picture goes again for the newcomer
        }
        app->remote.source_watched[source] = watched[source];
    }
    // GO HEADLESS takes the asking device's console from piccolo's screen,
    // whoever else plays it here; the others a device plays go too, as with
    // a player here (Andrés, 2026-12-25).
    bool taken[APP_LINK_CONSOLES_MAX + 1] = {};
    bool any_taken = false;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        uint32_t console = app->remote.headless_asked[peer] ? net_peer_console(app, peer) : 0;
        if (console >= 1 && console <= APP_LINK_CONSOLES_MAX)
        {
            taken[console] = true;
            any_taken = true;
        }
    }
    // A console a device plays leaves piccolo's screen, unless a gamepad
    // here plays it too; only while the link cable runs consoles (a game
    // alone always stays). And only while a gamepad here plays at all: with
    // nobody here playing, piccolo's screen shows every console (Andrés,
    // 2026-12-17: "solo cuando soy player activo me muestra solo la mía").
    bool playing_here = false;
    for (uint32_t console = 1; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        playing_here = playing_here || local_pad_on_port(app, console_port(app, console));
    }
    for (uint32_t console = 1; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        bool away = app_second_linked(app) &&
                    (taken[console] || ((playing_here || any_taken) && played[console - 1] &&
                                        !local_pad_on_port(app, console_port(app, console))));
        // GO HEADLESS's stay as white noise, so whoever is left here sees the
        // player is still there (Andrés, 2026-12-25). With a player here, the
        // guests' leave as without it: only their own console shows.
        app_second_set_away(app, console, away, taken[console] || !playing_here);
        // A console that stays on piccolo's screen still shows a device
        // joining or leaving it (Andrés, 2026-12-18: "cuando no estoy
        // jugando y estoy dejando todos los slots libres igual quiero que en
        // los cuadros que alguien se conecta/desconecta salga la animación").
        uint32_t source = console - 1;
        if (app_second_linked(app) && !away && source < NET_SERVICE_MAX_SOURCES)
        {
            if (joined[source])
            {
                app_second_pulse(app, console, LinkConsoleSignal::connecting);
            }
            else if (left[source])
            {
                app_second_pulse(app, console, LinkConsoleSignal::back);
            }
        }
    }
}

// The console a streaming device may start (Andrés, 2026-12-16, Q1: a
// device whose port has no console sees console 1, and ▶ GBA N): its first
// pad's port N - 1 (port 2 up), while the link cable is offered, console N
// is stopped and the cable takes that many. Only the owner's paired devices:
// an invited guest never starts a console (Andrés, 2026-12-16; multitap-net
// drops its 81 too). 0 = none.
static uint32_t net_peer_offer(const App* app, uint32_t peer)
{
    if (peer >= NET_MAX_PEERS || app->net_service.access.peers[peer].state != NetAccessPeerState::authorized ||
        app->net_service.stream.flags[peer] == 0 || !app_second_supported(app))
    {
        return 0;
    }
    int32_t port = input_net_peer_port(&app->net.input_net, &app->input, peer);
    uint32_t console = port == INPUT_NO_PORT ? 0 : static_cast<uint32_t>(port) + 1;
    bool free = console >= 2 && console <= app_second_max_consoles(app) &&
                app_second_state(app, console) == LinkConsoleState::stopped && net_peer_console(app, peer) == 1;
    return free ? console : 0;
}

void net_follow_console_offers(App* app)
{
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        uint32_t offer = net_peer_offer(app, peer);
        if (offer == app->remote.console_offer_sent[peer])
        {
            continue;
        }
        NetStreamConsole offered;
        offered.number = offer;
        if (offer != 0)
        {
            char text[NET_STREAM_CONSOLE_NAME_MAX + 1];
            app_link_ui_console_name(app, offer, false, text, sizeof(text));
            offered.short_name = text;
            app_link_ui_console_name(app, offer, true, text, sizeof(text));
            offered.full_name = text;
        }
        uint8_t message[2 * NET_STREAM_CONSOLE_NAME_MAX + 16];
        size_t size = net_stream_write_console_offer(message, sizeof(message), &offered);
        if (size > 0)
        {
            net_access_send(&app->net_service.access, peer, NetChannel::control, message, size);
        }
        app->remote.console_offer_sent[peer] = offer;
    }
}

// The link cable consoles someone streams: each one's newest picture and
// its sound to its source. Their timing is the game's (one core, one
// system); their run owns their host, so it isn't read here.
static void net_stream_consoles(App* app, bool owed)
{
    const LibretroHost* game = app->session.host;
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        uint32_t source = console - 1;
        uint64_t* serial = &app->remote.console_serial[console - 2];
        if (!app->remote.source_watched[source])
        {
            continue;
        }
        if (owed)
        {
            *serial = 0;   // a keyframe asked for: its picture goes again
        }
        AppConsoleStream* take = &app->remote.console_stream;
        if (!app_second_take_stream(app, console, serial, take))
        {
            continue;
        }
        if (!take->sound.empty())
        {
            const std::vector<int16_t>* sound = &take->sound;
            if (core_session_slow_motion(&app->session))
            {
                app->remote.console_slowed.clear();
                core_session_add_slowed(take->sound.data(), take->sound.size() / 2, &app->remote.console_slowed);
                sound = &app->remote.console_slowed;
            }
            net_service_submit_audio(&app->net_service, source, sound->data(), sound->size() / 2, app->remote.stream_loop);
        }
        if (!take->new_picture)
        {
            continue;
        }
        NetStreamInfo info;
        info.width = take->width;
        info.height = take->height;
        info.format = FramePixelFormat::xrgb8888;
        info.aspect = static_cast<double>(take->aspect);
        info.fps = game->av_info.timing.fps;
        info.sample_rate = game->av_info.timing.sample_rate;
        net_service_submit_frame(&app->net_service, source, take->pixels.data(), take->width, take->height,
                                 FramePixelFormat::xrgb8888, app->remote.stream_loop, &info);
    }
}

// The room each watched source needs, made before its first frame so handing
// frames over doesn't allocate: the core's largest picture and a tenth of a
// second of sound. Again when a game with a larger picture starts.
static void net_reserve_streams(App* app)
{
    const retro_system_av_info* av = &app->session.host->av_info;
    size_t picture = static_cast<size_t>(av->geometry.max_width) * av->geometry.max_height * 4;
    size_t audio = av->timing.sample_rate > 0.0 ? static_cast<size_t>(av->timing.sample_rate / 10.0) : 0;
    for (uint32_t source = 0; source < NET_SERVICE_MAX_SOURCES; source++)
    {
        if (app->remote.source_watched[source])
        {
            net_service_reserve_source(&app->net_service, source, picture, audio);
        }
    }
}

// After the frames of this loop ran: the frame shown and the audio heard go
// to the network thread (it codes and sends; this loop never waits for it).
// With run-ahead (later) this stays the shown frame and the real timeline's
// audio, numbered by this loop.
// Also called when no frame ran but one is owed (a stream started or asked
// for a keyframe while paused): the network thread codes keyframes only
// from a frame handed over after the request, so the last shown frame goes
// again, or a paused game would show that device nothing until it resumes.
void net_stream_frame(App* app)
{
    bool owed = app->remote.stream_frame_owed;
    app->remote.stream_frame_owed = false;
    if (!app->remote.streaming || !game_running(app))
    {
        app->session.captured_audio.clear();
        return;
    }
    if (owed)
    {
        app->remote.stream_serial = 0;   // the same core frame again (serials start at 1)
    }
    app->remote.stream_loop++;
    net_reserve_streams(app);
    net_stream_consoles(app, owed);
    if (!app->remote.source_watched[0])
    {
        app->session.captured_audio.clear();
        return;   // no device watches console 1: nothing of it is coded
    }
    const LibretroHost* host = app->session.host;
    if (!app->session.captured_audio.empty())
    {
        net_service_submit_audio(&app->net_service, 0, app->session.captured_audio.data(),
                                 app->session.captured_audio.size() / 2, app->remote.stream_loop);
        app->session.captured_audio.clear();
    }
    const LibretroVideoFrame* video = &host->video;
    if (video->format != RETRO_PIXEL_FORMAT_RGB565 && video->format != RETRO_PIXEL_FORMAT_0RGB1555 &&
        video->format != RETRO_PIXEL_FORMAT_XRGB8888)
    {
        return;   // the HDR formats aren't streamed
    }
    FramePixelFormat format = core_session_pixel_format(video->format);
    if (video->pixels == nullptr || video->width == 0 || video->height == 0 || video->serial == app->remote.stream_serial)
    {
        return;   // nothing new to show
    }
    app->remote.stream_serial = video->serial;
    NetStreamInfo info;
    info.width = video->width;
    info.height = video->height;
    info.format = format;
    info.aspect = static_cast<double>(host->av_info.geometry.aspect_ratio);
    info.fps = host->av_info.timing.fps;
    info.sample_rate = host->av_info.timing.sample_rate;
    // What each device's pad said when this frame ran: the device measures its
    // whole latency with it. Not for an old frame sent again, nor for the link
    // consoles (their frames run on their own).
    uint32_t inputs[NET_MAX_PEERS] = {};
    for (uint32_t peer = 0; peer < NET_MAX_PEERS && !owed; peer++)
    {
        inputs[peer] = input_net_peer_frame(&app->net.input_net, peer);
    }
    net_service_submit_frame(&app->net_service, 0, video->pixels, video->width, video->height, format,
                             app->remote.stream_loop, &info, inputs);
}

// --- Games ------------------------------------------------------------------

// A control message from a paired device (net_games.h). Folders and cores
// are read when asked, never every frame.
void net_games_message(App* app, const NetAccessEvent* event, const char* device)
{
    uint8_t type = event->size > 0 ? event->data[0] : 0;
    if (type < static_cast<uint8_t>(NetContentMessage::cores_request) ||
        type > static_cast<uint8_t>(NetContentMessage::load_result))
    {
        return;   // not ours (yet)
    }
    std::vector<std::string> game_folders;
    piccolo_settings_game_folders(&app->settings, &game_folders);
    net_games_set_folders(&app->net.games, &game_folders);

    size_t size = net_games_answer(&app->net.games, &app->game.catalog, event->data, event->size);
    if (size > 0)
    {
        net_access_send(&app->net_service.access, event->peer, NetChannel::control, app->net.games.reply.data(), size);
        return;
    }
    uint32_t id = 0;
    NetContentStatus status = NetContentStatus::failed;
    FilePickerChoice choice;
    if (!net_games_load(&app->net.games, &app->game.catalog, event->data, event->size, &id, &status, &choice))
    {
        return;   // a result type, or a damaged request: nothing to answer
    }
    if (status != NetContentStatus::ok || app->game.has_pending_start || app->net.load_waiting)
    {
        if (status == NetContentStatus::ok)
        {
            status = NetContentStatus::failed;   // another start is already on its way
        }
        uint8_t reply[16];
        size_t reply_size = net_content_write_load_result(reply, sizeof(reply), id, status);
        net_access_send(&app->net_service.access, event->peer, NetChannel::control, reply, reply_size);
        return;
    }
    SDL_Log("Network: %s starts %s %s", device, choice.core_path, choice.content_path);
    app->game.pending_start = choice;   // started at the top of the next loop, like LOAD GAME's
    app->game.has_pending_start = true;
    app->settings_state.picker.open = false;      // what was being picked here is overtaken
    app->net.load_waiting = true;
    app->net.load_peer = event->peer;
    app->net.load_id = id;
}

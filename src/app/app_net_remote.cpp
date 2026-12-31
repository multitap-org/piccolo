// What connected devices are told and what they ask for: the game's state,
// the actions, controllers and devices, the speed test, the games list.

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
#include "app_headless.h"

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
NetCaps net_peer_caps(const App* app, uint32_t peer)
{
    return net_access_peer_caps(&app->net_service.access, peer);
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
int32_t net_pad_port(const App* app, uint32_t peer, uint32_t pad)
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

bool net_pad_of(const App* app, uint32_t device_id, uint32_t* peer, uint32_t* pad)
{
    for (uint32_t p = 0; p < NET_MAX_PEERS; p++)
    {
        for (uint32_t i = 0; i < NET_INPUT_MAX_PADS; i++)
        {
            const InputNetPad* entry = &app->net.input_net.pads[p][i];
            if (entry->active && entry->device == device_id)
            {
                *peer = p;
                *pad = i;
                return true;
            }
        }
    }
    return false;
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
        uint32_t owner = 0;
        uint32_t pad = 0;
        if (net_pad_of(app, device->id, &owner, &pad))
        {
            entry.kind = NetDeviceKind::network;
            entry.owner = owner == peer ? NetDeviceOwner::yours : NetDeviceOwner::other;
            entry.pad = static_cast<uint8_t>(pad);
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
        net_send_actions(app, event->peer, id);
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

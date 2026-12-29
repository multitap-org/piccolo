#include "net_window.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "net_trust.h"
#include "piccolo_settings.h"
#include "bytes_text.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_LINK
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"
#include "ui_toolkit.h"

// --- State: what the tab shows ----------------------------------------------

static NetWindowDevice* device_of(NetWindowState* state, const uint8_t* key)
{
    for (size_t i = 0; i < state->devices.size(); i++)
    {
        if (std::memcmp(state->devices[i].record.key, key, NET_KEY_SIZE) == 0)
        {
            return &state->devices[i];
        }
    }
    return nullptr;
}

void net_window_off_text(const Localization* strings, bool enabled, uint16_t port, char* out, size_t capacity)
{
    if (!enabled)
    {
        std::snprintf(out, capacity, "%s", piccolo_text(strings, Str::net_off));
        return;
    }
    std::snprintf(out, capacity, "%s %u", piccolo_text(strings, Str::net_listen_failed), static_cast<unsigned>(port));
}

void net_window_state(NetWindowState* state, const Settings* settings, const Localization* strings,
                      const NetAccess* access, const NetShareLinkStatus* link, uint16_t listen_failed_port,
                      uint16_t discovery_failed_port,
                      const char* this_device, const std::vector<NetSpeedSummary>* speed, bool internet,
                      NetCaps offers, NetCaps uses)
{
    state->settings = settings;
    state->strings = strings;
    state->network = access != nullptr;
    state->listen_failed_port = listen_failed_port;
    state->discovery_failed_port = discovery_failed_port;
    state->this_device = this_device;
    state->internet = internet;
    state->beacon = NetBeaconStatus::off;
    state->offers = offers;
    state->uses = uses;
    state->link_known = link != nullptr;
    state->devices_known = access != nullptr || link != nullptr;
    // The NetAccess's last load while networking runs, else FILE MANAGER's
    // connection's (the same file: review n14).
    state->devices_unreadable = access != nullptr ? !access->paired.readable : link != nullptr && !link->trust_readable;
    state->devices.clear();
    state->link_connected = false;
    state->link_name.clear();
    state->link_caps = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        state->peers[peer] = {};
    }
    // The paired devices: the NetAccess's copy while it runs (pairings land
    // there first), else FILE MANAGER's (the same file).
    const std::vector<NetTrustedDevice>* records = nullptr;
    if (access != nullptr)
    {
        records = &access->paired.trust.devices;
    }
    else if (link != nullptr)
    {
        records = &link->paired_devices;
    }
    for (size_t i = 0; records != nullptr && i < records->size(); i++)
    {
        NetWindowDevice device;
        device.record = (*records)[i];
        state->devices.push_back(device);
    }
    if (link != nullptr)
    {
        for (size_t i = 0; i < link->paired_devices.size() && i < link->paired_online.size(); i++)
        {
            NetWindowDevice* device = device_of(state, link->paired_devices[i].key);
            if (device != nullptr)
            {
                device->online = link->paired_online[i] != 0 ? 1 : 0;
            }
        }
        if (link->state == NetShareLinkState::ready)
        {
            state->link_connected = true;
            state->link_name = link->host_name;
            state->link_caps = link->caps;
            if (link->device >= 0 && static_cast<size_t>(link->device) < link->paired_devices.size())
            {
                NetWindowDevice* device = device_of(state, link->paired_devices[static_cast<size_t>(link->device)].key);
                if (device != nullptr)
                {
                    device->connected = true;
                    device->record.granted = link->caps;   // what it says now
                }
            }
        }
    }
    if (access == nullptr)
    {
        return;
    }
    // INTERNET STATUS: what the beacon says, UDP and signaling together
    // (net_access_internet_status; a browser has only signaling).
    state->beacon = net_access_internet_status(access);
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetAccessPeer* entry = &access->peers[peer];
        if (entry->state != NetAccessPeerState::authorized || entry->device < 0 ||
            static_cast<size_t>(entry->device) >= access->paired.trust.devices.size())
        {
            continue;
        }
        const NetTrustedDevice* record = &access->paired.trust.devices[static_cast<size_t>(entry->device)];
        NetWindowPeer* row = &state->peers[peer];
        row->connected = true;
        std::memcpy(row->key, record->key, NET_KEY_SIZE);
        row->name = record->name;
        row->caps = net_access_peer_caps(access, peer);
        NetAddress address;
        if (net_access_peer_address(access, peer, &address))
        {
            row->has_address = true;
            net_address_to_text(address, row->address, sizeof(row->address));
        }
        row->has_stats = net_access_peer_stats(access, peer, &row->stats);
        row->speed = speed_summary_find(speed, record->key);
        NetWindowDevice* device = device_of(state, record->key);
        if (device != nullptr)
        {
            device->connected = true;
        }
    }
}

// --- Drawing: the INTERNET rows ---------------------------------------------

// DEVICE ID: this device's key in short (net_key_fingerprint), the same the
// other device shows when it pairs with this one. Not a field: it can't be
// typed, only made again with REGENERATE, after a NO / YES question (every
// pairing is lost; Andrés, 2026-12-20). The button goes under it: next to it,
// it covered the ID's end (Andrés, 2026-12-29).
static void draw_device_id(NetWindow* window, const NetWindowState* state, const SettingsUiContext* rows, NetWindowAction* action)
{
    const Localization* strings = state->strings;
    RetroUiRow row = {};
    row.id = "this_device";
    row.label = piccolo_text(strings, Str::net_this_device);
    row.help = piccolo_text(strings, Str::net_this_device_help);
    row.label_width = settings_ui_value_column(rows);   // (no boxes: their room too)
    retro_ui_row_begin(&row);
    retro_ui_label(state->this_device[0] != '\0' ? state->this_device : "-");
    settings_ui_to_value_column(rows);
    retro_ui_begin_disabled(state->this_device[0] == '\0');   // no key yet: nothing to make again
    if (retro_ui_button(piccolo_text(strings, Str::net_regenerate)))
    {
        window->regenerate_asking = true;
    }
    retro_ui_end_disabled();
    retro_ui_item_tooltip(piccolo_text(strings, Str::net_regenerate_help));
    retro_ui_row_end(&row);
    RetroUiAnswer answer = net_caps_ui_question(strings, "net_regenerate", piccolo_text(strings, Str::net_regenerate_title),
                                                piccolo_text(strings, Str::net_regenerate_text), window->regenerate_asking);
    if (answer == RetroUiAnswer::yes)
    {
        action->regenerate_identity = true;
    }
    if (answer != RetroUiAnswer::none)
    {
        window->regenerate_asking = false;
    }
}

Str net_window_beacon_text(NetBeaconStatus status)
{
    switch (status)
    {
    case NetBeaconStatus::off:           return Str::net_beacon_off;
    case NetBeaconStatus::waiting:       return Str::net_beacon_waiting;
    case NetBeaconStatus::registered:    return Str::net_beacon_registered;
    case NetBeaconStatus::symmetric_nat: return Str::net_beacon_symmetric;
    case NetBeaconStatus::unreachable:   return Str::net_beacon_unreachable;
    }
    return Str::net_beacon_off;
}

// STATUS: what the beacon says (net_window_state), a light and one word; what
// it means is its tooltip (Andrés, 2026-12-20: "status solo va ready", the
// light kept).
static void draw_beacon_status(const NetWindowState* state, float label_width)
{
    const Localization* strings = state->strings;
    Str text = net_window_beacon_text(state->beacon);
    uint32_t light = NET_LIGHT_OFF;
    const char* help = nullptr;
    switch (state->beacon)
    {
    case NetBeaconStatus::off:
        light = NET_LIGHT_OFF;
        break;
    case NetBeaconStatus::waiting:
        light = NET_LIGHT_WAIT;
        help = piccolo_text(strings, Str::net_beacon_waiting_help);
        break;
    case NetBeaconStatus::registered:
        light = NET_LIGHT_GOOD;
        help = piccolo_text(strings, Str::net_beacon_registered_help);
        break;
    case NetBeaconStatus::symmetric_nat:
        light = NET_LIGHT_WAIT;
        help = piccolo_text(strings, Str::net_beacon_symmetric_help);
        break;
    case NetBeaconStatus::unreachable:
        light = NET_LIGHT_BAD;
        help = piccolo_text(strings, Str::net_beacon_unreachable_help);
        break;
    }
    RetroUiRow row = {};
    row.id = "beacon_status";
    row.label = piccolo_text(strings, Str::net_beacon_status);
    row.help = piccolo_text(strings, Str::net_beacon_status_help);
    row.label_width = label_width;
    retro_ui_row_begin(&row);
    net_caps_ui_light(light, retro_ui_line_height());
    if (state->beacon == NetBeaconStatus::off)
    {
        retro_ui_dim_label(piccolo_text(strings, text), help);
    }
    else
    {
        retro_ui_label(piccolo_text(strings, text));
        if (help != nullptr)
        {
            retro_ui_disabled_item_tooltip(help);
        }
    }
    retro_ui_row_end(&row);
}

// BEACON SERVER: DEFAULT or CUSTOM; CUSTOM shows ADDRESS under it, the field
// for the server's address (Andrés, 2026-12-20). The setting is still the
// address: DEFAULT is its default.
static void draw_beacon_server(NetWindow* window, const NetWindowState* state, const SettingsUiContext* rows)
{
    const Localization* strings = state->strings;
    const SettingDescriptor* descriptor = settings_find(state->settings, PICCOLO_NET_BEACON);
    const char* value = settings_get_text(state->settings, PICCOLO_NET_BEACON);
    if (settings_ui_reset_all() && rows->edit != nullptr)
    {
        window->beacon_custom = false;   // RESET ALL: DEFAULT
        settings_ui_edit_reset(rows->edit, SettingLayer::global, PICCOLO_NET_BEACON);
    }
    bool custom = window->beacon_custom || (descriptor != nullptr && std::strcmp(value, descriptor->default_value) != 0);
    // Both rows keep RESET's room, as the setting rows do: the controls end where theirs do.
    RetroUiRow row = {};
    row.id = "beacon_server";
    row.label = piccolo_text(strings, Str::setting_net_beacon);
    row.help = piccolo_text(strings, Str::setting_net_beacon_help);
    row.label_width = settings_ui_value_column(rows);   // (no boxes: their room too)
    row.end_button = piccolo_text(strings, Str::reset);
    row.end_button_hidden = true;
    retro_ui_row_begin(&row);
    const char* choices[2] = {piccolo_text(strings, Str::net_beacon_default), piccolo_text(strings, Str::net_beacon_custom)};
    uint32_t shown = custom ? 1u : 0u;
    retro_ui_next_choice_arrows(shown == 1, shown == 0);
    bool open = retro_ui_begin_choice("value", choices[shown]);
    int32_t step = retro_ui_choice_step();
    uint32_t picked = step < 0 ? 0u : step > 0 ? 1u : shown;
    if (open)
    {
        for (uint32_t i = 0; i < 2; i++)
        {
            picked = retro_ui_choice_item(i, choices[i], i == shown) ? i : picked;
        }
        retro_ui_end_choice();
    }
    retro_ui_row_end(&row);
    if (picked != shown)
    {
        window->beacon_custom = picked == 1;
        if (picked == 0 && rows->edit != nullptr)
        {
            settings_ui_edit_reset(rows->edit, SettingLayer::global, PICCOLO_NET_BEACON);   // DEFAULT: the default again
        }
        custom = picked == 1;
    }
    if (!custom)
    {
        return;
    }
    RetroUiRow address = {};
    address.id = "beacon_address";
    address.label = piccolo_text(strings, Str::net_beacon_address);
    address.help = piccolo_text(strings, Str::net_beacon_address_help);
    address.label_width = settings_ui_value_column(rows);
    address.end_button = piccolo_text(strings, Str::reset);
    address.end_button_hidden = true;
    retro_ui_row_begin(&address);
    SettingRowAction action = {};
    uint32_t max_characters = descriptor != nullptr && descriptor->max > 0 ? static_cast<uint32_t>(descriptor->max) : 0;
    if (retro_ui_text_field_max("value", nullptr, value, action.text, sizeof(action.text), max_characters))
    {
        action.edit = SettingRowEdit::set_text;
        settings_ui_add_edit(rows, PICCOLO_NET_BEACON, &action);
    }
    retro_ui_row_end(&address);
}

// INTERNET: being reachable from outside this network through the beacon.
// Open at first (Andrés, 2026-12-20). The rows under the checkbox mean
// nothing while it's off: greyed then (Andrés, testing round 1).
static void draw_internet(NetWindow* window, const NetWindowState* state, const SettingsUiContext* rows, NetWindowAction* action)
{
    const Localization* strings = state->strings;
    if (!settings_ui_section("internet", piccolo_text(strings, Str::net_section_internet), nullptr, true))
    {
        return;
    }
    // The browser: the beacon is its only way (no UDP), the checkbox shows checked and greyed.
    retro_ui_begin_disabled(PICCOLO_BROWSER);
    settings_ui_row(rows, PICCOLO_NET_INTERNET, nullptr);
    retro_ui_end_disabled();
    retro_ui_begin_disabled(!state->internet);
    if (settings_ui_unseen())
    {
        settings_ui_row(rows, PICCOLO_NET_BEACON, nullptr);   // RESET ALL with the section folded: back to DEFAULT
    }
    else
    {
        draw_beacon_server(window, state, rows);
        draw_device_id(window, state, rows, action);
        draw_beacon_status(state, settings_ui_value_column(rows));
    }
    retro_ui_end_disabled();
}

// --- Drawing: the tab -------------------------------------------------------

void net_window_draw_tab(NetWindow* window, const NetWindowState* state, float label_width,
                         NetWindowAction* action)
{
    const Localization* strings = state->strings;
    SettingsUiContext rows;
    rows.settings = state->settings;
    rows.edit = &action->setting;
    rows.strings = strings;
    rows.scope = SettingLayer::global;
    rows.label_width = label_width;
    settings_ui_row(&rows, PICCOLO_NET_ENABLED, nullptr);
    settings_ui_row(&rows, PICCOLO_NET_NAME, nullptr);
    settings_ui_row(&rows, PICCOLO_NET_USER_NAME, nullptr);
    settings_ui_row(&rows, PICCOLO_NET_PORT, nullptr);
    draw_internet(window, state, &rows, action);
}

// --- Apply ------------------------------------------------------------------

// The device with `key` in FILE MANAGER's list, or -1.
static int32_t link_device(const NetShareLinkStatus* status, const uint8_t* key)
{
    for (size_t i = 0; status != nullptr && i < status->paired_devices.size(); i++)
    {
        if (std::memcmp(status->paired_devices[i].key, key, NET_KEY_SIZE) == 0)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

// A device with `key` is connected to us right now (the NetAccess side).
static bool access_connected(const NetAccess* access, const uint8_t* key)
{
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        const NetAccessPeer* peer = &access->peers[i];
        if (peer->state == NetAccessPeerState::authorized && std::memcmp(peer->key, key, NET_KEY_SIZE) == 0)
        {
            return true;
        }
    }
    return false;
}

bool net_window_apply(const NetWindowAction* action, Settings* settings, NetAccess* access, NetShareLink* link,
                      const NetShareLinkStatus* link_status)
{
    SettingsUiEdit edit = action->setting;
    bool changed = settings_ui_apply_edit(settings, &edit);
    // GRANTED HERE and FORGET: by key, on whichever side runs (both keep the
    // same file: the other reloads it).
    if (action->set_grants || action->forget)
    {
        int32_t device = access != nullptr ? net_trust_find(&access->paired.trust, action->key) : -1;
        int32_t linked = link != nullptr ? link_device(link_status, action->key) : -1;
        if (device >= 0 && action->set_grants)
        {
            net_access_set_grants(access, static_cast<uint32_t>(device), action->grants);
        }
        else if (linked >= 0 && action->set_grants)
        {
            net_share_link_set_grants(link, static_cast<uint32_t>(linked), action->grants);
        }
        // FORGET tells the device whenever it can be told (review n15): a
        // device connected to us is told by the NetAccess; otherwise SHARE's
        // connection tells it if it's connected there or answers on this
        // network (it connects to tell it), else it's forgotten here only.
        // Either side's change reaches the other through the file.
        bool connected_here = device >= 0 && access_connected(access, action->key);
        if (device >= 0 && action->forget && (connected_here || linked < 0))
        {
            net_access_remove_device(access, static_cast<uint32_t>(device));   // tells it, if connected
        }
        else if (linked >= 0 && action->forget)
        {
            net_share_link_forget_host_reachable(link, static_cast<uint32_t>(linked));
        }
    }
    // DISCONNECT names a connection as drawn: closed only if it's still that
    // device's (the network thread may have given the slot to another since).
    if (access != nullptr && action->disconnect && action->disconnect_peer < NET_MAX_PEERS)
    {
        const NetAccessPeer* peer = &access->peers[action->disconnect_peer];
        if (peer->state == NetAccessPeerState::authorized &&
            std::memcmp(peer->key, action->disconnect_key, NET_KEY_SIZE) == 0)
        {
            net_access_close(access, action->disconnect_peer);
        }
    }
    if (link != nullptr && action->disconnect_link)
    {
        net_share_link_disconnect(link);
    }
    return changed;
}

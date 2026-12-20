#include "net_window.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "net_trust.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_LINK
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"
#include "ui_toolkit.h"

// The lights of STATUS and of the devices' cards (0xAARRGGBB): our own, the
// same in every theme, as the settings' markers.
constexpr uint32_t LIGHT_GOOD = 0xFF50D060u;   // green: ready, connected, online
constexpr uint32_t LIGHT_WAIT = 0xFFE0B040u;   // amber: connecting, or ready with a doubt
constexpr uint32_t LIGHT_BAD  = 0xFFE05050u;   // red: the beacon doesn't answer
constexpr uint32_t LIGHT_OFF  = 0xFF707070u;   // grey: off, offline

// A light: a square two thirds of the font tall, in the middle of a line
// `height` tall, then the next item on the same line.
static void draw_light(uint32_t argb, float height)
{
    float size = std::floor(retro_ui_font_size() * 2.0f / 3.0f);
    size = size < 2.0f ? 2.0f : size;
    retro_ui_canvas(size, height);
    retro_ui_canvas_rect(0.0f, std::floor((height - size) * 0.5f), size, size, argb);
    retro_ui_same_line();
}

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
    // The NetAccess's last load while networking runs, else FILE TRANSFER's
    // connection's (the same file: review n14).
    state->devices_unreadable = access != nullptr ? !access->trust_readable : link != nullptr && !link->trust_readable;
    state->devices.clear();
    state->link_connected = false;
    state->link_name.clear();
    state->link_caps = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        state->peers[peer] = {};
    }
    // The paired devices: the NetAccess's copy while it runs (pairings land
    // there first), else FILE TRANSFER's (the same file).
    const std::vector<NetTrustedDevice>* records = nullptr;
    if (access != nullptr)
    {
        records = &access->trust.devices;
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
            static_cast<size_t>(entry->device) >= access->trust.devices.size())
        {
            continue;
        }
        const NetTrustedDevice* record = &access->trust.devices[static_cast<size_t>(entry->device)];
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
// pairing is lost; Andrés, 2026-12-20).
static void draw_device_id(NetWindow* window, const NetWindowState* state, float label_width, NetWindowAction* action)
{
    const Localization* strings = state->strings;
    RetroUiRow row = {};
    row.id = "this_device";
    row.label = piccolo_text(strings, Str::net_this_device);
    row.help = piccolo_text(strings, Str::net_this_device_help);
    row.label_width = label_width;
    row.end_button = piccolo_text(strings, Str::net_regenerate);
    row.end_button_help = piccolo_text(strings, Str::net_regenerate_help);
    row.end_button_hidden = state->this_device[0] == '\0';   // no key yet: nothing to make again
    retro_ui_row_begin(&row);
    retro_ui_label(state->this_device[0] != '\0' ? state->this_device : "-");
    if (retro_ui_row_end(&row))
    {
        window->regenerate_asking = true;
    }
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiQuestion question = {};
    question.id = "net_regenerate";
    question.title = piccolo_text(strings, Str::net_regenerate_title);
    question.text = piccolo_text(strings, Str::net_regenerate_text);
    question.yes = piccolo_text(strings, Str::net_forget_yes);
    question.no = piccolo_text(strings, Str::net_forget_no);
    question.width = static_cast<float>(static_cast<int>(screen_width * 0.4f));
    question.no_first = true;   // a stray ACCEPT changes nothing
    RetroUiAnswer answer = retro_ui_question(&question, window->regenerate_asking);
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
    uint32_t light = LIGHT_OFF;
    const char* help = nullptr;
    switch (state->beacon)
    {
    case NetBeaconStatus::off:
        light = LIGHT_OFF;
        break;
    case NetBeaconStatus::waiting:
        light = LIGHT_WAIT;
        help = piccolo_text(strings, Str::net_beacon_waiting_help);
        break;
    case NetBeaconStatus::registered:
        light = LIGHT_GOOD;
        help = piccolo_text(strings, Str::net_beacon_registered_help);
        break;
    case NetBeaconStatus::symmetric_nat:
        light = LIGHT_WAIT;
        help = piccolo_text(strings, Str::net_beacon_symmetric_help);
        break;
    case NetBeaconStatus::unreachable:
        light = LIGHT_BAD;
        help = piccolo_text(strings, Str::net_beacon_unreachable_help);
        break;
    }
    RetroUiRow row = {};
    row.id = "beacon_status";
    row.label = piccolo_text(strings, Str::net_beacon_status);
    row.help = piccolo_text(strings, Str::net_beacon_status_help);
    row.label_width = label_width;
    retro_ui_row_begin(&row);
    draw_light(light, retro_ui_line_height());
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
        draw_device_id(window, state, settings_ui_value_column(rows), action);   // (no boxes: their room too)
        draw_beacon_status(state, settings_ui_value_column(rows));
    }
    retro_ui_end_disabled();
}

// --- Drawing: DEVICES, the columns and a card's parts -----------------------

// The geometry DEVICES' two columns share, in window pixels: the
// backgrounds are drawn before the cards over them, so every card of a
// column is as tall.
struct DeviceColumns
{
    float top = 0.0f;       // the columns' top, down from the window's (area's) top
    float left = 0.0f;      // the first column's left edge
    float width[2] = {};    // each column's
    float gap = 0.0f;       // between the two columns
    float pad = 0.0f;       // inside a column and a card
    float header = 0.0f;    // the column's title line
    float card[2] = {};     // a card's height, per column
    float card_gap = 0.0f;  // between two cards
    float height = 0.0f;    // the columns' height (the taller one's)
};

static float column_x(const DeviceColumns* columns, uint32_t column)
{
    return column == 0 ? columns->left : columns->left + columns->width[0] + columns->gap;
}

// Where card `index` of `column` starts, down from the window's top.
static float card_y(const DeviceColumns* columns, uint32_t column, uint32_t index)
{
    return columns->top + columns->pad + columns->header +
           static_cast<float>(index) * (columns->card[column] + columns->card_gap);
}

// A column's background and its `count` cards' (one canvas each column, so
// the line holds them side by side).
static void draw_column_background(const DeviceColumns* columns, uint32_t column, uint32_t count)
{
    const RetroUiPalette* palette = retro_ui_palette();
    if (column > 0)
    {
        retro_ui_same_line_at(column_x(columns, column));
    }
    float width = columns->width[column];
    retro_ui_canvas(width, columns->height);
    retro_ui_canvas_rect(0.0f, 0.0f, width, columns->height, palette->field_face);
    for (uint32_t i = 0; i < count; i++)
    {
        retro_ui_canvas_rect(columns->pad, card_y(columns, column, i) - columns->top, width - 2.0f * columns->pad,
                             columns->card[column], palette->panel_face);
    }
}

// A column's title, or `empty` (dimmed, where the first card would be).
static void draw_column_title(const DeviceColumns* columns, uint32_t column, const char* title, uint32_t count,
                              const char* empty)
{
    float x = column_x(columns, column) + columns->pad;
    retro_ui_down_to(columns->top + columns->pad);
    retro_ui_set_cursor_x(x);
    retro_ui_push_section_text();
    retro_ui_text_fit(title, columns->width[column] - 2.0f * columns->pad);
    retro_ui_pop_section_text();
    if (count == 0)
    {
        retro_ui_down_to(card_y(columns, column, 0));
        retro_ui_set_cursor_x(x);
        retro_ui_dim_text_wrapped_at(empty, column_x(columns, column) + columns->width[column] - columns->pad);
    }
}

// Card `index` of a column: the cursor at its first line, inside its
// padding. Returns its inner width.
static float begin_card(const DeviceColumns* columns, uint32_t column, uint32_t index)
{
    float x = column_x(columns, column) + 2.0f * columns->pad;
    retro_ui_down_to(card_y(columns, column, index) + columns->pad);
    retro_ui_set_cursor_x(x);
    return columns->width[column] - 4.0f * columns->pad;
}

// A card's name line: a light (none: 0), then the name, `width` in all.
static void draw_card_name(uint32_t light, const char* name, float width)
{
    float x = retro_ui_cursor_x();
    if (light != 0)
    {
        draw_light(light, retro_ui_font_size());
        width -= retro_ui_cursor_x() - x;
    }
    retro_ui_text_fit(name[0] != '\0' ? name : "?", width);
    retro_ui_set_cursor_x(x);
}

// A section-colored line (the card's PERMISSIONS headings).
static void draw_card_heading(const char* text, float width)
{
    float x = retro_ui_cursor_x();
    retro_ui_push_section_text();
    retro_ui_text_fit(text, width);
    retro_ui_pop_section_text();
    retro_ui_set_cursor_x(x);
}

// --- Drawing: DEVICES, CONNECTED NOW ----------------------------------------

// "95.0 MBIT/S", or "-" when nothing went through clean.
static void speed_text(bool tested, uint32_t kbps, char* out, size_t size)
{
    if (!tested)
    {
        std::snprintf(out, size, "?");
    }
    else if (kbps == 0)
    {
        std::snprintf(out, size, "-");
    }
    else
    {
        std::snprintf(out, size, "%.1f MBIT/S", static_cast<double>(kbps) / 1000.0);
    }
}

// The tooltip of a connection's detail: where it is, the link and the last
// speed test.
static void connected_help(const NetWindowState* state, const NetWindowPeer* entry, char* out, size_t size)
{
    const Localization* strings = state->strings;
    size_t used = 0;
    out[0] = '\0';
    if (entry->has_address)
    {
        used += static_cast<size_t>(std::snprintf(out + used, size - used, "%s", entry->address));
    }
    if (entry->has_stats && used < size)
    {
        const NetLinkStats* stats = &entry->stats;
        used += static_cast<size_t>(std::snprintf(out + used, size - used, "%s%u MS, %s %u MS, %s %.0f%%",
                                                  used > 0 ? "\n" : "", stats->round_trip_ms,
                                                  piccolo_text(strings, Str::net_jitter), stats->jitter_ms,
                                                  piccolo_text(strings, Str::net_loss),
                                                  static_cast<double>(stats->loss) * 100.0));
    }
    const NetSpeedSummary* speed = entry->speed;
    if (speed != nullptr && (speed->down_tested || speed->up_tested) && used < size)
    {
        char down[32];
        char up[32];
        speed_text(speed->down_tested, speed->down_kbps, down, sizeof(down));
        speed_text(speed->up_tested, speed->up_kbps, up, sizeof(up));
        std::snprintf(out + used, size - used, "%s%s: %s %s, %s %s", used > 0 ? "\n" : "",
                      piccolo_text(strings, Str::net_speed_test), piccolo_text(strings, Str::net_speed_down), down,
                      piccolo_text(strings, Str::net_speed_up), up);
    }
}

// One CONNECTED NOW card: name, what it uses (and the round trip), DISCONNECT.
static bool draw_connection_card(const DeviceColumns* columns, const NetWindowState* state, uint32_t index,
                                 const char* name, NetCaps caps, const NetWindowPeer* entry)
{
    const Localization* strings = state->strings;
    float width = begin_card(columns, 0, index);
    draw_card_name(LIGHT_GOOD, name, width);
    char list[200];
    net_caps_ui_list(strings, caps, list, sizeof(list));
    char detail[256] = {};
    char help[300] = {};
    if (entry != nullptr && entry->has_stats)
    {
        std::snprintf(detail, sizeof(detail), "%s · %u MS", list, entry->stats.round_trip_ms);
    }
    else
    {
        std::snprintf(detail, sizeof(detail), "%s", list);
    }
    if (entry != nullptr)
    {
        connected_help(state, entry, help, sizeof(help));
    }
    float x = retro_ui_cursor_x();
    retro_ui_dim_text(detail, help[0] != '\0' ? help : nullptr);
    retro_ui_set_cursor_x(x);
    RetroUiRowButton disconnect = {};
    disconnect.id = "disconnect";
    disconnect.label = piccolo_text(strings, Str::net_device_disconnect);
    disconnect.help = piccolo_text(strings, Str::net_device_disconnect_help);
    return retro_ui_equal_buttons(&disconnect, 1, width) == 0;
}

// CONNECTED NOW: our own connection (FILE TRANSFER's), then theirs to us.
// DISCONNECT closes it (net_window_apply checks it's still the same device).
static void draw_connected(const DeviceColumns* columns, const NetWindowState* state, uint32_t count,
                           NetWindowAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_push_id("connected");
    draw_column_title(columns, 0, piccolo_text(strings, Str::net_section_connected), count,
                      piccolo_text(strings, Str::net_no_connected));
    uint32_t index = 0;
    if (state->link_connected)
    {
        retro_ui_push_id("link");
        if (draw_connection_card(columns, state, index, state->link_name.c_str(), state->link_caps, nullptr))
        {
            action->disconnect_link = true;
        }
        retro_ui_pop_id();
        index++;
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetWindowPeer* entry = &state->peers[peer];
        if (!entry->connected)
        {
            continue;
        }
        retro_ui_push_index(peer);
        if (draw_connection_card(columns, state, index, entry->name.c_str(), entry->caps, entry))
        {
            action->disconnect = true;
            action->disconnect_peer = peer;
            std::memcpy(action->disconnect_key, entry->key, NET_KEY_SIZE);
        }
        retro_ui_pop_id();
        index++;
    }
    retro_ui_pop_id();
}

// --- Drawing: DEVICES, PAIRED DEVICES ---------------------------------------

// One PAIRED DEVICES card (the pairing v3 page):
//
//   KITCHEN PC  PICCOLO  UNSIGNED BUILD  (a link glyph: its own beacon)
//   PERMISSIONS GRANTED HERE
//   [x] FILE TRANSFER   [x] SETTINGS
//   PERMISSIONS GRANTED ON KITCHEN PC
//   FILE TRANSFER, SETTINGS (LAST KNOWN)
//   [ CONNECT ][ FORGET ]
static void draw_device_card(NetWindow* window, const DeviceColumns* columns, const NetWindowState* state,
                             uint32_t index, NetWindowAction* action)
{
    const Localization* strings = state->strings;
    const NetWindowDevice* device = &state->devices[index];
    const NetTrustedDevice* record = &device->record;
    float width = begin_card(columns, 1, index);
    float x = retro_ui_cursor_x();
    uint32_t light = device->connected ? LIGHT_GOOD : device->online == 1 ? LIGHT_WAIT : 0;
    // The name, then its chips: its kind, UNSIGNED BUILD.
    const char* kind = net_caps_ui_kind(strings, record->kind);
    const char* unsigned_chip = piccolo_text(strings, Str::unsigned_build);
    float chips = retro_ui_text_width(kind) + retro_ui_item_spacing();
    if (!record->signed_build)
    {
        chips += retro_ui_text_width(unsigned_chip) + retro_ui_item_spacing();
    }
    if (!record->beacon.empty())
    {
        chips += retro_ui_text_width(PIXEL_FONT_UTF8_LINK) + retro_ui_item_spacing();
    }
    float name_width = width - chips > width * 0.4f ? width - chips : width * 0.4f;
    draw_card_name(light, record->name.c_str(), name_width);
    char fingerprint[32];
    net_key_fingerprint(record->key, fingerprint, sizeof(fingerprint));
    // The whole name (cut above when long), then its key's fingerprint.
    std::string name_help = record->name + "\n" + fingerprint;
    retro_ui_item_tooltip(name_help.c_str());
    retro_ui_same_line();
    retro_ui_dim_text(kind, nullptr);
    if (!record->signed_build)
    {
        retro_ui_same_line();
        retro_ui_text_colored(0xFFF0A8B4u, unsigned_chip);   // the red chip's text
    }
    if (!record->beacon.empty())
    {
        retro_ui_same_line();
        // It is reached through its own beacon: a link glyph, the URL in its
        // tooltip (Andrés, 2026-12-01: "es un URL, talvez un glyph de link y
        // si se hace hover en el tooltip").
        retro_ui_text(PIXEL_FONT_UTF8_LINK);
        retro_ui_item_tooltip(record->beacon.c_str());
    }
    retro_ui_set_cursor_x(x);
    // GRANTED HERE: what the device uses (its kind tells) and we offer, plus
    // everything it is granted now, so a grant outside its kind's set (a
    // hand-edited file, an older version) can always be seen and unticked.
    draw_card_heading(piccolo_text(strings, Str::pair_granted_here), width);
    retro_ui_item_tooltip(piccolo_text(strings, Str::net_device_grants_help));
    // Every capability is drawn; those this kind of device doesn't use (or
    // this piccolo doesn't offer) greyed, the reason in their tooltip.
    NetCaps choices = (net_app_kind_uses(record->kind) & state->offers) | record->grants;
    char greyed_help[160];
    std::snprintf(greyed_help, sizeof(greyed_help), piccolo_text(strings, Str::net_cap_not_used), kind);
    {
        NetCaps value = record->grants & choices;
        NetCaps asked = 0;
        retro_ui_push_index(index);
        retro_ui_set_cursor_x(x);
        retro_ui_begin_group();   // every row of checkboxes at the card's left, not only the first
        if (net_caps_ui_checkboxes("grants", strings, choices, record->signed_build, &value, &asked, NET_CAPS_ALL,
                                   greyed_help))
        {
            action->set_grants = true;
            action->grants = value;   // every granted bit is among the choices: nothing is hidden
            std::memcpy(action->key, record->key, NET_KEY_SIZE);
        }
        retro_ui_end_group();
        retro_ui_pop_id();
        if (asked != 0)
        {
            window->ask.cap = asked;
            window->ask.name = record->name;
            std::memcpy(window->ask.key, record->key, NET_KEY_SIZE);
        }
    }
    retro_ui_down_to(card_y(columns, 1, index) + columns->pad + 2.0f * retro_ui_text_line_step() +
                     2.0f * retro_ui_line_step());
    retro_ui_set_cursor_x(x);
    // GRANTED ON <NAME>: read only, the other device decides.
    char heading[256];
    std::snprintf(heading, sizeof(heading), "%s %s", piccolo_text(strings, Str::pair_granted_on), record->name.c_str());
    draw_card_heading(heading, width);
    // The heading may be cut: the whole name in its tooltip.
    std::string granted_help = std::string(heading) + "\n" + piccolo_text(strings, Str::net_device_granted_help);
    retro_ui_item_tooltip(granted_help.c_str());
    char list[200];
    net_caps_ui_list(strings, record->granted, list, sizeof(list));
    char granted[256];
    if (record->granted == 0)
    {
        // Nothing, or never told (an older build, never connected since).
        std::snprintf(granted, sizeof(granted), "%s", piccolo_text(strings, Str::net_granted_unknown));
    }
    else if (device->connected)
    {
        std::snprintf(granted, sizeof(granted), "%s", list);
    }
    else
    {
        std::snprintf(granted, sizeof(granted), "%s %s", list, piccolo_text(strings, Str::net_last_known));
    }
    retro_ui_text_fit(granted, width);
    retro_ui_set_cursor_x(x);
    // CONNECT: FILE TRANSFER with it; greyed when we use nothing there.
    bool can_connect = state->link_known && (net_app_kind_offers(record->kind) & state->uses) != 0;
    RetroUiRowButton buttons[2] = {};
    buttons[0].id = "connect";
    buttons[0].label = piccolo_text(strings, Str::net_host_connect);
    buttons[0].help = piccolo_text(strings, Str::net_host_connect_help);
    buttons[0].enabled = can_connect;
    buttons[1].id = "forget";
    buttons[1].label = piccolo_text(strings, Str::net_device_forget);
    buttons[1].help = piccolo_text(strings, Str::net_device_forget_help);
    retro_ui_push_index(index);
    int32_t pressed = retro_ui_equal_buttons(buttons, 2, width);
    retro_ui_pop_id();
    if (pressed == 0)
    {
        action->connect = true;
        std::memcpy(action->key, record->key, NET_KEY_SIZE);
    }
    else if (pressed == 1)
    {
        // Only on YES (draw_paired asks).
        window->forget_asking = true;
        window->forget_name = record->name;
        std::memcpy(window->forget_key, record->key, NET_KEY_SIZE);
    }
}

RetroUiAnswer net_window_forget_question(const Localization* strings, const char* id, const char* device,
                                         bool asking)
{
    char text[1024] = {};
    std::snprintf(text, sizeof(text), "%s\n\n%s", device, piccolo_text(strings, Str::net_forget_text));
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiQuestion question = {};
    question.id = id;
    question.title = piccolo_text(strings, Str::net_forget_title);
    question.text = text;
    question.yes = piccolo_text(strings, Str::net_forget_yes);
    question.no = piccolo_text(strings, Str::net_forget_no);
    question.width = static_cast<float>(static_cast<int>(screen_width * 0.4f));
    question.no_first = true;   // a stray ACCEPT changes nothing
    return retro_ui_question(&question, asking);
}

// PAIRED DEVICES, then the red question a card's checkbox asked, if any:
// the bit is granted on GRANT ANYWAY, to the device asked about.
static void draw_paired(NetWindow* window, const DeviceColumns* columns, const NetWindowState* state,
                        NetWindowAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_push_id("paired");
    draw_column_title(columns, 1, piccolo_text(strings, Str::net_section_devices),
                      static_cast<uint32_t>(state->devices.size()), piccolo_text(strings, Str::net_no_devices));
    for (size_t i = 0; i < state->devices.size(); i++)
    {
        draw_device_card(window, columns, state, static_cast<uint32_t>(i), action);
    }
    retro_ui_pop_id();
    RetroUiAnswer forget = net_window_forget_question(strings, "net_forget", window->forget_name.c_str(),
                                                      window->forget_asking);
    if (forget == RetroUiAnswer::yes)
    {
        action->forget = true;
        std::memcpy(action->key, window->forget_key, NET_KEY_SIZE);
    }
    if (forget != RetroUiAnswer::none)
    {
        window->forget_asking = false;
    }
    NetCaps granted = net_caps_ui_unsigned(&window->ask, strings);
    if (granted == 0)
    {
        return;
    }
    for (size_t i = 0; i < state->devices.size(); i++)
    {
        const NetTrustedDevice* record = &state->devices[i].record;
        if (std::memcmp(record->key, window->ask.key, NET_KEY_SIZE) == 0)
        {
            action->set_grants = true;
            action->grants = record->grants | granted;
            std::memcpy(action->key, record->key, NET_KEY_SIZE);
        }
    }
}

// --- Drawing: the tab -------------------------------------------------------

// DEVICES: two columns (Andrés, 2026-11-25: one record per device):
//
//   CONNECTED NOW        PAIRED DEVICES
//   +---------------+    +--------------------------------+
//   | * KITCHEN PC  |    | KITCHEN PC  PICCOLO            |
//   | FILE TRANSFER |    | PERMISSIONS GRANTED HERE       |
//   | · 12 MS       |    | [x] FILE TRANSFER [x] SETTINGS |
//   | [DISCONNECT ] |    | PERMISSIONS GRANTED ON ...     |
//   +---------------+    | [ CONNECT ][ FORGET ]          |
//                        +--------------------------------+
//
// A device both connected and paired shows in both. TOOLS > DEVICES, a
// window of its own (Andrés, 2026-12-20: not part of NETWORK's settings).
static void draw_devices(NetWindow* window, const NetWindowState* state, NetWindowAction* action)
{
    const Localization* strings = state->strings;
    if (state->identity_unreadable)
    {
        // Why networking is off: without this line it just stays off.
        retro_ui_text_wrapped(piccolo_text(strings, Str::net_identity_unreadable));
    }
    if (!state->devices_known)
    {
        if (!state->identity_unreadable)
        {
            char off[128];
            net_window_off_text(strings, state->listen_failed_port != 0, state->listen_failed_port, off, sizeof(off));
            retro_ui_dim_text(off, nullptr);
        }
        return;
    }
    if (state->discovery_failed_port != 0)
    {
        // The rest works (connections, the beacon, devices that know the
        // address): only asking on this network doesn't find this one.
        char line[160];
        std::snprintf(line, sizeof(line), "%s %u", piccolo_text(strings, Str::net_discovery_failed),
                      static_cast<unsigned>(state->discovery_failed_port));
        retro_ui_text_wrapped(line);
    }
    if (state->devices_unreadable)
    {
        // The library keeps the list it had and never saves over the file:
        // without this line a pairing looks done and is lost on restart.
        retro_ui_text_wrapped(piccolo_text(strings, Str::net_devices_unreadable));
    }
    uint32_t connected = state->link_connected ? 1u : 0u;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        connected += state->peers[peer].connected ? 1u : 0u;
    }
    uint32_t paired = static_cast<uint32_t>(state->devices.size());

    DeviceColumns columns = {};
    columns.top = retro_ui_cursor_y();
    columns.left = retro_ui_cursor_x();
    columns.gap = retro_ui_item_spacing();
    float room = retro_ui_width_left() - columns.gap;
    columns.width[0] = std::floor(room / 3.0f);
    columns.width[1] = room - columns.width[0];
    columns.pad = std::floor(columns.gap * 0.5f) > 1.0f ? std::floor(columns.gap * 0.5f) : 1.0f;
    columns.header = retro_ui_text_line_step();
    float text = retro_ui_text_line_step();
    // A connection: name, detail, the button. A paired device: name,
    // heading, two rows of checkboxes, heading, list, the buttons.
    columns.card[0] = 2.0f * text + retro_ui_line_height() + 2.0f * columns.pad;
    columns.card[1] = 4.0f * text + 2.0f * retro_ui_line_step() + retro_ui_line_height() + 2.0f * columns.pad;
    columns.card_gap = columns.pad;
    float tall[2] = {};
    uint32_t counts[2] = {connected > 0 ? connected : 1u, paired > 0 ? paired : 1u};
    for (uint32_t column = 0; column < 2; column++)
    {
        tall[column] = columns.pad + columns.header +
                       static_cast<float>(counts[column]) * (columns.card[column] + columns.card_gap) + columns.pad;
    }
    columns.height = tall[0] > tall[1] ? tall[0] : tall[1];

    // The backgrounds first, side by side on one line; then each column's
    // contents over its own, back at the line's top.
    draw_column_background(&columns, 0, connected);
    draw_column_background(&columns, 1, paired);
    retro_ui_same_line_at(column_x(&columns, 0));
    retro_ui_begin_group();
    draw_connected(&columns, state, connected, action);
    retro_ui_end_group();
    retro_ui_same_line_at(column_x(&columns, 1));
    retro_ui_begin_group();
    draw_paired(window, &columns, state, action);
    retro_ui_end_group();
    // (No PAIR under them: TOOLS > PAIR, Andrés 2026-12-15.)
    retro_ui_down_to(columns.top + columns.height + columns.gap);
}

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
    settings_ui_row(&rows, PICCOLO_NET_PORT, nullptr);
    draw_internet(window, state, &rows, action);
}

void net_window_draw_devices(NetWindow* window, const NetWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                             NetWindowAction* action)
{
    if (!window->devices_open || state->strings == nullptr)
    {
        return;
    }
    const Localization* strings = state->strings;
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    bool was_pages = settings_ui_begin_pages();
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow frame = {};
    frame.id = "devices";
    frame.title = piccolo_text(strings, Str::devices_title);
    float width = 360.0f * block;   // INPUT's size: two columns of cards
    float height = 240.0f * block;
    frame.width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    frame.height = height < screen_height - 24.0f * block ? height : screen_height - 24.0f * block;
    frame.centered_on_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        draw_devices(window, state, action);
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    settings_ui_end_pages(was_pages);
    if (closed)
    {
        window->devices_open = false;
    }
}

// --- Apply ------------------------------------------------------------------

// The device with `key` in FILE TRANSFER's list, or -1.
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
        int32_t device = access != nullptr ? net_trust_find(&access->trust, action->key) : -1;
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

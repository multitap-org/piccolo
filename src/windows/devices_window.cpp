#include "devices_window.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "bytes_text.h"
#include "net_caps_ui.h"
#include "net_trust.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_LINK
#include "retro_ui.h"
#include "settings_ui.h"
#include "ui_toolkit.h"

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
        net_caps_ui_light(light, retro_ui_font_size());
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
        kbps_text(kbps, out, size);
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
        char ping[32];
        char jitter[32];
        std::snprintf(ping, sizeof(ping), piccolo_text(strings, Str::rooms_ms), stats->round_trip_ms);
        std::snprintf(jitter, sizeof(jitter), piccolo_text(strings, Str::rooms_ms), stats->jitter_ms);
        used += static_cast<size_t>(std::snprintf(out + used, size - used, "%s%s, %s %s, %s %.0f%%",
                                                  used > 0 ? "\n" : "", ping,
                                                  piccolo_text(strings, Str::net_jitter), jitter,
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

// Permissions, one to a line (Andrés, 2026-12-25: in one line they ran over the
// other column).
static uint32_t caps_lines(NetCaps caps)
{
    uint32_t lines = 0;
    for (uint32_t i = 0; i < NET_CAP_COUNT; i++)
    {
        lines += (caps & (1u << i)) != 0 ? 1u : 0u;
    }
    return lines > 0 ? lines : 1u;   // (NONE)
}

static void draw_caps(const Localization* strings, NetCaps caps, float x, const char* help)
{
    if (caps == 0)
    {
        retro_ui_dim_text(net_caps_ui_label(strings, 0), help);
        retro_ui_set_cursor_x(x);
    }
    for (uint32_t i = 0; i < NET_CAP_COUNT; i++)
    {
        if ((caps & (1u << i)) != 0)
        {
            retro_ui_dim_text(net_caps_ui_label(strings, 1u << i), help);
            retro_ui_set_cursor_x(x);
        }
    }
}

// The lines a connection's card has under its name: what it uses, the round trip.
static uint32_t connection_lines(NetCaps caps, const NetWindowPeer* entry)
{
    return caps_lines(caps) + (entry != nullptr && entry->has_stats ? 1u : 0u);
}

// One CONNECTED NOW card: name, what it uses (and the round trip), DISCONNECT.
static bool draw_connection_card(const DeviceColumns* columns, const NetWindowState* state, uint32_t index,
                                 const char* name, NetCaps caps, const NetWindowPeer* entry)
{
    const Localization* strings = state->strings;
    float width = begin_card(columns, 0, index);
    draw_card_name(NET_LIGHT_GOOD, name, width);
    char help[300] = {};
    if (entry != nullptr)
    {
        connected_help(state, entry, help, sizeof(help));
    }
    const char* tooltip = help[0] != '\0' ? help : nullptr;
    float x = retro_ui_cursor_x();
    draw_caps(strings, caps, x, tooltip);
    if (entry != nullptr && entry->has_stats)
    {
        char ping[32];
        std::snprintf(ping, sizeof(ping), piccolo_text(strings, Str::rooms_ms), entry->stats.round_trip_ms);
        retro_ui_dim_text(ping, tooltip);
        retro_ui_set_cursor_x(x);
    }
    // The cards are as tall as the one with the most lines: the button at the bottom of each.
    retro_ui_down_to(card_y(columns, 0, index) + columns->card[0] - columns->pad - retro_ui_line_height());
    retro_ui_set_cursor_x(x);
    RetroUiRowButton disconnect = {};
    disconnect.id = "disconnect";
    disconnect.label = piccolo_text(strings, Str::net_device_disconnect);
    disconnect.help = piccolo_text(strings, Str::net_device_disconnect_help);
    return retro_ui_equal_buttons(&disconnect, 1, width) == 0;
}

// CONNECTED NOW: our own connection (FILE MANAGER's), then theirs to us.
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
//   [x] FILE TRANSFER
//   [x] SETTINGS
//   PERMISSIONS GRANTED ON KITCHEN PC (LAST KNOWN)
//   FILE TRANSFER
//   [ CONNECT ][ FORGET ]
static void draw_device_card(DevicesWindow* window, const DeviceColumns* columns, const NetWindowState* state,
                             uint32_t index, NetWindowAction* action)
{
    const Localization* strings = state->strings;
    const NetWindowDevice* device = &state->devices[index];
    const NetTrustedDevice* record = &device->record;
    float width = begin_card(columns, 1, index);
    float x = retro_ui_cursor_x();
    uint32_t light = device->connected ? NET_LIGHT_GOOD : device->online == 1 ? NET_LIGHT_WAIT : 0;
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
    char name_help[256];
    std::snprintf(name_help, sizeof(name_help), "%s\n%s", record->name.c_str(), fingerprint);
    retro_ui_item_tooltip(name_help);
    retro_ui_same_line();
    net_caps_ui_draw_chips(strings, record->kind, record->signed_build);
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
                                   greyed_help, 1))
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
                     static_cast<float>(NET_CAP_COUNT) * retro_ui_line_step());
    retro_ui_set_cursor_x(x);
    // GRANTED ON <NAME>: read only, the other device decides.
    char heading[256];
    bool last_known = record->granted != 0 && !device->connected;
    std::snprintf(heading, sizeof(heading), "%s %s%s%s", piccolo_text(strings, Str::pair_granted_on), record->name.c_str(),
                  last_known ? " " : "", last_known ? piccolo_text(strings, Str::net_last_known) : "");
    draw_card_heading(heading, width);
    // The heading may be cut: the whole name in its tooltip.
    char granted_help[768];
    std::snprintf(granted_help, sizeof(granted_help), "%s\n%s", heading, piccolo_text(strings, Str::net_device_granted_help));
    retro_ui_item_tooltip(granted_help);
    if (record->granted == 0)
    {
        // Nothing, or never told (an older build, never connected since).
        retro_ui_text_fit(piccolo_text(strings, Str::net_granted_unknown), width);
        retro_ui_set_cursor_x(x);
    }
    else
    {
        draw_caps(strings, record->granted, x, nullptr);
    }
    retro_ui_down_to(card_y(columns, 1, index) + columns->card[1] - columns->pad - retro_ui_line_height());
    retro_ui_set_cursor_x(x);
    // CONNECT: FILE MANAGER with it; greyed when we use nothing there.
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

static RetroUiAnswer forget_question(const Localization* strings, const char* device, bool asking)
{
    char text[1024] = {};
    std::snprintf(text, sizeof(text), "%s\n\n%s", device, piccolo_text(strings, Str::net_forget_text));
    return net_caps_ui_question(strings, "net_forget", piccolo_text(strings, Str::net_forget_title), text, asking);
}

// PAIRED DEVICES, then the red question a card's checkbox asked, if any:
// the bit is granted on GRANT ANYWAY, to the device asked about.
static void draw_paired(DevicesWindow* window, const DeviceColumns* columns, const NetWindowState* state,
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
    RetroUiAnswer forget = forget_question(strings, window->forget_name.c_str(), window->forget_asking);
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

// --- Drawing: the window ----------------------------------------------------

// DEVICES: two columns (Andrés, 2026-11-25: one record per device):
//
//   CONNECTED NOW        PAIRED DEVICES
//   +---------------+    +--------------------------------+
//   | * KITCHEN PC  |    | KITCHEN PC  PICCOLO            |
//   | FILE TRANSFER |    | PERMISSIONS GRANTED HERE       |
//   | 12 MS         |    | [x] FILE TRANSFER              |
//   | [DISCONNECT ] |    | [x] SETTINGS ...               |
//   +---------------+    | PERMISSIONS GRANTED ON ...     |
//                        | FILE TRANSFER                  |
//                        | [ CONNECT ][ FORGET ]          |
//                        +--------------------------------+
//
// A device both connected and paired shows in both. TOOLS > DEVICES, a
// window of its own (Andrés, 2026-12-20: not part of NETWORK's settings).
static void draw_devices(DevicesWindow* window, const NetWindowState* state, NetWindowAction* action)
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
    uint32_t used = state->link_connected ? connection_lines(state->link_caps, nullptr) : 1u;   // the most lines of a card
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetWindowPeer* entry = &state->peers[peer];
        if (entry->connected)
        {
            connected++;
            uint32_t lines = connection_lines(entry->caps, entry);
            used = lines > used ? lines : used;
        }
    }
    uint32_t paired = static_cast<uint32_t>(state->devices.size());
    uint32_t granted = 1;
    for (uint32_t i = 0; i < paired; i++)
    {
        uint32_t lines = caps_lines(state->devices[i].record.granted);
        granted = lines > granted ? lines : granted;
    }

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
    // A connection: name, what it uses, the button. A paired device: name,
    // heading, the checkboxes, heading, what it grants, the buttons.
    columns.card[0] = static_cast<float>(1 + used) * text + retro_ui_line_height() + 2.0f * columns.pad;
    columns.card[1] = static_cast<float>(3 + granted) * text + static_cast<float>(NET_CAP_COUNT) * retro_ui_line_step() +
                      retro_ui_line_height() + 2.0f * columns.pad;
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

void devices_window_draw(DevicesWindow* window, const NetWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                             NetWindowAction* action)
{
    if (!window->open || state->strings == nullptr)
    {
        return;
    }
    const Localization* strings = state->strings;
    float block = static_cast<float>(scale);
    bool was_pages = settings_ui_begin_pages();
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow frame = {};
    frame.id = "devices";
    frame.title = piccolo_text(strings, Str::devices_title);
    settings_ui_window_size(block, SETTINGS_UI_WINDOW_WIDTH, SETTINGS_UI_WINDOW_HEIGHT, &frame.width, &frame.height);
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
        window->open = false;
    }
}

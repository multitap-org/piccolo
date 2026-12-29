#include "guest_window.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "android_activity.h"
#include "port_indicators.h"

#include "clipboard.h"
#include "app_shell.h"
#include "net_window.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"

// ---------------------------------------------------------------------------
// State

void guest_window_state(GuestWindowState* state, const NetAccess* access, const InputNet* input_net,
                        const InputSystem* input, bool game, bool network_enabled, uint16_t port, bool internet,
                        const Localization* strings)
{
    state->strings = strings;
    state->network = access != nullptr;
    state->network_enabled = network_enabled;
    net_window_off_text(strings, true, port, state->listen_failed, sizeof(state->listen_failed));
    state->clipboard = clipboard_available();
    state->game = game;
    state->internet = internet;
    if (access == nullptr)
    {
        return;
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        GuestWindowGuest* row = &state->guests[peer];
        const NetAccessPeer* guest = net_access_guest(access, peer);
        if (guest == nullptr)
        {
            continue;
        }
        row->present = true;
        std::memcpy(row->key, guest->key, sizeof(row->key));
        std::snprintf(row->name, sizeof(row->name), "%s", guest->guest_name);
        row->port = input_net_peer_port(input_net, input, peer);
        NetLinkStats stats;
        row->ping_known = net_access_peer_stats(access, peer, &stats);
        row->round_trip_ms = row->ping_known ? stats.round_trip_ms : 0;
        row->netplay_seat = net_access_guest_netplay_seat(access, peer);
        row->netplay_ready = net_access_guest_netplay_ready(access, peer);
        row->netplay_unverified = guest->netplay_unverified;
    }
    state->failures = access->guest_failures;
}

// ---------------------------------------------------------------------------
// Drawing

// The card's picture in a 16:9 box `width` wide, sharp, centered on black; NO
// SCREENSHOT AVAILABLE when there's none (the card shows white noise then).
static void draw_preview(GuestWindow* window, float width, const Localization* strings)
{
    float box_width = std::floor(width);
    float box_height = std::floor(width * 9.0f / 16.0f);
    retro_ui_canvas(box_width, box_height);
    retro_ui_canvas_rect(0.0f, 0.0f, box_width, box_height, 0xFF000000u);
    if (window->has_preview && window->preview_height > 0)
    {
        float aspect = static_cast<float>(window->preview_width) / static_cast<float>(window->preview_height);
        float shown_width = std::fmin(box_width, std::floor(box_height * aspect));
        float shown_height = std::fmin(box_height, std::floor(box_width / aspect));
        float u = 0.0f;
        float v = 0.0f;
        video_texture_uv_max(&window->preview, &u, &v);
        // retro_ui_window_begin() switched this window to nearest sampling: sharp pixels.
        retro_ui_canvas_image(window->preview.ui_texture, std::floor((box_width - shown_width) * 0.5f),
                              std::floor((box_height - shown_height) * 0.5f), shown_width, shown_height, u, v, 0xFFFFFFFFu);
        return;
    }
    // Two lines, centered: the box is narrow.
    const char* text = piccolo_text(strings, Str::guests_no_screenshot);
    uint32_t dim = retro_ui_palette()->text_disabled;
    float line = retro_ui_font_size();
    float y = (box_height - line * 2.0f) * 0.5f;
    const char* space = std::strchr(text, ' ');
    const char* second = space != nullptr ? std::strchr(space + 1, ' ') : nullptr;   // "NO SCREENSHOT" / "AVAILABLE"
    size_t first_size = second != nullptr ? static_cast<size_t>(second - text) : std::strlen(text);
    char first[128] = {};
    std::snprintf(first, sizeof(first), "%.*s", static_cast<int>(first_size), text);
    retro_ui_canvas_text(std::floor((box_width - retro_ui_text_width(first)) * 0.5f), std::floor(y), first, dim);
    if (second != nullptr)
    {
        retro_ui_canvas_text(std::floor((box_width - retro_ui_text_width(second + 1)) * 0.5f), std::floor(y + line), second + 1,
                             dim);
    }
}

static float wider(float a, float b)
{
    return a > b ? a : b;
}

// The widths come from the font and the labels (the language), never from what
// the window shows now: nothing moves as the link is made or guests come and go.
static float preview_width()
{
    return std::floor(retro_ui_font_size() * 15.0f);
}

// The QR's square: room for a link's code with modules of 3 pixels at the 14 pixel font.
static float qr_side()
{
    return std::floor(retro_ui_font_size() * 10.5f);
}

static float number_width()
{
    return retro_ui_font_size() * 7.0f;
}

static float content_width(const Localization* strings)
{
    float font = retro_ui_font_size();
    float gap = retro_ui_item_spacing();
    float seats = retro_ui_text_width(piccolo_text(strings, Str::guests_players)) +
                  retro_ui_text_width(piccolo_text(strings, Str::guests_spectators)) + 2.0f * (number_width() + gap) + 2.0f * font;
    float invite = qr_side() + gap + wider(retro_ui_button_width(piccolo_text(strings, Str::guests_make)),
                                           retro_ui_button_width(piccolo_text(strings, Str::guests_new)));
    float host_tab = retro_ui_text_width(piccolo_text(strings, Str::guests_tab_host));
    float join_tab = retro_ui_text_width(piccolo_text(strings, Str::guests_tab_join));
    float tabs = (wider(host_tab, join_tab) + font * 2.0f) * 2.0f;
    return wider(wider(wider(seats, invite), tabs), font * 43.0f);
}

const char* guest_window_create_blocked(const GuestSession* session, const GuestWindowState* state)
{
    const Localization* strings = state->strings;
    if (!state->network)
    {
        // On but not running: the port couldn't be opened, which OFF hid.
        return state->network_enabled ? state->listen_failed : piccolo_text(strings, Str::net_off);
    }
    if (!state->game || session->title[0] == '\0')
    {
        return piccolo_text(strings, Str::guests_no_game);
    }
    if (!state->internet)
    {
        return piccolo_text(strings, Str::guests_no_internet);
    }
    return nullptr;
}

// INVITE's square: the link's QR, or why there's none yet. It's there from the start, so nothing moves when the link is made.
static void draw_qr_square(QrView* qr, const GuestSession* session, const Localization* strings)
{
    float side = qr_side();
    if (session->live && !session->preparing && qr_view_set_text(qr, session->link_text))
    {
        qr_view_draw_in(qr, side);
        return;
    }
    const RetroUiPalette* palette = retro_ui_palette();
    retro_ui_canvas(side, side);
    retro_ui_canvas_outline(0.0f, 0.0f, side, side, palette->text_disabled, 1.0f);
    const char* text = piccolo_text(strings, session->preparing ? Str::guests_preparing_short : Str::guests_no_link);
    retro_ui_canvas_text(std::floor((side - retro_ui_text_width(text)) * 0.5f), std::floor((side - retro_ui_font_size()) * 0.5f),
                         text, palette->text_disabled);
}

// INVITE: the QR, and beside it CREATE LINK (then COPY LINK) and REFRESH LINK, what to do in their help. The link's text is
// never shown (Andrés, 2026-12-17: "deberia solo mostrar el QR, el link se copia a nadie le sirve verlo").
static void draw_invite(QrView* qr, const GuestSession* session, const GuestWindowState* state, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_separator_text(piccolo_text(strings, Str::guests_invite));
    draw_qr_square(qr, session, strings);
    retro_ui_same_line();
    retro_ui_begin_group();
    const char* blocked = guest_window_create_blocked(session, state);
    float width = retro_ui_width_left();
    bool shown = session->live && !session->preparing;
    if (shown)
    {
        // A press copies it: the browser allows a copy only right after
        // one, which CREATE LINK's (up to GUEST_PREPARE_MS later) isn't.
        retro_ui_begin_disabled(!state->clipboard);
        if (retro_ui_button_sized(piccolo_text(strings, Str::guests_copy_link), width, 0.0f))
        {
            action->copy_link = true;
        }
        Str tip = session->netplay ? Str::guests_link_tip_netplay : Str::guests_link_tip;
        retro_ui_disabled_item_tooltip(piccolo_text(strings, state->clipboard ? tip : Str::guests_no_clipboard));
        retro_ui_end_disabled();
    }
    else
    {
        retro_ui_begin_disabled(blocked != nullptr || session->preparing);
        if (retro_ui_button_sized(piccolo_text(strings, Str::guests_make), width, 0.0f))
        {
            action->press = GuestWindowPress::make_link;
        }
        retro_ui_disabled_item_tooltip(blocked != nullptr ? blocked : piccolo_text(strings, Str::guests_invite_help));
        retro_ui_end_disabled();
    }
    retro_ui_begin_disabled(!shown || blocked != nullptr);
    if (retro_ui_button_sized(piccolo_text(strings, Str::guests_new), width, 0.0f))
    {
        action->press = GuestWindowPress::new_link;
    }
    retro_ui_disabled_item_tooltip(blocked != nullptr && shown ? blocked : piccolo_text(strings, Str::guests_new_tip));
    retro_ui_end_disabled();
    retro_ui_end_group();
}

// PLAYERS and SPECTATORS (Andrés, 2026-12-18): before the link they're kept
// for CREATE LINK; with it they apply at once (guest_window_apply).
// `players` and `spectators` start as the session's and are the new ones when
// a press changes them (`action`).
static void draw_seats_row(int32_t* players, int32_t* spectators, const Localization* strings, GuestWindowAction* action)
{
    float font = retro_ui_font_size();
    float right = retro_ui_right_edge();
    retro_ui_label(piccolo_text(strings, Str::guests_players));
    retro_ui_same_line();
    retro_ui_next_width(number_width());
    bool changed = retro_ui_number_field_steps("guest_players", players, 1, 1);
    retro_ui_same_line_at(right - number_width() - retro_ui_text_width(piccolo_text(strings, Str::guests_spectators)) - font);
    retro_ui_label(piccolo_text(strings, Str::guests_spectators));
    retro_ui_same_line_at(right - number_width());
    retro_ui_next_width(number_width());
    changed = retro_ui_number_field_steps("guest_spectators", spectators, 1, 1) || changed;
    action->seats_changed = changed;
    action->players = *players;
    action->spectators = *spectators;
}

void guest_window_count(const GuestWindowState* state, int32_t players, int32_t spectators, char* out, size_t out_size)
{
    int32_t playing = 0;
    int32_t watching = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const GuestWindowGuest* guest = &state->guests[peer];
        playing += guest->present && guest->port != INPUT_NO_PORT ? 1 : 0;
        watching += guest->present && guest->port == INPUT_NO_PORT ? 1 : 0;
    }
    const Localization* strings = state->strings;
    const char* of = piccolo_text(strings, Str::guests_of);
    bool full = playing + watching >= players + spectators;
    std::snprintf(out, out_size, "%s %d %s %d   %s %d %s %d%s%s", piccolo_text(strings, Str::guests_players),
                  static_cast<int>(playing), of, static_cast<int>(players), piccolo_text(strings, Str::guests_spectators),
                  static_cast<int>(watching), of, static_cast<int>(spectators), full ? "   " : "",
                  full ? piccolo_text(strings, Str::guests_full) : "");
}

// A guest's ping bars, then KICK and BAN, at the right of its line: the
// same in STREAM's list and in LINK's.
static void draw_ping_kick_ban(const GuestWindowGuest* guest, uint32_t peer, const Localization* strings,
                               GuestWindowAction* action)
{
    float font = retro_ui_font_size();
    float block = std::floor(font / 7.0f);
    block = block < 1.0f ? 1.0f : block;
    float kick_width = retro_ui_button_width(piccolo_text(strings, Str::guests_kick));
    float ban_width = retro_ui_button_width(piccolo_text(strings, Str::guests_ban));
    float buttons = kick_width + retro_ui_item_spacing() + ban_width;
    float right = retro_ui_right_edge();
    retro_ui_same_line_at(right - buttons - port_indicators_ping_width(block) - font);
    retro_ui_ping_bars(guest->ping_known, guest->round_trip_ms, block);
    retro_ui_same_line_at(right - buttons);
    if (retro_ui_button(piccolo_text(strings, Str::guests_kick)))
    {
        action->kick = true;
        action->kick_peer = peer;
        std::memcpy(action->kick_key, guest->key, sizeof(action->kick_key));
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::guests_kick_tip));
    retro_ui_same_line_at(right - ban_width);
    if (retro_ui_button(piccolo_text(strings, Str::guests_ban)))
    {
        action->ban = true;
        action->kick_peer = peer;
        std::memcpy(action->kick_key, guest->key, sizeof(action->kick_key));
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::guests_ban_tip));
}

// COULDN'T CONNECT: n, at the end of either list, when some guest couldn't reach this device.
static void draw_failures(const GuestWindowState* state)
{
    if (state->failures == 0)
    {
        return;
    }
    const Localization* strings = state->strings;
    char line[128];
    std::snprintf(line, sizeof(line), "%s %u", piccolo_text(strings, Str::guests_failures), static_cast<unsigned>(state->failures));
    retro_ui_dim_text(line, piccolo_text(strings, Str::guests_failures_tip));
}

// How many are in, then the guests, a line each: the name, its role, the ping, KICK and BAN.
static void draw_guests(int32_t players, int32_t spectators, const GuestWindowState* state, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    int32_t seats = players + spectators;
    uint32_t rows = 1u + (seats > 3 ? static_cast<uint32_t>(seats) : 3u);
    if (!retro_ui_begin_list("##guests", 0.0f, retro_ui_list_height(rows)))
    {
        retro_ui_end_list();
        return;
    }
    char count[192] = {};
    guest_window_count(state, players, spectators, count, sizeof(count));
    retro_ui_dim_text(piccolo_text(strings, Str::guests_in_now), nullptr);
    retro_ui_same_line_at(retro_ui_right_edge() - retro_ui_text_width(count));
    retro_ui_dim_text(count, nullptr);
    uint32_t shown = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const GuestWindowGuest* guest = &state->guests[peer];
        if (!guest->present)
        {
            continue;
        }
        shown++;
        retro_ui_push_index(peer);
        retro_ui_label(guest->name[0] != '\0' ? guest->name : "?");
        retro_ui_same_line_at(retro_ui_font_size() * 14.0f);
        // PLAYER with its port; SPECTATOR when it watches (its seat, or no
        // free port).
        int32_t port = guest->port;
        if (port != INPUT_NO_PORT)
        {
            retro_ui_text_format("%s %d", piccolo_text(strings, Str::guests_player_port), port + 1);
        }
        else
        {
            retro_ui_dim_text(piccolo_text(strings, Str::guests_watch), nullptr);
        }
        draw_ping_kick_ban(guest, peer, strings, action);
        retro_ui_pop_id();
    }
    if (shown == 0)
    {
        retro_ui_dim_text(piccolo_text(strings, Str::guests_none), nullptr);
    }
    draw_failures(state);
    retro_ui_end_list();
}

// STOP NETPLAY (greyed out with no link; while one is made it stops
// that). With no link and no network (or no beacon) it is ENABLE NETWORK
// (ENABLE INTERNET DISCOVERY): on for this run only, nothing saved. What it does.
static GuestWindowPress stop_button(const GuestSession* session, const GuestWindowState* state, RetroUiRowButton* button)
{
    const Localization* strings = state->strings;
    button->id = "guest_stop";
    button->label = piccolo_text(strings, Str::guests_end);
    button->enabled = session->live;
    if (!session->live && !state->network && !state->network_enabled)
    {
        button->id = "guest_enable_network";
        button->label = piccolo_text(strings, Str::net_enable_network);
        button->enabled = true;
        return GuestWindowPress::enable_network;
    }
    if (!session->live && state->network && !state->internet)
    {
        button->id = "guest_enable_internet";
        button->label = piccolo_text(strings, Str::net_enable_internet);
        button->enabled = true;
        return GuestWindowPress::enable_internet;
    }
    return GuestWindowPress::end;
}

bool guest_window_shows_link(const GuestSession* session, const GuestWindowState* state)
{
    if (session->live)
    {
        return session->netplay;
    }
    return guest_session_mode_now(session, state->link_offered) == GuestSessionMode::link;
}

bool guest_window_shows_mode(const GuestSession* session, const GuestWindowState* state)
{
    return state->link_offered || session->netplay;
}

GuestSessionMode guest_window_mode(const GuestSession* session, const GuestWindowState* state)
{
    if (session->live)
    {
        return session->netplay ? GuestSessionMode::link : GuestSessionMode::stream;
    }
    return guest_session_mode_now(session, state->link_offered);
}

void guest_window_mode_help(const GuestSession* session, const GuestWindowState* state, char* out, size_t out_size)
{
    const Localization* strings = state->strings;
    GuestSessionMode mode = guest_window_mode(session, state);
    std::snprintf(out, out_size, "%s%s%s",
                  piccolo_text(strings, mode == GuestSessionMode::link ? Str::guests_mode_link_help : Str::guests_mode_stream_help),
                  session->live ? " " : "", session->live ? piccolo_text(strings, Str::guests_mode_live_help) : "");
}

// MODE: STREAM or LINK (only offered while NETPLAY is on and the core gave
// netpacket). The help says what each does; with a link live, that changing
// it makes a new one.
static void draw_mode_row(const GuestSession* session, const GuestWindowState* state, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    GuestSessionMode mode = guest_window_mode(session, state);
    const char* names[2] = {piccolo_text(strings, Str::guests_mode_stream), piccolo_text(strings, Str::guests_mode_link)};
    retro_ui_label(piccolo_text(strings, Str::guests_mode));
    retro_ui_same_line_at(retro_ui_font_size() * 8.0f);
    retro_ui_next_width(number_width() * 2.0f);
    uint32_t shown = mode == GuestSessionMode::link ? 1u : 0u;
    if (retro_ui_begin_choice("guest_mode", names[shown]))
    {
        for (uint32_t i = 0; i < 2; i++)
        {
            if (retro_ui_choice_item(i, names[i], i == shown) && i != shown)
            {
                action->mode_changed = true;
                action->mode = i == 1 ? GuestSessionMode::link : GuestSessionMode::stream;
            }
        }
        retro_ui_end_choice();
    }
    char help[384] = {};
    guest_window_mode_help(session, state, help, sizeof(help));
    retro_ui_item_tooltip(help);
}

void guest_window_link_count(const GuestWindowState* state, char* out, size_t out_size)
{
    uint32_t seated = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        seated += state->guests[peer].present && state->guests[peer].netplay_seat != 0 ? 1u : 0u;
    }
    const Localization* strings = state->strings;
    bool full = seated >= NET_GUEST_NETPLAY_SEATS;
    std::snprintf(out, out_size, "%s %u %s %u%s%s", piccolo_text(strings, Str::guests_section), static_cast<unsigned>(seated),
                  piccolo_text(strings, Str::guests_of), static_cast<unsigned>(NET_GUEST_NETPLAY_SEATS), full ? "   " : "",
                  full ? piccolo_text(strings, Str::guests_full) : "");
}

void guest_window_link_role(const GuestWindowState* state, const GuestWindowGuest* guest, char* out, size_t out_size)
{
    const Localization* strings = state->strings;
    Str doing = guest->netplay_ready ? Str::guests_link_playing : Str::guests_link_picking;
    if (guest->netplay_seat == 0)
    {
        std::snprintf(out, out_size, "%s", piccolo_text(strings, doing));
        return;
    }
    std::snprintf(out, out_size, "%s %u · %s", piccolo_text(strings, Str::guests_console),
                  static_cast<unsigned>(guest->netplay_seat + 1u), piccolo_text(strings, doing));
}

// A LINK room's consoles: CONSOLE 1 is this device, then each seat's guest
// (its name, whether it plays yet, the ping, KICK and BAN) or FREE.
static void draw_link_guests(const GuestWindowState* state, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    float font = retro_ui_font_size();
    if (!retro_ui_begin_list("##link_guests", 0.0f, retro_ui_list_height(3u + NET_GUEST_NETPLAY_SEATS)))
    {
        retro_ui_end_list();
        return;
    }
    char count[128] = {};
    guest_window_link_count(state, count, sizeof(count));
    retro_ui_dim_text(piccolo_text(strings, Str::guests_in_now), nullptr);
    retro_ui_same_line_at(retro_ui_right_edge() - retro_ui_text_width(count));
    retro_ui_dim_text(count, nullptr);
    const char* console = piccolo_text(strings, Str::guests_console);
    retro_ui_text_format("%s 1", console);
    retro_ui_same_line_at(font * 9.0f);
    retro_ui_dim_text(piccolo_text(strings, Str::guests_this_device), nullptr);
    for (uint32_t seat = 1; seat <= NET_GUEST_NETPLAY_SEATS; seat++)
    {
        uint32_t found = NET_MAX_PEERS;
        for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
        {
            if (state->guests[peer].present && state->guests[peer].netplay_seat == seat)
            {
                found = peer;
                break;
            }
        }
        retro_ui_text_format("%s %u", console, static_cast<unsigned>(seat + 1));
        retro_ui_same_line_at(font * 9.0f);
        if (found == NET_MAX_PEERS)
        {
            retro_ui_dim_text(piccolo_text(strings, Str::guests_seat_free), nullptr);
            continue;
        }
        const GuestWindowGuest* guest = &state->guests[found];
        retro_ui_push_index(found);
        retro_ui_label(guest->name[0] != '\0' ? guest->name : "?");
        retro_ui_same_line_at(font * 24.0f);
        if (guest->netplay_ready)
        {
            retro_ui_label(piccolo_text(strings, Str::guests_link_playing));
            if (guest->netplay_unverified)
            {
                retro_ui_item_tooltip(piccolo_text(strings, Str::guests_link_unverified_tip));
            }
        }
        else
        {
            retro_ui_dim_text(piccolo_text(strings, Str::guests_link_picking), nullptr);
        }
        draw_ping_kick_ban(guest, found, strings, action);
        retro_ui_pop_id();
    }
    draw_failures(state);
    retro_ui_end_list();
}

static void draw_guest_section(const GuestSession* session, const GuestWindowState* state, GuestWindowAction* action)
{
    retro_ui_separator_text(piccolo_text(state->strings, Str::guests_section));
    if (guest_window_shows_link(session, state))
    {
        draw_link_guests(state, action);
        return;
    }
    int32_t players = session->players;
    int32_t spectators = session->spectators;
    draw_seats_row(&players, &spectators, state->strings, action);
    draw_guests(players, spectators, state, action);
}

// The two tabs, splitting the full width (as PAIR's modes).
static void draw_tabs(GuestWindow* window, const Localization* strings)
{
    if (!retro_ui_begin_tabs("netplay_tabs"))
    {
        return;
    }
    bool select = window->select_tab;
    window->select_tab = false;
    GuestWindowTab shown = window->tab;
    if (retro_ui_begin_tab("host", piccolo_text(strings, Str::guests_tab_host), select && window->tab == GuestWindowTab::host))
    {
        shown = GuestWindowTab::host;
        retro_ui_end_tab();
    }
    if (retro_ui_begin_tab("join", piccolo_text(strings, Str::guests_tab_join), select && window->tab == GuestWindowTab::join))
    {
        shown = GuestWindowTab::join;
        retro_ui_end_tab();
    }
    retro_ui_end_tabs();
    if (select)
    {
        return;   // the bar takes the new tab on the next frame and reports the old one on this one
    }
    window->tab = shown;
}

// HOST THIS GAME: the game, MODE, INVITE, GUESTS, then STOP NETPLAY (or
// ENABLE NETWORK...) and CLOSE, splitting the full width.
static void draw_host(GuestWindow* window, const GuestSession* session, const GuestWindowState* state,
                      GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    draw_preview(window, preview_width(), strings);
    retro_ui_same_line();
    retro_ui_begin_group();
    retro_ui_dim_text(piccolo_text(strings, Str::guests_game), nullptr);
    retro_ui_text_wrapped(session->title);
    retro_ui_end_group();
    if (guest_window_shows_mode(session, state))
    {
        draw_mode_row(session, state, action);
    }
    draw_invite(&window->qr, session, state, action);
    draw_guest_section(session, state, action);
    retro_ui_spacing();
    RetroUiRowButton buttons[2];
    GuestWindowPress first = stop_button(session, state, &buttons[0]);
    buttons[1].id = "guest_close";
    buttons[1].label = piccolo_text(strings, Str::guests_close);
    int32_t pressed = retro_ui_equal_buttons(buttons, 2, 0.0f);
    if (pressed == 0)
    {
        action->press = first;
    }
    else if (pressed == 1)
    {
        window->open = false;   // the link stays
    }
}

// JOIN A ROOM (the mockup's PASTE LINK): LINK's field and PASTE, then JOIN
// and CLOSE. Enter in the field is JOIN too. JOIN is greyed until the text
// looks like an invite link; app_guest.cpp checks the rest.
static void draw_join(GuestWindow* window, const GuestWindowState* state, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    bool looks_like = net_guest_link_looks_like(window->join_link);
    retro_ui_spacing();
    retro_ui_label(piccolo_text(strings, Str::guests_link));
    retro_ui_same_line_at(retro_ui_font_size() * 8.0f);
    const char* paste = piccolo_text(strings, Str::guests_join_paste);
    float paste_width = retro_ui_button_width(paste);
    retro_ui_next_width(retro_ui_width_left() - paste_width - retro_ui_item_spacing());
    RetroUiEditField field;
    field.max_characters = NET_GUEST_MAX_LINK;
    field.hint = piccolo_text(strings, Str::guests_join_hint);
    bool enter = retro_ui_edit_field("join_link", window->join_link, sizeof(window->join_link), &field);
    retro_ui_item_tooltip(piccolo_text(strings, Str::guests_join_link_help));
    retro_ui_same_line();
    retro_ui_begin_disabled(!state->clipboard);
    if (retro_ui_button(paste))
    {
        action->press = GuestWindowPress::paste;
    }
    retro_ui_disabled_item_tooltip(piccolo_text(strings, state->clipboard ? Str::guests_join_paste_help : Str::guests_join_no_clipboard));
    retro_ui_end_disabled();
    retro_ui_spacing();
    RetroUiRowButton buttons[2];
    buttons[0].id = "guest_join";
    buttons[0].label = piccolo_text(strings, Str::join_join);
    buttons[0].enabled = looks_like;
    buttons[0].help = piccolo_text(strings, looks_like ? Str::guests_join_help : Str::guests_join_blocked);
    buttons[1].id = "guest_join_close";
    buttons[1].label = piccolo_text(strings, Str::guests_close);
    int32_t pressed = retro_ui_equal_buttons(buttons, 2, 0.0f);
    if ((pressed == 0 || enter) && looks_like)
    {
        action->press = GuestWindowPress::join;
    }
    else if (pressed == 1)
    {
        window->open = false;
    }
}

void guest_window_draw(GuestWindow* window, const GuestSession* session, const GuestWindowState* state,
                       RetroUiFont* pixel_font, int32_t scale, GuestWindowAction* action)
{
    const Localization* strings = state->strings;
    if (!window->open)
    {
        return;
    }
    // Themed like every other window; the close button is the pixel font's X.
    retro_ui_push_theme(pixel_font, scale);
    float chrome_width = 0.0f;
    float chrome_height = 0.0f;
    retro_ui_window_chrome(&chrome_width, &chrome_height);
    RetroUiWindow frame = {};
    frame.id = "guests";
    frame.title = piccolo_text(strings, Str::guests_title);
    frame.centered_on_open = true;
    frame.width = std::floor(content_width(strings) + chrome_width);
    frame.scrolls = false;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        draw_tabs(window, strings);
        if (window->tab == GuestWindowTab::join)
        {
            draw_join(window, state, action);
        }
        else
        {
            draw_host(window, session, state, action);
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        window->open = false;   // closing keeps a link (STOP NETPLAY ends it)
    }
}

// ---------------------------------------------------------------------------
// Apply

void guest_window_open(GuestWindow* window, bool game)
{
    if (!window->open)
    {
        window->tab = game ? GuestWindowTab::host : GuestWindowTab::join;
        window->select_tab = true;
    }
    window->open = true;
}

void guest_window_set_join_link(GuestWindow* window, const char* text)
{
    const char* start = text;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n')
    {
        start++;
    }
    size_t length = std::strlen(start);
    while (length > 0 && (start[length - 1] == ' ' || start[length - 1] == '\t' || start[length - 1] == '\r' ||
                          start[length - 1] == '\n'))
    {
        length--;
    }
    if (length > NET_GUEST_MAX_LINK)
    {
        length = NET_GUEST_MAX_LINK;
    }
    std::memcpy(window->join_link, start, length);
    window->join_link[length] = '\0';
}

GuestWindowPress guest_window_apply(GuestSession* session, const GuestWindowAction* action, NetAccess* access,
                                    uint64_t now_ms)
{
    if (action->copy_link || (action->share_link && !android_activity_share_text(session->link_text)))
    {
        // (With no clipboard nothing is copied: the QR is right there.)
        guest_session_copy_link(session, now_ms);
    }
    // PLAYERS and SPECTATORS: before the link they're kept for CREATE LINK;
    // with it they apply at once (fewer seats never drop anyone).
    if (action->seats_changed)
    {
        guest_session_set_seats(session, access, action->players, action->spectators);
    }
    // The network lock was let go while drawing: the guest on that peer may
    // have left and another taken its place. Kick only the one that was shown.
    if (action->kick)
    {
        guest_session_kick(access, action->kick_peer, action->kick_key);
    }
    if (action->ban)
    {
        guest_session_ban(access, action->kick_peer, action->kick_key);
    }
    if (action->press == GuestWindowPress::paste || action->press == GuestWindowPress::join)
    {
        return action->press;   // the app's, with or without the network
    }
    if (access == nullptr)
    {
        return GuestWindowPress::none;   // CREATE LINK, REFRESH LINK and STOP need the network
    }
    if (action->press == GuestWindowPress::make_link || action->press == GuestWindowPress::new_link)
    {
        session->copy_when_ready = true;   // the link goes to the clipboard once it shows
    }
    return action->press;
}

void guest_window_add_hud(const GuestSession* session, const Localization* strings, HudStack* stack,
                          uint64_t now_ms)
{
    uint64_t since = session->copied_ms;
    float alpha = 1.0f;
    if (!hud_view_timed_alpha(since, now_ms, &alpha))
    {
        return;
    }
    // [LINK] COPIED / TO THE CLIPBOARD
    HudCard card = {};
    std::snprintf(card.chip, sizeof(card.chip), "%s", piccolo_text(strings, Str::guests_link));
    std::snprintf(card.title, sizeof(card.title), "%s", piccolo_text(strings, Str::guests_copied));
    std::snprintf(card.before, sizeof(card.before), "%s", piccolo_text(strings, Str::guests_copied_where));
    card.since_ms = since;
    card.alpha = alpha;
    hud_view_add_card(stack, &card);
}

// The preview's texture (the renderer's, outside the toolkit).
void guest_window_upload(GuestWindow* window, AppShell* shell)
{
    if (!window->preview_pending)
    {
        return;
    }
    if (!video_texture_created(&window->preview) &&
        !video_texture_create(&window->preview, shell, NET_GUEST_CARD_MAX_WIDTH, NET_GUEST_CARD_MAX_HEIGHT,
                              FramePixelFormat::xrgb8888, true))
    {
        window->preview_pending = false;
        return;
    }
    if (!app_shell_acquire(shell))
    {
        return;   // the next frame
    }
    window->has_preview = video_texture_upload(&window->preview, shell, window->preview_pixels.data(),
                                               window->preview_width, window->preview_height);
    window->preview_pending = false;
}

void guest_window_destroy(GuestWindow* window, AppShell* shell)
{
    video_texture_destroy(&window->preview, shell);   // waits for the GPU
}

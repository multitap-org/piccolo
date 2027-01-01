// The hosted netplay room's texts and rules (netplay_room.h), with no GUI:
// NETPLAY's window and the browser's page say the same.

#include "netplay_room.h"

#include <cstdio>
#include <cstring>

const GuestSessionMode NETPLAY_ROOM_MODE_ORDER[NETPLAY_ROOM_MODES] = {
    GuestSessionMode::stream,
    GuestSessionMode::rollback,
    GuestSessionMode::link_cable,
    GuestSessionMode::link,
};

// A PUBLIC room is on the beacon's list, and a STREAM one is found only by its link.
static bool needs_internet(const GuestSession* session, const NetplayRoomState* state)
{
    return session->want_public || !netplay_room_has_seats(session, state);
}

const char* netplay_room_create_blocked(const GuestSession* session, const NetplayRoomState* state)
{
    const Localization* strings = state->strings;
    if (!state->network)
    {
        // On but not running: the port couldn't be opened.
        return state->network_enabled ? state->listen_failed : piccolo_text(strings, Str::net_off);
    }
    if (!state->game || session->title[0] == '\0')
    {
        return piccolo_text(strings, Str::guests_no_game);
    }
    if (!state->internet && needs_internet(session, state))
    {
        return piccolo_text(strings, Str::guests_no_internet);
    }
    return nullptr;
}

NetplayRoomPress netplay_room_enable(const GuestSession* session, const NetplayRoomState* state)
{
    if (session->live)
    {
        return NetplayRoomPress::none;
    }
    if (!state->network)
    {
        return state->network_enabled ? NetplayRoomPress::none : NetplayRoomPress::enable_network;
    }
    return !state->internet && needs_internet(session, state) ? NetplayRoomPress::enable_internet : NetplayRoomPress::none;
}

const char* netplay_room_enable_help(const GuestSession* session, const NetplayRoomState* state)
{
    NetplayRoomPress press = netplay_room_enable(session, state);
    if (press == NetplayRoomPress::none)
    {
        return nullptr;
    }
    return piccolo_text(state->strings, press == NetplayRoomPress::enable_network ? Str::net_enable_network_help
                                                                                  : Str::net_enable_internet_help);
}

bool netplay_room_has_link(const GuestSession* session)
{
    return session->live && !session->preparing && !session->local_only;
}

const char* netplay_room_link_help(const GuestSession* session, const NetplayRoomState* state)
{
    const Localization* strings = state->strings;
    if (session->local_only)
    {
        return piccolo_text(strings, Str::guests_link_local_only);
    }
    if (session->preparing)
    {
        return piccolo_text(strings, Str::guests_preparing);
    }
    if (state->can_share)
    {
        return piccolo_text(strings, Str::guests_share_tip);
    }
    return piccolo_text(strings, state->clipboard ? Str::guests_link_tip : Str::guests_no_clipboard);
}

void netplay_room_count(const NetplayRoomState* state, int32_t players, int32_t spectators, char* out, size_t out_size)
{
    int32_t playing = 0;
    int32_t watching = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetplayRoomGuest* guest = &state->guests[peer];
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

void netplay_room_seat_count(const NetplayRoomState* state, char* out, size_t out_size)
{
    uint32_t seated = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        seated += state->guests[peer].present && state->guests[peer].netplay_seat != 0 ? 1u : 0u;
    }
    const Localization* strings = state->strings;
    bool full = seated >= state->room_seats;
    std::snprintf(out, out_size, "%s %u %s %u%s%s", piccolo_text(strings, Str::guests_section), static_cast<unsigned>(seated),
                  piccolo_text(strings, Str::guests_of), static_cast<unsigned>(state->room_seats), full ? "   " : "",
                  full ? piccolo_text(strings, Str::guests_full) : "");
}

void netplay_room_seat_name(const NetplayRoomState* state, uint32_t seat, char* out, size_t out_size)
{
    if (!state->players && seat < NETPLAY_ROOM_SEAT_NAMES && state->seat_names[seat][0] != '\0')
    {
        std::snprintf(out, out_size, "%s", state->seat_names[seat]);
        return;
    }
    std::snprintf(out, out_size, "%s %u", piccolo_text(state->strings, state->players ? Str::guests_player : Str::guests_console),
                  static_cast<unsigned>(seat + 1u));
}

void netplay_room_role(const NetplayRoomState* state, const NetplayRoomGuest* guest, char* out, size_t out_size)
{
    const char* doing = piccolo_text(state->strings, guest->netplay_ready ? Str::guests_link_playing : Str::guests_link_picking);
    if (guest->netplay_seat == 0)
    {
        std::snprintf(out, out_size, "%s", doing);
        return;
    }
    char name[64] = {};
    netplay_room_seat_name(state, guest->netplay_seat, name, sizeof(name));
    std::snprintf(out, out_size, "%s · %s", name, doing);
}

bool netplay_room_has_seats(const GuestSession* session, const NetplayRoomState* state)
{
    return netplay_room_mode(session, state) != GuestSessionMode::stream;
}

GuestSessionMode netplay_room_mode(const GuestSession* session, const NetplayRoomState* state)
{
    return session->live ? session->live_mode : guest_session_mode_now(session, &state->offered);
}

Str netplay_room_mode_name(GuestSessionMode mode)
{
    switch (mode)
    {
    case GuestSessionMode::link:
        return Str::guests_mode_passthrough;
    case GuestSessionMode::rollback:
        return Str::guests_mode_rollback;
    case GuestSessionMode::link_cable:
        return Str::guests_mode_link_cable;
    case GuestSessionMode::stream:
        break;
    }
    return Str::guests_mode_stream;
}

Str netplay_room_mode_text(GuestSessionMode mode)
{
    switch (mode)
    {
    case GuestSessionMode::link:
        return Str::guests_mode_passthrough_help;
    case GuestSessionMode::rollback:
        return Str::guests_mode_rollback_help;
    case GuestSessionMode::link_cable:
        return Str::guests_mode_link_cable_help;
    case GuestSessionMode::stream:
        break;
    }
    return Str::guests_mode_stream_help;
}

Str netplay_room_place_name(bool is_public)
{
    return is_public ? Str::guests_public : Str::guests_private;
}

Str netplay_room_place_help(const GuestSession* session, const NetplayRoomState* state, bool is_public)
{
    if (is_public)
    {
        return Str::guests_public_help;
    }
    // The local network's list has the netplay rooms only.
    return netplay_room_has_seats(session, state) ? Str::guests_private_help : Str::guests_private_stream_help;
}

bool netplay_room_mode_offered(const GuestSession* session, const NetplayRoomState* state, GuestSessionMode mode)
{
    return guest_session_mode_offered(&state->offered, mode) || (session->live && session->live_mode == mode);
}

void netplay_room_mode_help(const GuestSession* session, const NetplayRoomState* state, GuestSessionMode mode, char* out,
                            size_t out_size)
{
    const Localization* strings = state->strings;
    const char* more = "";
    if (!netplay_room_mode_offered(session, state, mode))
    {
        more = piccolo_text(strings, state->netplay ? Str::guests_mode_not_core : Str::guests_mode_needs_setting);
    }
    else if (session->live)
    {
        more = piccolo_text(strings, Str::guests_mode_live_help);
    }
    std::snprintf(out, out_size, "%s%s%s", piccolo_text(strings, netplay_room_mode_text(mode)), more[0] != '\0' ? " " : "", more);
}

const char* netplay_room_other_modes(const GuestSession* session, const NetplayRoomState* state)
{
    if (netplay_room_mode_offered(session, state, GuestSessionMode::rollback) ||
        netplay_room_mode_offered(session, state, GuestSessionMode::link_cable) ||
        netplay_room_mode_offered(session, state, GuestSessionMode::link))
    {
        return "";
    }
    return piccolo_text(state->strings, state->netplay ? Str::guests_modes_not_core : Str::guests_modes_need_setting);
}

void netplay_room_listed(const GuestSession* session, const NetplayRoomState* state, char* out, size_t out_size)
{
    bool listed = session->is_public && !session->public_told;
    const char* name = listed ? state->public_name : "";
    std::snprintf(out, out_size, "%s%s%s", piccolo_text(state->strings, netplay_room_place_name(listed)),
                  name[0] != '\0' ? " · " : "", name);
}

const char* netplay_room_create_help(const GuestSession* session, const NetplayRoomState* state)
{
    const char* blocked = netplay_room_create_blocked(session, state);
    if (blocked != nullptr)
    {
        return blocked;
    }
    if (session->want_public)
    {
        return piccolo_text(state->strings, Str::guests_make_public_help);
    }
    bool seats = netplay_room_has_seats(session, state);
    return piccolo_text(state->strings, seats ? Str::guests_make_help : Str::guests_make_stream_help);
}

Str netplay_room_wire_mode_name(NetGuestNetplayMode mode)
{
    return netplay_room_mode_name(guest_session_mode_of(mode));
}

Str netplay_room_wire_mode_text(NetGuestNetplayMode mode)
{
    return netplay_room_mode_text(guest_session_mode_of(mode));
}

void netplay_room_set_seats(const GuestSession* session, NetplayRoomState* state)
{
    GuestSessionMode mode = netplay_room_mode(session, state);
    state->players = mode == GuestSessionMode::rollback;
    bool two = state->players || mode == GuestSessionMode::link_cable;
    state->room_seats = two ? GUEST_SESSION_ROLLBACK_SEATS : NET_GUEST_NETPLAY_SEATS;
}

void netplay_room_action_guest(NetplayRoomAction* action, bool ban, uint32_t peer, const uint8_t* key)
{
    action->kick = !ban;
    action->ban = ban;
    action->kick_peer = peer;
    std::memcpy(action->kick_key, key, sizeof(action->kick_key));
}

void netplay_room_action_answer(NetplayRoomAction* action, bool accept, uint32_t peer, const uint8_t* key)
{
    action->answer = true;
    action->answer_accept = accept;
    action->answer_peer = peer;
    std::memcpy(action->answer_key, key, sizeof(action->answer_key));
}

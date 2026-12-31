// The hosted netplay room: what it shows, what was pressed, its cards
// (netplay_room.h).

#include "netplay_room.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "android_activity.h"
#include "clipboard.h"
#include "game_rooms.h"
#include "hud_action.h"
#include "net_window.h"

void netplay_room_state(NetplayRoomState* state, const NetAccess* access, const JoinAsks* asks, const InputNet* input_net,
                        const InputSystem* input, bool game, bool network_enabled, uint16_t port, bool internet,
                        const Localization* strings)
{
    state->strings = strings;
    state->network = access != nullptr;
    state->network_enabled = network_enabled;
    net_window_off_text(strings, true, port, state->listen_failed, sizeof(state->listen_failed));
    state->clipboard = clipboard_available();
    state->can_share = android_activity_can_share();
    state->game = game;
    state->internet = internet;
    if (access == nullptr)
    {
        return;
    }
    state->failures = access->guest_failures;
    NetAccessPublicState listed;
    net_access_public_state(access, &listed);
    std::snprintf(state->public_name, sizeof(state->public_name), "%.*s", static_cast<int>(sizeof(state->public_name) - 1),
                  listed.name);
    // The asks as the card over the game has them, the oldest first, with their ping.
    state->ask_count = 0;
    for (size_t i = 0; i < asks->asks.size() && state->ask_count < NET_ACCESS_MAX_ASKING_TOTAL; i++)
    {
        const JoinAsk* asking = &asks->asks[i];
        NetplayRoomAsk* ask = &state->asks[state->ask_count++];
        ask->peer = asking->peer;
        std::memcpy(ask->key, asking->key, sizeof(ask->key));
        std::snprintf(ask->name, sizeof(ask->name), "%s", asking->name);
        std::snprintf(ask->game, sizeof(ask->game), "%s", asking->game);
        NetLinkStats asking_stats;
        ask->ping_known = net_access_peer_stats(access, asking->peer, &asking_stats);
        ask->round_trip_ms = ask->ping_known ? asking_stats.round_trip_ms : 0;
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetAccessPeer* guest = net_access_guest(access, peer);
        if (guest == nullptr)
        {
            continue;
        }
        NetplayRoomGuest* row = &state->guests[peer];
        row->present = true;
        std::memcpy(row->key, guest->key, sizeof(row->key));
        std::snprintf(row->name, sizeof(row->name), "%s", guest->guest_name[0] != '\0' ? guest->guest_name : "?");
        row->port = input_net_peer_port(input_net, input, peer);
        NetLinkStats stats;
        row->ping_known = net_access_peer_stats(access, peer, &stats);
        row->round_trip_ms = row->ping_known ? stats.round_trip_ms : 0;
        row->netplay_seat = net_access_guest_netplay_seat(access, peer);
        row->netplay_ready = net_access_guest_netplay_ready(access, peer);
        row->netplay_unverified = guest->netplay_unverified;
    }
}

NetplayRoomPress netplay_room_apply(GuestSession* session, const NetplayRoomAction* action, NetAccess* access,
                                    uint64_t now_ms)
{
    if (netplay_room_has_link(session) &&
        (action->copy_link || (action->share_link && !android_activity_share_text(session->link_text))))
    {
        guest_session_copy_link(session, now_ms);   // (with no clipboard nothing is copied: there is the QR)
    }
    if (action->public_changed)
    {
        session->want_public = action->is_public;
    }
    if (action->seats_changed)
    {
        guest_session_set_seats(session, access, action->players, action->spectators);
    }
    // The network lock was let go while drawing: the guest on that peer may
    // have left and another taken its place. Only the one that was shown.
    if (action->kick)
    {
        guest_session_kick(access, action->kick_peer, action->kick_key);
    }
    if (action->ban)
    {
        guest_session_ban(access, action->kick_peer, action->kick_key);
    }
    if (action->answer && access != nullptr)
    {
        net_access_guest_answer(access, action->answer_peer, action->answer_key, action->answer_accept);
    }
    if (access == nullptr)
    {
        return NetplayRoomPress::none;   // a room needs the network
    }
    if (action->press == NetplayRoomPress::new_link)
    {
        session->copy_when_ready = true;   // the link goes to the clipboard once it shows
    }
    return action->press;
}

void netplay_room_add_copied_hud(const GuestSession* session, const Localization* strings, HudStack* stack,
                                 uint64_t now_ms)
{
    uint64_t since = session->copied_ms;
    float alpha = 1.0f;
    if (!hud_view_timed_alpha(since, now_ms, &alpha))
    {
        return;
    }
    HudCard card = {};
    std::snprintf(card.chip, sizeof(card.chip), "%s", piccolo_text(strings, Str::guests_link));
    std::snprintf(card.title, sizeof(card.title), "%s", piccolo_text(strings, Str::guests_copied));
    std::snprintf(card.before, sizeof(card.before), "%s", piccolo_text(strings, Str::guests_copied_where));
    card.since_ms = since;
    card.alpha = alpha;
    hud_view_add_card(stack, &card);
}

void netplay_room_add_ask_hud(const JoinAsks* asks, const Localization* strings, bool in_game, bool touch,
                              double net_now, HudStack* stack, uint64_t now_ms)
{
    const JoinAsk* ask = join_asks_card(asks);
    if (ask == nullptr || !in_game)
    {
        return;
    }
    HudCard card = {};
    std::snprintf(card.chip, sizeof(card.chip), "%s", piccolo_text(strings, Str::guests_title));
    // (A long name is cut: the card clips its title at its edge anyway.)
    Str wants = ask->game[0] != '\0' ? Str::guests_ask_wants_other : Str::guests_ask_wants;
    int written = std::snprintf(card.title, sizeof(card.title), "%s %s", ask->name, piccolo_text(strings, wants));
    if (written < 0)
    {
        card.title[0] = '\0';
    }
    std::snprintf(card.line, sizeof(card.line), "%s", ask->game);
    hud_action_line(&card, strings, HudAction::accept, piccolo_text(strings, Str::input_action_pad_start), touch,
                    join_asks_hold_fill(asks, now_ms), HUD_PRESS_JOIN);
    card.bar = join_asks_bar(ask, net_now);
    uint64_t since_ms = static_cast<uint64_t>(std::llround(ask->since * 1000.0));   // (the library's clock is seconds)
    card.since_ms = since_ms != 0 ? since_ms : now_ms;
    hud_view_add_card(stack, &card);
}

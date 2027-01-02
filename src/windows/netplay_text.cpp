// What NETPLAY says and offers, whoever draws it (netplay_text.h).

#include "netplay_text.h"

#include <cstdio>
#include <cstring>

#include "pairing.h"   // pairing_refusal_text

static const char* tr(const NetplayWindowState* state, Str id)
{
    return piccolo_text(state->strings, id);
}

void netplay_join_texts(const char* text, char* out, size_t out_size)
{
    size_t used = std::strlen(out);
    if (text[0] != '\0' && used + 1 < out_size)
    {
        std::snprintf(out + used, out_size - used, "%s%s", used > 0 ? " · " : "", text);
    }
}

// --- GAME ROOMS -------------------------------------------------------------

const NetGuestNetplayMode NETPLAY_FILTER_MODE_ORDER[NETPLAY_FILTER_MODES] = {
    NetGuestNetplayMode::rollback,
    NetGuestNetplayMode::link_cable,
    NetGuestNetplayMode::link,
};

void netplay_filter_text(const GameRoomFilter* filter, const NetplayWindowState* state, char* out, size_t out_size)
{
    out[0] = '\0';
    netplay_join_texts(filter->game.c_str(), out, out_size);
    netplay_join_texts(filter->core.c_str(), out, out_size);
    if (filter->by_mode)
    {
        netplay_join_texts(tr(state, netplay_room_wire_mode_name(filter->mode)), out, out_size);
    }
    if (filter->ping_ms != 0)
    {
        char ping[32];
        std::snprintf(ping, sizeof(ping), tr(state, Str::rooms_ping_under), static_cast<unsigned>(filter->ping_ms));
        netplay_join_texts(ping, out, out_size);
    }
    if (out[0] == '\0')
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::rooms_all_games));
    }
}

void netplay_filter_names(NetplayWindow* window, const NetplayWindowState* state)
{
    const GameRoomFilter* filter = &window->filter;
    game_rooms_titles(state->rooms, filter->game.empty() ? state->running_game : filter->game.c_str(), &window->titles);
    game_rooms_cores(state->rooms, filter->core.c_str(), &window->cores);
}

void netplay_filter_follow_game(GameRoomFilter* filter, const NetplayWindowState* state)
{
    bool on_ours = !filter->game.empty() && game_rooms_same_title(filter->game.c_str(), state->running_game);
    filter->links_core = on_ours ? state->running_core : "";
}

void netplay_filter_ping_text(const NetplayWindowState* state, uint32_t index, char* out, size_t out_size)
{
    if (GAME_ROOM_PING_MS[index] == 0)
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::rooms_any_ping));
        return;
    }
    std::snprintf(out, out_size, tr(state, Str::rooms_ping_under), static_cast<unsigned>(GAME_ROOM_PING_MS[index]));
}

Str netplay_rooms_group_name(GameRoomPlace place)
{
    return place == GameRoomPlace::beacon ? Str::rooms_public : Str::rooms_local;
}

Str netplay_rooms_group_empty(const NetplayWindowState* state, GameRoomPlace place)
{
    if (place != GameRoomPlace::beacon)
    {
        return Str::rooms_local_none;
    }
    if (!state->internet)
    {
        return Str::rooms_public_off;
    }
    if (state->public_failed)
    {
        return Str::rooms_public_failed;
    }
    return state->public_loaded ? Str::rooms_public_none : Str::rooms_public_looking;
}

Str netplay_rooms_not_offered(const NetplayWindowState* state)
{
    return state->browser ? Str::rooms_browser : Str::rooms_off;
}

Str netplay_rooms_status_name(GameRoomStatus status)
{
    switch (status)
    {
    case GameRoomStatus::core_missing:
        return Str::rooms_core_missing;
    case GameRoomStatus::core_differs:
        return Str::rooms_core_differs;
    case GameRoomStatus::ready:
        break;
    }
    return Str::rooms_ready;
}

void netplay_rooms_help(const GameRoom* room, const NetplayWindowState* state, char* out, size_t out_size)
{
    std::snprintf(out, out_size, tr(state, Str::rooms_help), tr(state, netplay_room_wire_mode_name(room->mode)),
                  room->core.library_name, tr(state, netplay_room_wire_mode_text(room->mode)));
}

// --- HOST THIS GAME and ROOM ------------------------------------------------

void netplay_create_button(const NetplayWindowState* state, NetplayCreateButton* button)
{
    const GuestSession* session = state->session;
    NetplayRoomPress enable = netplay_room_enable(session, &state->room);
    const char* enable_help = netplay_room_enable_help(session, &state->room);
    button->press = enable != NetplayRoomPress::none ? enable : NetplayRoomPress::create;
    button->enabled = enable != NetplayRoomPress::none || netplay_room_create_blocked(session, &state->room) == nullptr;
    button->help = enable_help != nullptr ? enable_help : netplay_room_create_help(session, &state->room);
    button->label = tr(state, Str::guests_make);
    if (enable == NetplayRoomPress::enable_network)
    {
        button->label = tr(state, Str::net_enable_network);
    }
    else if (enable == NetplayRoomPress::enable_internet)
    {
        button->label = tr(state, Str::net_enable_internet);
    }
}

void netplay_link_button(const NetplayWindowState* state, NetplayLinkButton* button)
{
    const NetplayRoomState* room = &state->room;
    button->label = tr(state, room->can_share ? Str::guests_share_link : Str::guests_copy_link);
    button->enabled = netplay_room_has_link(state->session) && (room->can_share || room->clipboard);
    button->help = netplay_room_link_help(state->session, room);
}

void netplay_link_pressed(const NetplayWindowState* state, NetplayRoomAction* action)
{
    action->share_link = state->room.can_share;
    action->copy_link = !state->room.can_share;
}

void netplay_ask_text(const NetplayWindowState* state, const NetplayRoomAsk* ask, char* out, size_t out_size)
{
    if (ask->game[0] != '\0')
    {
        std::snprintf(out, out_size, tr(state, Str::guests_ask_joins_with), ask->game);
        return;
    }
    std::snprintf(out, out_size, "%s", tr(state, Str::guests_ask_wants));
}

void netplay_guest_text(const NetplayWindowState* state, const NetplayRoomGuest* guest, char* out, size_t out_size)
{
    if (netplay_room_has_seats(state->session, &state->room))
    {
        std::snprintf(out, out_size, "%s", tr(state, guest->netplay_ready ? Str::guests_link_playing : Str::guests_link_picking));
    }
    else if (guest->port != INPUT_NO_PORT)
    {
        std::snprintf(out, out_size, "%s %d", tr(state, Str::guests_player_port), static_cast<int>(guest->port + 1));
    }
    else
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::guests_watch));
    }
}

uint32_t netplay_guest_in_seat(const NetplayRoomState* room, uint32_t seat)
{
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (room->guests[peer].present && room->guests[peer].netplay_seat == seat)
        {
            return peer;
        }
    }
    return NET_MAX_PEERS;
}

static const NetGuestPlayer* player_in_seat(const NetGuestPlayers* players, uint32_t seat)
{
    for (uint32_t i = 0; i < players->count; i++)
    {
        if (players->players[i].seat == seat)
        {
            return &players->players[i];
        }
    }
    return nullptr;
}

void netplay_their_seat(const NetplayWindowState* state, uint32_t seat, NetplayTheirSeat* out)
{
    const NetplayGuestState* guest = &state->guest;
    const NetGuestPlayer* player = player_in_seat(&guest->players, seat);
    *out = NetplayTheirSeat{};
    if (seat == 0)
    {
        out->name = guest->host;
        out->doing = tr(state, Str::guests_host);
        out->lit = true;
        out->has_ping = true;
    }
    else if (seat == guest->seat)
    {
        // Ours, as the host's own row; lit once the host let our core in and the game plays.
        out->name = player != nullptr && player->name[0] != '\0' ? player->name : state->room.our_name;
        out->doing = tr(state, Str::guests_this_device);
        out->lit = player != nullptr && player->ready;
    }
    else if (player != nullptr)
    {
        out->name = player->name;
        out->doing = tr(state, player->ready ? Str::guests_link_playing : Str::guests_link_picking);
        out->lit = player->ready;
    }
}

// --- JOINING ----------------------------------------------------------------

void netplay_host_title(const NetplayWindowState* state, Str format, Str unknown, const char* host, char* out, size_t out_size)
{
    if (host[0] == '\0')
    {
        std::snprintf(out, out_size, "%s", tr(state, unknown));
        return;
    }
    std::snprintf(out, out_size, tr(state, format), host);
}

void netplay_joining_room(const NetplayWindowState* state, char* out, size_t out_size)
{
    const NetplayJoinState* join = &state->join;
    out[0] = '\0';
    if (join->room_known)
    {
        netplay_join_texts(join->room.game.name, out, out_size);
        netplay_join_texts(tr(state, netplay_room_wire_mode_name(join->room.mode)), out, out_size);
    }
    if (join->seats_free > 0)
    {
        char seats[64] = {};
        std::snprintf(seats, sizeof(seats), tr(state, Str::join_seats_free), static_cast<unsigned>(join->seats_free));
        netplay_join_texts(join->seats_free == 1 ? tr(state, Str::join_seat_free) : seats, out, out_size);
    }
}

static bool core_has_button(NetplayCoreStep step)
{
    return step == NetplayCoreStep::missing || step == NetplayCoreStep::outdated || step == NetplayCoreStep::failed;
}

NetplayJoinFocus netplay_join_focus(const NetplayJoinState* join)
{
    if (join->may_join)
    {
        return NetplayJoinFocus::join;
    }
    // A core of another version can join: its UPDATE is offered, but doesn't hold the join back.
    if (join->room_known && !join->core_here && core_has_button(join->core))
    {
        return NetplayJoinFocus::core;
    }
    bool picks = join->room_known && !join->asking && join->may_pick;
    if (picks && join->game[0] == '\0')
    {
        return NetplayJoinFocus::game;
    }
    return picks && join->host_game == NetplayHostGame::missing ? NetplayJoinFocus::host_game : NetplayJoinFocus::none;
}

static Str core_step_text(NetplayCoreStep step)
{
    switch (step)
    {
    case NetplayCoreStep::checking:
        return Str::join_core_checking;
    case NetplayCoreStep::ready:
        return Str::join_core_ready;
    case NetplayCoreStep::unverified:
        return Str::join_core_unverified;
    case NetplayCoreStep::missing:
        return Str::join_core_missing;
    case NetplayCoreStep::different:
        return Str::join_core_different;
    case NetplayCoreStep::outdated:
        return Str::join_core_outdated;
    case NetplayCoreStep::host_outdated:
        return Str::join_core_host_outdated;
    case NetplayCoreStep::not_offered:
        return Str::join_core_not_offered;
    case NetplayCoreStep::running:
        return Str::join_core_running;
    case NetplayCoreStep::downloading:   // (its own words, with how much)
    case NetplayCoreStep::failed:
        break;
    }
    return Str::join_core_failed;
}

static void core_step(const NetplayWindowState* state, NetplayJoinStep* step)
{
    const NetplayJoinState* join = &state->join;
    const char* name = join->room.core.library_name;
    bool downloads = join->core == NetplayCoreStep::downloading;
    bool differs = join->core_here && !downloads;
    step->number = 1;
    step->title = tr(state, Str::join_core);
    step->done = join->core == NetplayCoreStep::ready || join->core == NetplayCoreStep::unverified || differs;
    step->button_help = tr(state, Str::join_core_help);
    step->press = NetplayWindowPress::get_core;
    step->focus = NetplayJoinFocus::core;
    // The browser's page has its own core and no other.
    bool other_page = state->browser && join->core == NetplayCoreStep::not_offered;
    std::snprintf(step->text, sizeof(step->text), tr(state, other_page ? Str::join_core_other_page : core_step_text(join->core)), name);
    if (downloads)
    {
        std::snprintf(step->text, sizeof(step->text), tr(state, join->core_here ? Str::join_core_updating : Str::join_core_installing),
                      name, static_cast<int>(join->progress * 100.0f));
        step->progress = join->progress;
    }
    if (core_has_button(join->core))
    {
        step->button = tr(state, join->core_here ? Str::cores_update : Str::cores_install);
    }
    if (join->core == NetplayCoreStep::unverified)
    {
        step->note = tr(state, Str::join_core_unverified_help);
    }
    else if (differs)
    {
        step->note = tr(state, Str::join_core_different_help);
    }
}

static void game_step(const NetplayWindowState* state, NetplayJoinStep* step)
{
    const NetplayJoinState* join = &state->join;
    bool rollback = join->room.mode == NetGuestNetplayMode::rollback;
    step->number = 2;
    step->title = tr(state, Str::guests_game);
    step->done = join->game[0] != '\0';
    step->press = NetplayWindowPress::pick_game;
    step->focus = NetplayJoinFocus::game;
    std::snprintf(step->text, sizeof(step->text), "%s", tr(state, Str::join_game_select));
    if (step->done)
    {
        std::snprintf(step->text, sizeof(step->text), "%s", join->game);
    }
    else if (join->other_game)
    {
        std::snprintf(step->text, sizeof(step->text), tr(state, Str::join_game_other), join->room.game.name);
    }
    else if (join->room.game.name[0] != '\0')
    {
        std::snprintf(step->text, sizeof(step->text), tr(state, rollback ? Str::join_game_same : Str::join_game_links),
                      join->room.game.name);
    }
    if (!join->asking)
    {
        Str help = rollback ? Str::join_pick_rollback_help : Str::join_pick_help;
        step->button = tr(state, Str::join_pick);
        step->button_enabled = join->may_pick;
        step->button_help = tr(state, join->may_pick ? help : Str::join_pick_blocked);
    }
}

// LINK CABLE: the host's game, which this device runs too. It is looked for
// among this device's games; a button only when it wasn't found.
static void host_game_step(const NetplayWindowState* state, NetplayJoinStep* step)
{
    const NetplayJoinState* join = &state->join;
    Str text = Str::join_host_game_looking;
    if (join->host_game == NetplayHostGame::here)
    {
        text = Str::join_host_game_here;
    }
    else if (join->host_game == NetplayHostGame::core_first)
    {
        text = Str::join_pick_blocked;
    }
    else if (join->host_game == NetplayHostGame::missing)
    {
        text = join->other_host_game ? Str::join_game_other : Str::join_host_game_missing;
    }
    step->number = 3;
    step->title = tr(state, Str::join_host_game);
    step->done = join->host_game == NetplayHostGame::here;
    step->press = NetplayWindowPress::pick_host_game;
    step->focus = NetplayJoinFocus::host_game;
    step->note = tr(state, Str::join_cable_save);
    std::snprintf(step->text, sizeof(step->text), tr(state, text), join->room.game.name);
    if (join->host_game == NetplayHostGame::missing && !join->asking)
    {
        step->button = tr(state, Str::join_pick);
        step->button_enabled = join->may_pick;
        step->button_help = tr(state, join->may_pick ? Str::join_host_game_help : Str::join_pick_blocked);
    }
}

uint32_t netplay_join_steps(const NetplayWindowState* state, NetplayJoinStep* steps)
{
    if (!state->join.room_known)
    {
        return 0;
    }
    core_step(state, &steps[0]);
    game_step(state, &steps[1]);
    if (state->join.host_game == NetplayHostGame::not_needed)
    {
        return 2;
    }
    host_game_step(state, &steps[2]);
    return 3;
}

// The host as the texts name it: "HOST" until its name is known.
static const char* host_name(const NetplayWindowState* state)
{
    return state->join.host[0] != '\0' ? state->join.host : tr(state, Str::guests_host);
}

void netplay_joining_line(const NetplayWindowState* state, char* out, size_t out_size)
{
    const NetplayJoinState* join = &state->join;
    out[0] = '\0';
    if (join->step == LinkJoinStep::connecting && join->asking)
    {
        std::snprintf(out, out_size, tr(state, Str::join_waiting), host_name(state), static_cast<unsigned>(join->seconds_left));
    }
    else if (join->step == LinkJoinStep::connecting || join->step == LinkJoinStep::waiting_room)
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::join_connecting));
    }
    else if (join->step == LinkJoinStep::starting)
    {
        std::snprintf(out, out_size, "%s", tr(state, Str::join_starting));
    }
    else if (join->refusal == NetClientRefusal::guest_refused)
    {
        Str text = join->again_seconds > 0 ? Str::join_refused_wait : Str::join_refused;
        std::snprintf(out, out_size, tr(state, text), host_name(state), static_cast<unsigned>(join->again_seconds));
    }
    else if (join->refusal != NetClientRefusal::none)
    {
        std::snprintf(out, out_size, "%s", tr(state, pairing_refusal_text(join->refusal)));
    }
}

void netplay_join_help(const NetplayWindowState* state, char* out, size_t out_size)
{
    const NetplayJoinState* join = &state->join;
    netplay_joining_line(state, out, out_size);
    if (out[0] != '\0')
    {
        return;
    }
    if (join->may_join && join->step == LinkJoinStep::preparing)
    {
        std::snprintf(out, out_size, tr(state, Str::join_ask_help), host_name(state));
        return;
    }
    bool cable = join->host_game != NetplayHostGame::not_needed;
    Str blocked = cable ? Str::join_cable_blocked : Str::join_join_blocked;
    std::snprintf(out, out_size, "%s", tr(state, join->may_join ? Str::join_join_help : blocked));
}

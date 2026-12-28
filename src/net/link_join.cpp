#include "link_join.h"

static void go(LinkJoin* join, LinkJoinStep step, uint64_t now_ms)
{
    join->step = step;
    join->step_ms = now_ms;
}

static void finish(LinkJoin* join, LinkJoinEnd end, NetClientRefusal refusal, uint64_t now_ms)
{
    join->end = end;
    join->refusal = refusal;
    go(join, LinkJoinStep::ended, now_ms);
}

void link_join_start(LinkJoin* join, uint64_t now_ms)
{
    *join = LinkJoin{};
    go(join, LinkJoinStep::connecting, now_ms);
}

void link_join_ready(LinkJoin* join, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::connecting)
    {
        go(join, LinkJoinStep::waiting_room, now_ms);
    }
}

void link_join_room(LinkJoin* join, const NetGuestNetplayRoom* room, uint8_t seat, uint64_t now_ms)
{
    if (join->step != LinkJoinStep::connecting && join->step != LinkJoinStep::waiting_room)
    {
        return;
    }
    join->room = *room;
    join->seat = seat;
    join->core = LinkJoinCore::unknown;
    go(join, LinkJoinStep::choosing, now_ms);
}

void link_join_update(LinkJoin* join, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::waiting_room && now_ms - join->step_ms >= LINK_JOIN_ROOM_MS)
    {
        finish(join, LinkJoinEnd::stream_room, NetClientRefusal::none, now_ms);
    }
}

LinkJoinCore link_join_check(const NetGuestCore* host, const LinkJoinInstalled* installed, size_t count,
                             int32_t* index)
{
    *index = -1;
    for (size_t i = 0; i < count; i++)
    {
        const LinkJoinInstalled* one = &installed[i];
        if (one->library_name != host->library_name)
        {
            continue;
        }
        *index = static_cast<int32_t>(i);
        // The host's own rule (net_guest_core_check), on what this device has.
        NetGuestCore ours;
        if (!net_guest_core_set(&ours, one->library_name.c_str(), one->version.c_str(), one->build.c_str()))
        {
            // A version or build the wire can't carry: never the host's.
            return LinkJoinCore::other_version;
        }
        switch (net_guest_core_check(host, &ours))
        {
        case NetGuestCoreCheck::same_build:
            return LinkJoinCore::same_build;
        case NetGuestCoreCheck::unverified:
            return LinkJoinCore::unverified;
        case NetGuestCoreCheck::other_build:
            return LinkJoinCore::other_build;
        case NetGuestCoreCheck::other_core:
        case NetGuestCoreCheck::other_version:
            return LinkJoinCore::other_version;
        }
        return LinkJoinCore::other_version;
    }
    return LinkJoinCore::missing;
}

bool link_join_core_usable(LinkJoinCore core)
{
    return core == LinkJoinCore::same_build || core == LinkJoinCore::unverified;
}

void link_join_check_cores(LinkJoin* join, const std::vector<LinkJoinInstalled>* installed)
{
    if (join->step != LinkJoinStep::choosing)
    {
        return;
    }
    int32_t index = -1;
    join->core = link_join_check(&join->room.core, installed->data(), installed->size(), &index);
    join->core_path = link_join_core_usable(join->core) ? (*installed)[static_cast<size_t>(index)].path : std::string();
}

bool link_join_may_pick(const LinkJoin* join)
{
    return join->step == LinkJoinStep::choosing && link_join_core_usable(join->core);
}

void link_join_pick_game(LinkJoin* join, const char* game_path)
{
    if (link_join_may_pick(join))
    {
        join->game_path = game_path;
    }
}

bool link_join_may_join(const LinkJoin* join)
{
    return link_join_may_pick(join) && !join->game_path.empty();
}

bool link_join_press_join(LinkJoin* join, uint64_t now_ms)
{
    if (!link_join_may_join(join))
    {
        return false;
    }
    go(join, LinkJoinStep::starting, now_ms);
    return true;
}

LinkJoinGameAction link_join_game(LinkJoin* join, bool game_running, const char* core_path, bool netpacket,
                                  uint64_t now_ms)
{
    bool ours = game_running && core_path != nullptr && join->core_path == core_path;
    if (join->step == LinkJoinStep::starting)
    {
        // The start may still be on its way (SAFE START asks first): only
        // our core running counts, the game before it doesn't.
        if (!ours)
        {
            return LinkJoinGameAction::none;
        }
        if (!netpacket)
        {
            finish(join, LinkJoinEnd::no_netpacket, NetClientRefusal::none, now_ms);
            return LinkJoinGameAction::leave;
        }
        go(join, LinkJoinStep::checking, now_ms);
        return LinkJoinGameAction::send_core;
    }
    if (link_join_in_game(join) && !ours)
    {
        bool connected = join->step != LinkJoinStep::host_left;
        finish(join, LinkJoinEnd::game_stopped, NetClientRefusal::none, now_ms);
        return connected ? LinkJoinGameAction::stopped : LinkJoinGameAction::none;
    }
    return LinkJoinGameAction::none;
}

void link_join_core_ok(LinkJoin* join, bool unverified, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::checking)
    {
        join->unverified = unverified;
        go(join, LinkJoinStep::playing, now_ms);
    }
}

NetClientRefusal link_join_bye_refusal(NetGuestBye bye)
{
    switch (bye)
    {
    case NetGuestBye::kicked:
        return NetClientRefusal::guest_kicked;
    case NetGuestBye::netplay_app:
        return NetClientRefusal::guest_netplay_app;
    case NetGuestBye::netplay_core:
        return NetClientRefusal::guest_netplay_core;
    case NetGuestBye::netplay_build:
        return NetClientRefusal::guest_netplay_build;
    case NetGuestBye::none:
    case NetGuestBye::ended:
        break;
    }
    return NetClientRefusal::none;
}

void link_join_closed(LinkJoin* join, bool refused, NetClientRefusal refusal, NetGuestBye bye, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::idle || join->step == LinkJoinStep::ended ||
        join->step == LinkJoinStep::host_left)
    {
        return;
    }
    NetClientRefusal why = refused ? refusal : link_join_bye_refusal(bye);
    if (why == NetClientRefusal::none && link_join_in_game(join))
    {
        // The host ended the session or went silent: our game runs on alone.
        go(join, LinkJoinStep::host_left, now_ms);
        return;
    }
    if (why == NetClientRefusal::none)
    {
        // Gone before our game ran: as a link that doesn't work any more.
        why = NetClientRefusal::guest_link;
    }
    finish(join, LinkJoinEnd::refused, why, now_ms);
}

bool link_join_cancel(LinkJoin* join, uint64_t now_ms)
{
    if (!link_join_connected(join) || link_join_in_game(join))
    {
        return false;
    }
    finish(join, LinkJoinEnd::cancelled, NetClientRefusal::none, now_ms);
    return true;
}

void link_join_reset(LinkJoin* join)
{
    *join = LinkJoin{};
}

bool link_join_connected(const LinkJoin* join)
{
    switch (join->step)
    {
    case LinkJoinStep::connecting:
    case LinkJoinStep::waiting_room:
    case LinkJoinStep::choosing:
    case LinkJoinStep::starting:
    case LinkJoinStep::checking:
    case LinkJoinStep::playing:
        return true;
    case LinkJoinStep::idle:
    case LinkJoinStep::host_left:
    case LinkJoinStep::ended:
        break;
    }
    return false;
}

bool link_join_in_game(const LinkJoin* join)
{
    return join->step == LinkJoinStep::checking || join->step == LinkJoinStep::playing ||
           join->step == LinkJoinStep::host_left;
}

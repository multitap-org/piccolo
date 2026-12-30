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

void link_join_prepare(LinkJoin* join, const NetGuestNetplayRoom* room, uint64_t now_ms)
{
    *join = LinkJoin{};
    join->prepared = true;
    join->room = *room;
    go(join, LinkJoinStep::preparing, now_ms);
}

// Both devices run both consoles of a LINK CABLE room.
static bool host_game_ready(const LinkJoin* join)
{
    return join->room.mode != NetGuestNetplayMode::link_cable || join->host_game_here;
}

static bool games_ready(const LinkJoin* join)
{
    return !join->game_path.empty() && host_game_ready(join);
}

bool link_join_may_ask(const LinkJoin* join, uint64_t now_ms)
{
    return join->step == LinkJoinStep::preparing && link_join_core_usable(join->core) && games_ready(join) &&
           now_ms >= join->again_ms;
}

bool link_join_ask(LinkJoin* join, uint64_t now_ms)
{
    if (!link_join_may_ask(join, now_ms))
    {
        return false;
    }
    join->refusal = NetClientRefusal::none;
    join->asking = true;
    go(join, LinkJoinStep::connecting, now_ms);
    return true;
}

uint32_t link_join_again_seconds(const LinkJoin* join, uint64_t now_ms)
{
    if (join->step != LinkJoinStep::preparing || now_ms >= join->again_ms)
    {
        return 0;
    }
    return static_cast<uint32_t>((join->again_ms - now_ms + 999) / 1000);
}

bool link_join_go_on(LinkJoin* join)
{
    if (!join->prepared || join->step != LinkJoinStep::choosing || join->core == LinkJoinCore::unknown)
    {
        return false;
    }
    join->prepared = false;   // once: from here on it is a join like a link's
    return link_join_may_join(join);
}

void link_join_ready(LinkJoin* join, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::connecting)
    {
        join->asking = false;   // let in
        go(join, LinkJoinStep::waiting_room, now_ms);
    }
}

void link_join_room(LinkJoin* join, const NetGuestNetplayRoom* room, uint8_t seat, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::checking || join->step == LinkJoinStep::playing)
    {
        join->room = *room;
        join->seat = seat;
        go(join, LinkJoinStep::starting, now_ms);
        return;
    }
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

// One installed core against the host's (the host's own rule,
// net_guest_core_check, on what this device has).
static LinkJoinCore check_one(const NetGuestCore* host, const LinkJoinInstalled* one)
{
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

// How good a match is, best first (the same build, then unverified, then
// why not), so the best of two files of the core is the one used.
static int rank(LinkJoinCore core)
{
    switch (core)
    {
    case LinkJoinCore::same_build:
        return 0;
    case LinkJoinCore::unverified:
        return 1;
    case LinkJoinCore::other_build:
        return 2;
    default:
        return 3;
    }
}

LinkJoinCore link_join_check(const NetGuestCore* host, const LinkJoinInstalled* installed, size_t count,
                             int32_t* index)
{
    *index = -1;
    LinkJoinCore best = LinkJoinCore::missing;
    for (size_t i = 0; i < count; i++)
    {
        const LinkJoinInstalled* one = &installed[i];
        if (one->library_name != host->library_name)
        {
            continue;
        }
        LinkJoinCore found = check_one(host, one);
        if (*index < 0 || rank(found) < rank(best))
        {
            best = found;
            *index = static_cast<int32_t>(i);
        }
    }
    return best;
}

bool link_join_core_usable(LinkJoinCore core)
{
    return core != LinkJoinCore::unknown && core != LinkJoinCore::missing;
}

bool link_join_core_differs(LinkJoinCore core)
{
    return core == LinkJoinCore::other_version || core == LinkJoinCore::other_build;
}

void link_join_check_cores(LinkJoin* join, const std::vector<LinkJoinInstalled>* installed)
{
    if (join->step != LinkJoinStep::preparing && join->step != LinkJoinStep::choosing)
    {
        return;
    }
    int32_t index = -1;
    join->core = link_join_check(&join->room.core, installed->data(), installed->size(), &index);
    join->core_path = link_join_core_usable(join->core) ? (*installed)[static_cast<size_t>(index)].path : std::string();
}

bool link_join_may_pick(const LinkJoin* join)
{
    return (join->step == LinkJoinStep::preparing || join->step == LinkJoinStep::choosing) &&
           link_join_core_usable(join->core);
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
    return join->step == LinkJoinStep::choosing && link_join_core_usable(join->core) && games_ready(join);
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

bool link_join_take_running(LinkJoin* join, const char* game_path, uint64_t now_ms)
{
    if (join->step != LinkJoinStep::choosing || !link_join_core_usable(join->core) || !host_game_ready(join) ||
        game_path[0] == '\0')
    {
        return false;
    }
    join->game_path = game_path;
    join->took_running = true;
    go(join, LinkJoinStep::starting, now_ms);
    return true;
}

LinkJoinGameAction link_join_game(LinkJoin* join, bool ours_running, bool netpacket, uint64_t now_ms)
{
    bool ours = ours_running;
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
        finish(join, connected ? LinkJoinEnd::game_stopped : LinkJoinEnd::after_host, NetClientRefusal::none, now_ms);
        return connected ? LinkJoinGameAction::stopped : LinkJoinGameAction::none;
    }
    return LinkJoinGameAction::none;
}

void link_join_start_failed(LinkJoin* join, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::starting)
    {
        finish(join, LinkJoinEnd::start_failed, NetClientRefusal::none, now_ms);
    }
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
    case NetGuestBye::ask_refused:
        return NetClientRefusal::guest_refused;
    case NetGuestBye::none:
    case NetGuestBye::ended:
        break;
    }
    return NetClientRefusal::none;
}

void link_join_closed(LinkJoin* join, bool refused, NetClientRefusal refusal, NetGuestBye bye, uint64_t now_ms)
{
    if (join->step == LinkJoinStep::idle || join->step == LinkJoinStep::preparing ||
        join->step == LinkJoinStep::ended || join->step == LinkJoinStep::host_left)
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
    if (join->prepared)
    {
        // The core and the game stay ready; JOINING says why and may ask again.
        join->refusal = why;
        join->asking = false;
        join->seat = 0;
        join->again_ms = why == NetClientRefusal::guest_refused ? now_ms + LINK_JOIN_AGAIN_MS : 0;
        go(join, LinkJoinStep::preparing, now_ms);
        return;
    }
    finish(join, LinkJoinEnd::refused, why, now_ms);
}

bool link_join_cancel(LinkJoin* join, uint64_t now_ms)
{
    if (join->step != LinkJoinStep::preparing && (!link_join_connected(join) || link_join_in_game(join)))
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
    case LinkJoinStep::preparing:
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

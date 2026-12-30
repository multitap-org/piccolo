// Checks JOIN's process (link_join.h) with no window and no network: the
// steps from the link opened to the game linked, the core check on this
// device (the same build, unverified, missing, another version or build), a
// room that never says it is one (a STREAM room), refusals before and after
// the welcome, the host leaving while the game runs, the game stopping,
// CANCEL, the browser's join panel joining with the game that runs, and a
// room found on the local network asked: waiting, let in, refused.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <vector>

#include "link_join.h"
#include "test_check.h"

constexpr uint64_t NOW = 1000;

static NetGuestNetplayRoom room_of(const char* name, const char* version, const char* build)
{
    NetGuestNetplayRoom room;
    net_guest_core_set(&room.core, name, version, build);
    room.seats = 3;
    return room;
}

static LinkJoinInstalled installed(const char* path, const char* name, const char* version, const char* build)
{
    LinkJoinInstalled one;
    one.path = path;
    one.library_name = name;
    one.version = version;
    one.build = build;
    return one;
}

// A join that reached the room with `cores` installed.
static LinkJoin choosing(const NetGuestNetplayRoom* room, const std::vector<LinkJoinInstalled>* cores)
{
    LinkJoin join;
    link_join_start(&join, NOW);
    link_join_ready(&join, NOW + 10);
    link_join_room(&join, room, 2, NOW + 20);
    link_join_check_cores(&join, cores);
    return join;
}

static void test_check()
{
    NetGuestNetplayRoom room = room_of("melonDS DS", "1.4.0", "a1b2");
    std::vector<LinkJoinInstalled> cores = {
        installed("/cores/snes9x_libretro.so", "Snes9x", "1.63", "ffff"),
        installed("/cores/melondsds_libretro.so", "melonDS DS", "1.4.0", "a1b2"),
    };
    int32_t index = -1;
    check(link_join_check(&room.core, cores.data(), cores.size(), &index) == LinkJoinCore::same_build && index == 1,
          "check: the same name, version and build");
    cores[1].build = "";
    check(link_join_check(&room.core, cores.data(), cores.size(), &index) == LinkJoinCore::unverified,
          "check: our build unknown (installed by hand) is unverified");
    NetGuestNetplayRoom by_hand = room_of("melonDS DS", "1.4.0", "");
    cores[1].build = "a1b2";
    check(link_join_check(&by_hand.core, cores.data(), cores.size(), &index) == LinkJoinCore::unverified,
          "check: the host's build unknown is unverified too");
    cores[1].build = "c3d4";
    check(link_join_check(&room.core, cores.data(), cores.size(), &index) == LinkJoinCore::other_build,
          "check: both builds known and different");
    cores[1].version = "1.3.0";
    cores[1].build = "";
    check(link_join_check(&room.core, cores.data(), cores.size(), &index) == LinkJoinCore::other_version,
          "check: another version (a build unknown: the version decides)");
    // Two files of the core (one by hand, one downloaded): the matching one, wherever it is.
    cores.push_back(installed("/cores/melondsds2_libretro.so", "melonDS DS", "1.4.0", "a1b2"));
    check(link_join_check(&room.core, cores.data(), cores.size(), &index) == LinkJoinCore::same_build && index == 2,
          "check: of two files of the core, the same build");
    cores.pop_back();
    cores.erase(cores.begin() + 1);
    check(link_join_check(&room.core, cores.data(), cores.size(), &index) == LinkJoinCore::missing && index == -1,
          "check: nothing installed has the room's core");
    check(link_join_check(&room.core, nullptr, 0, &index) == LinkJoinCore::missing, "check: no cores at all");
    check(link_join_core_usable(LinkJoinCore::same_build) && link_join_core_usable(LinkJoinCore::unverified) &&
              link_join_core_usable(LinkJoinCore::other_build) && link_join_core_usable(LinkJoinCore::other_version) &&
              !link_join_core_usable(LinkJoinCore::missing) && !link_join_core_usable(LinkJoinCore::unknown),
          "check: any build of the core can join");
    check(link_join_core_differs(LinkJoinCore::other_build) && link_join_core_differs(LinkJoinCore::other_version) &&
              !link_join_core_differs(LinkJoinCore::same_build) && !link_join_core_differs(LinkJoinCore::unverified) &&
              !link_join_core_differs(LinkJoinCore::missing) && !link_join_core_differs(LinkJoinCore::unknown),
          "check: which ones are known to differ");
}

static void test_to_playing()
{
    NetGuestNetplayRoom room = room_of("melonDS DS", "1.4.0", "a1b2");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/melondsds_libretro.so", "melonDS DS", "1.4.0", "a1b2")};
    LinkJoin join;
    link_join_start(&join, NOW);
    check(join.step == LinkJoinStep::connecting && link_join_connected(&join), "start: connecting");
    check(!link_join_may_pick(&join), "connecting: no PICK GAME");
    link_join_ready(&join, NOW + 10);
    check(join.step == LinkJoinStep::waiting_room, "ready: waiting for the room");
    link_join_room(&join, &room, 2, NOW + 20);
    check(join.step == LinkJoinStep::choosing && join.seat == 2 && join.core == LinkJoinCore::unknown,
          "room: choosing, our seat kept, the core not checked yet");
    link_join_check_cores(&join, &cores);
    check(join.core == LinkJoinCore::same_build && join.core_path == "/cores/melondsds_libretro.so",
          "the core check finds the installed core");
    check(link_join_may_pick(&join) && !link_join_may_join(&join), "PICK GAME, but no JOIN without a game");
    check(!link_join_press_join(&join, NOW + 30) && join.step == LinkJoinStep::choosing, "JOIN without a game: nothing");
    link_join_pick_game(&join, "/games/pokemon.nds");
    check(link_join_may_join(&join), "a game picked: JOIN");
    check(link_join_press_join(&join, NOW + 40) && join.step == LinkJoinStep::starting, "JOIN: starting");
    // The previous game may still run (SAFE START asks first): it doesn't count.
    check(link_join_game(&join, false, true, NOW + 50) == LinkJoinGameAction::none &&
              join.step == LinkJoinStep::starting,
          "starting: another core running is not ours");
    check(link_join_game(&join, false, false, NOW + 60) == LinkJoinGameAction::none, "starting: nothing runs yet");
    check(link_join_game(&join, true, true, NOW + 70) == LinkJoinGameAction::send_core &&
              join.step == LinkJoinStep::checking && link_join_in_game(&join),
          "our game runs with netpacket: say its core");
    check(link_join_game(&join, true, true, NOW + 80) == LinkJoinGameAction::none,
          "checking: said once");
    link_join_core_ok(&join, false, NOW + 90);
    check(join.step == LinkJoinStep::playing && !join.unverified, "the host took it: playing");
    check(!link_join_cancel(&join, NOW + 100) && join.step == LinkJoinStep::playing,
          "CANCEL while playing only closes the window");
    check(link_join_game(&join, false, false, NOW + 110) == LinkJoinGameAction::stopped &&
              join.step == LinkJoinStep::ended && join.end == LinkJoinEnd::game_stopped,
          "the game stopped: say so, ended");
    link_join_reset(&join);
    check(join.step == LinkJoinStep::idle && !link_join_connected(&join), "reset: idle");
}

static void test_another_game_loaded()
{
    NetGuestNetplayRoom room = room_of("gpSP", "0.9", "");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/gpsp_libretro.so", "gpSP", "0.9", "")};
    LinkJoin join = choosing(&room, &cores);
    check(join.core == LinkJoinCore::unverified, "a core without build ids: unverified");
    link_join_pick_game(&join, "/games/a.gba");
    link_join_press_join(&join, NOW + 30);
    link_join_game(&join, true, true, NOW + 40);
    link_join_core_ok(&join, true, NOW + 50);
    check(join.step == LinkJoinStep::playing && join.unverified, "the host warns: unverified");
    check(link_join_game(&join, false, true, NOW + 60) == LinkJoinGameAction::stopped,
          "another core's game loaded: our game stopped");
}

static void test_no_netpacket()
{
    NetGuestNetplayRoom room = room_of("gpSP", "0.9", "");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/gpsp_libretro.so", "gpSP", "0.9", "")};
    LinkJoin join = choosing(&room, &cores);
    link_join_pick_game(&join, "/games/a.gba");
    link_join_press_join(&join, NOW + 30);
    check(link_join_game(&join, true, false, NOW + 40) == LinkJoinGameAction::leave &&
              join.step == LinkJoinStep::ended && join.end == LinkJoinEnd::no_netpacket,
          "a core that gives no netpacket: leave the room");
}

static void test_start_failed()
{
    NetGuestNetplayRoom room = room_of("gpSP", "0.9", "");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/gpsp_libretro.so", "gpSP", "0.9", "")};
    LinkJoin join = choosing(&room, &cores);
    link_join_pick_game(&join, "/games/a.gba");
    link_join_press_join(&join, NOW + 30);
    link_join_start_failed(&join, NOW + 40);
    check(join.step == LinkJoinStep::ended && join.end == LinkJoinEnd::start_failed,
          "JOIN's start didn't go through: the join ends");
    link_join_start_failed(&join, NOW + 50);
    check(join.end == LinkJoinEnd::start_failed, "only from starting");
}

static void test_core_not_usable()
{
    NetGuestNetplayRoom room = room_of("melonDS DS", "1.4.0", "a1b2");
    std::vector<LinkJoinInstalled> none;
    LinkJoin join = choosing(&room, &none);
    check(join.core == LinkJoinCore::missing && join.core_path.empty(), "missing core: no path");
    check(!link_join_may_pick(&join), "missing core: no PICK GAME");
    link_join_pick_game(&join, "/games/a.nds");
    check(join.game_path.empty() && !link_join_may_join(&join), "missing core: a game can't be picked");
    std::vector<LinkJoinInstalled> other = {installed("/cores/melondsds_libretro.so", "melonDS DS", "1.4.0", "ffff")};
    LinkJoin second = choosing(&room, &other);
    check(second.core == LinkJoinCore::other_build && second.core_path == "/cores/melondsds_libretro.so" &&
              link_join_may_pick(&second),
          "another build: it is used");
    link_join_pick_game(&second, "/games/a.nds");
    check(link_join_may_join(&second), "another build: JOIN ROOM");
}

static void test_stream_room()
{
    LinkJoin join;
    link_join_start(&join, NOW);
    link_join_ready(&join, NOW + 10);
    link_join_update(&join, NOW + 10 + LINK_JOIN_ROOM_MS - 1);
    check(join.step == LinkJoinStep::waiting_room, "the room may still come");
    link_join_update(&join, NOW + 10 + LINK_JOIN_ROOM_MS);
    check(join.step == LinkJoinStep::ended && join.end == LinkJoinEnd::stream_room,
          "no room said: a STREAM room, ended");
    LinkJoin connecting;
    link_join_start(&connecting, NOW);
    link_join_update(&connecting, NOW + 60000);
    check(connecting.step == LinkJoinStep::connecting, "connecting has no time-out of its own (the client has)");
}

static void test_refusals()
{
    // Before the welcome: the client's refusal.
    LinkJoin full;
    link_join_start(&full, NOW);
    link_join_closed(&full, true, NetClientRefusal::guest_full, NetGuestBye::none, NOW + 10);
    check(full.step == LinkJoinStep::ended && full.end == LinkJoinEnd::refused &&
              full.refusal == NetClientRefusal::guest_full,
          "FULL: refused before a game is picked");
    LinkJoin app;
    link_join_start(&app, NOW);
    link_join_closed(&app, true, NetClientRefusal::guest_netplay_app, NetGuestBye::none, NOW + 10);
    check(app.refusal == NetClientRefusal::guest_netplay_app, "another app: refused");
    // After it: the host's bye.
    NetGuestNetplayRoom room = room_of("melonDS DS", "1.4.0", "a1b2");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/melondsds_libretro.so", "melonDS DS", "1.4.0", "")};
    LinkJoin join = choosing(&room, &cores);
    link_join_pick_game(&join, "/games/a.nds");
    link_join_press_join(&join, NOW + 30);
    link_join_game(&join, true, true, NOW + 40);
    link_join_closed(&join, false, NetClientRefusal::none, NetGuestBye::netplay_build, NOW + 50);
    check(join.step == LinkJoinStep::ended && join.refusal == NetClientRefusal::guest_netplay_build,
          "the host refused our core's build: ended, with its words");
    check(link_join_game(&join, false, false, NOW + 60) == LinkJoinGameAction::none,
          "ended: the game stopping later says nothing");
    LinkJoin choosing_closed = choosing(&room, &cores);
    link_join_closed(&choosing_closed, false, NetClientRefusal::none, NetGuestBye::ended, NOW + 50);
    check(choosing_closed.step == LinkJoinStep::ended && choosing_closed.refusal == NetClientRefusal::guest_link,
          "the session ended before our game ran: the link doesn't work any more");
    check(link_join_bye_refusal(NetGuestBye::kicked) == NetClientRefusal::guest_kicked &&
              link_join_bye_refusal(NetGuestBye::netplay_core) == NetClientRefusal::guest_netplay_core &&
              link_join_bye_refusal(NetGuestBye::ended) == NetClientRefusal::none,
          "byes as refusals");
}

static void test_host_left()
{
    NetGuestNetplayRoom room = room_of("melonDS DS", "1.4.0", "a1b2");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/melondsds_libretro.so", "melonDS DS", "1.4.0", "a1b2")};
    LinkJoin join = choosing(&room, &cores);
    link_join_pick_game(&join, "/games/a.nds");
    link_join_press_join(&join, NOW + 30);
    link_join_game(&join, true, true, NOW + 40);
    link_join_core_ok(&join, false, NOW + 50);
    link_join_closed(&join, false, NetClientRefusal::none, NetGuestBye::ended, NOW + 60);
    check(join.step == LinkJoinStep::host_left && link_join_in_game(&join) && !link_join_connected(&join),
          "the host left while playing: the game runs on alone");
    link_join_closed(&join, false, NetClientRefusal::none, NetGuestBye::none, NOW + 70);
    check(join.step == LinkJoinStep::host_left, "host left: a second close changes nothing");
    check(link_join_game(&join, false, false, NOW + 80) == LinkJoinGameAction::none &&
              join.step == LinkJoinStep::ended && join.end == LinkJoinEnd::after_host,
          "host left, then the game stopped: nobody to tell, ended without a second word");
    // Silent before the OK, our game running: the same.
    LinkJoin silent = choosing(&room, &cores);
    link_join_pick_game(&silent, "/games/a.nds");
    link_join_press_join(&silent, NOW + 30);
    link_join_game(&silent, true, true, NOW + 40);
    link_join_closed(&silent, false, NetClientRefusal::none, NetGuestBye::none, NOW + 50);
    check(silent.step == LinkJoinStep::host_left, "the host went silent while checking: host left");
    // Kicked while playing: ended with the host's words (the game still runs).
    LinkJoin kicked = choosing(&room, &cores);
    link_join_pick_game(&kicked, "/games/a.nds");
    link_join_press_join(&kicked, NOW + 30);
    link_join_game(&kicked, true, true, NOW + 40);
    link_join_core_ok(&kicked, false, NOW + 50);
    link_join_closed(&kicked, false, NetClientRefusal::none, NetGuestBye::kicked, NOW + 60);
    check(kicked.step == LinkJoinStep::ended && kicked.refusal == NetClientRefusal::guest_kicked, "kicked: ended");
}

static void test_cancel()
{
    NetGuestNetplayRoom room = room_of("melonDS DS", "1.4.0", "a1b2");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/melondsds_libretro.so", "melonDS DS", "1.4.0", "a1b2")};
    LinkJoin join = choosing(&room, &cores);
    check(link_join_cancel(&join, NOW + 30) && join.step == LinkJoinStep::ended && join.end == LinkJoinEnd::cancelled,
          "CANCEL while choosing: ended");
    LinkJoin idle;
    check(!link_join_cancel(&idle, NOW), "CANCEL with nothing open: nothing");
    LinkJoin connecting;
    link_join_start(&connecting, NOW);
    check(link_join_cancel(&connecting, NOW + 5), "CANCEL while connecting: ended");
    // A room said twice (or after the choice) changes nothing.
    LinkJoin again = choosing(&room, &cores);
    link_join_pick_game(&again, "/games/a.nds");
    NetGuestNetplayRoom other = room_of("gpSP", "0.9", "");
    link_join_room(&again, &other, 3, NOW + 40);
    check(again.seat == 2 && again.game_path == "/games/a.nds", "a second room is ignored");
    // While linked, the room again is the host's game starting over: our
    // core is said once more, and we are linked again.
    check(link_join_press_join(&again, NOW + 50) &&
              link_join_game(&again, true, true, NOW + 60) == LinkJoinGameAction::send_core,
          "the game runs, its core said");
    link_join_core_ok(&again, false, NOW + 70);
    check(again.step == LinkJoinStep::playing, "linked");
    link_join_room(&again, &room, 2, NOW + 80);
    check(again.step == LinkJoinStep::starting && again.game_path == "/games/a.nds", "the room again while linked: over again");
    check(link_join_game(&again, true, true, NOW + 90) == LinkJoinGameAction::send_core &&
              again.step == LinkJoinStep::checking,
          "our core is said again");
    link_join_core_ok(&again, false, NOW + 100);
    check(again.step == LinkJoinStep::playing, "and linked again");
}

// The browser's join panel: its Join was the yes, and its game already runs
// with the room's core. No JOIN to press, nothing started: that game is ours.
static void test_take_running()
{
    NetGuestNetplayRoom room = room_of("mGBA", "0.10.5", "a1b2");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/mgba_libretro.so", "mGBA", "0.10.5", "a1b2")};
    LinkJoin waiting;
    link_join_start(&waiting, NOW);
    check(!link_join_take_running(&waiting, "/games/emerald.gba", NOW + 10) && waiting.step == LinkJoinStep::connecting,
          "take running: not before the room is known");
    LinkJoin join = choosing(&room, &cores);
    check(!link_join_take_running(&join, "", NOW + 30) && join.step == LinkJoinStep::choosing,
          "take running: no game, nothing taken");
    check(link_join_take_running(&join, "/games/emerald.gba", NOW + 40) && join.step == LinkJoinStep::starting &&
              join.took_running && join.game_path == "/games/emerald.gba",
          "take running: the game that runs is the one picked, JOIN as pressed");
    check(link_join_game(&join, true, true, NOW + 50) == LinkJoinGameAction::send_core &&
              join.step == LinkJoinStep::checking,
          "take running: our game at once, its core said");
    link_join_core_ok(&join, false, NOW + 60);
    check(join.step == LinkJoinStep::playing, "take running: playing");

    std::vector<LinkJoinInstalled> other = {installed("/cores/mgba_libretro.so", "mGBA", "0.10.4", "")};
    LinkJoin old = choosing(&room, &other);
    check(link_join_take_running(&old, "/games/emerald.gba", NOW + 30) && old.took_running,
          "take running: another version here is used too");
    other[0].library_name = "VBA-M";
    LinkJoin missing = choosing(&room, &other);
    check(!link_join_take_running(&missing, "/games/emerald.gba", NOW + 30) && missing.step == LinkJoinStep::choosing &&
              !missing.took_running && missing.game_path.empty(),
          "take running: another core here, JOIN stays to say why");

    LinkJoin plain = choosing(&room, &cores);
    link_join_pick_game(&plain, "/games/emerald.gba");
    link_join_press_join(&plain, NOW + 30);
    check(!plain.took_running, "JOIN pressed: a start of its own, nothing taken");
}

// A room picked from GAME ROOMS: ready first, then its host is asked; let in,
// it goes on by itself; not let in, it is ready to ask again.
static void test_prepared()
{
    NetGuestNetplayRoom room = room_of("mGBA", "0.10.3", "a1b2");
    std::vector<LinkJoinInstalled> cores = {installed("/cores/mgba_libretro.so", "mGBA", "0.10.3", "a1b2")};
    LinkJoin join;
    link_join_prepare(&join, &room, NOW);
    check(join.step == LinkJoinStep::preparing && !link_join_connected(&join), "prepared: nothing is connected yet");
    check(!link_join_may_pick(&join) && !link_join_ask(&join, NOW), "prepared: no game before the core, no ask before both");
    link_join_check_cores(&join, &cores);
    link_join_pick_game(&join, "/games/emerald.gba");
    check(link_join_ask(&join, NOW + 100) && join.step == LinkJoinStep::connecting && join.asking, "prepared: JOIN ROOM asks");

    // Not let in: ready again, and a while until the next ask.
    link_join_closed(&join, true, NetClientRefusal::guest_refused, NetGuestBye::none, NOW + 1000);
    check(join.step == LinkJoinStep::preparing && join.refusal == NetClientRefusal::guest_refused && !join.asking &&
              join.game_path == "/games/emerald.gba" && link_join_core_usable(join.core),
          "refused: the core and the game stay ready");
    check(link_join_again_seconds(&join, NOW + 1000) == LINK_JOIN_AGAIN_MS / 1000 && !link_join_may_ask(&join, NOW + 1500),
          "refused: it says how long until it can ask again");
    check(link_join_ask(&join, NOW + 1000 + LINK_JOIN_AGAIN_MS) && join.refusal == NetClientRefusal::none, "refused: then it asks again");

    // Let in: the room, and nothing left to press.
    link_join_ready(&join, NOW + 40000);
    check(join.step == LinkJoinStep::waiting_room && !join.asking, "accepted: waiting for the room");
    link_join_room(&join, &room, 1, NOW + 40010);
    check(join.step == LinkJoinStep::choosing && !link_join_go_on(&join), "accepted: the core is checked again first");
    link_join_check_cores(&join, &cores);
    check(link_join_go_on(&join) && !link_join_go_on(&join), "accepted: it goes on by itself, once");
    check(link_join_press_join(&join, NOW + 40020) && join.step == LinkJoinStep::starting, "accepted: the game starts");

    // The room changed its core meanwhile: JOINING says so.
    LinkJoin changed;
    link_join_prepare(&changed, &room, NOW);
    link_join_check_cores(&changed, &cores);
    link_join_pick_game(&changed, "/games/emerald.gba");
    link_join_ask(&changed, NOW);
    link_join_ready(&changed, NOW + 10);
    NetGuestNetplayRoom other = room_of("VBA-M", "2.1.0", "c3d4");
    link_join_room(&changed, &other, 1, NOW + 20);
    link_join_check_cores(&changed, &cores);
    check(!link_join_go_on(&changed) && changed.step == LinkJoinStep::choosing, "accepted, but on another core: it doesn't go on");
    check(link_join_bye_refusal(NetGuestBye::ask_refused) == NetClientRefusal::guest_refused, "ask: its bye as a refusal");
}

// Both devices run both consoles: the host's game has to be here too.
static void test_link_cable()
{
    NetGuestNetplayRoom room = room_of("mGBA", "0.10.3", "a1b2");
    room.mode = NetGuestNetplayMode::link_cable;
    std::vector<LinkJoinInstalled> cores = {installed("/cores/mgba_libretro.so", "mGBA", "0.10.3", "a1b2")};
    LinkJoin join;
    link_join_prepare(&join, &room, NOW);
    link_join_check_cores(&join, &cores);
    link_join_pick_game(&join, "/games/sapphire.gba");
    check(!link_join_may_ask(&join, NOW), "link cable: not asked without the host's game");
    join.host_game_here = true;
    check(link_join_ask(&join, NOW), "link cable: asked with both");
    link_join_ready(&join, NOW + 10);
    link_join_room(&join, &room, 1, NOW + 20);
    link_join_check_cores(&join, &cores);
    check(link_join_go_on(&join), "link cable: let in, it goes on by itself");

    LinkJoin invited;
    link_join_start(&invited, NOW);
    link_join_ready(&invited, NOW + 10);
    link_join_room(&invited, &room, 1, NOW + 20);
    link_join_check_cores(&invited, &cores);
    link_join_pick_game(&invited, "/games/sapphire.gba");
    check(!link_join_press_join(&invited, NOW + 30), "link cable: nor joined by a link without it");
    check(!link_join_take_running(&invited, "/games/sapphire.gba", NOW + 35) && invited.step == LinkJoinStep::choosing,
          "link cable: nor with the game that runs");
    invited.host_game_here = true;
    check(link_join_press_join(&invited, NOW + 40), "link cable: joined with both");
}

int main()
{
    test_check();
    test_to_playing();
    test_another_game_loaded();
    test_no_netpacket();
    test_start_failed();
    test_core_not_usable();
    test_stream_room();
    test_refusals();
    test_host_left();
    test_cancel();
    test_take_running();
    test_prepared();
    test_link_cable();
    return test_result("link join");
}

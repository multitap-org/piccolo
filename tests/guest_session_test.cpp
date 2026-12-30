// Checks NETPLAY's guest-link session (guest_session.h) with no window and
// no network: the card's title, the beacon's host name, whether a game is the
// session's, the preparing time-out and the card's refresh timing (driven on a
// NetAccess that was never started, with no beacon: the card's upload fails at
// once, "no HTTP in this build"), ending the session, GUESTS / ROLE / KICK
// with no link, and KICK / BAN of a guest put in the NetAccess's peer table
// by hand (which one is touched, and what BAN keeps refused).
//
// Left out: a guest actually joining (net_access_guest_ready true, guests
// told their port, a kicked or banned guest refused when it comes back) and a
// card that reaches a beacon: those need the network and a beacon
// (frontends-common's net_guest_link test covers coming back).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "guest_session.h"
#include "test_check.h"

constexpr uint64_t NOW = 10000;

static void check_title(const char* game, const char* core, const char* expected, const char* what)
{
    char title[NET_GUEST_MAX_TITLE + 1] = {};
    guest_session_title(game, core, title);
    if (std::strcmp(title, expected) != 0)
    {
        std::printf("FAIL %s: \"%s\" (expected \"%s\")\n", what, title, expected);
        g_test_failures++;
    }
}

static void check_host(const char* setting, const char* expected, const char* what)
{
    std::string host = guest_session_beacon_host(setting);
    if (host != expected)
    {
        std::printf("FAIL %s: \"%s\" (expected \"%s\")\n", what, host.c_str(), expected);
        g_test_failures++;
    }
}

static void test_title()
{
    check_title("Sonic The Hedgehog (USA) [!]", "Genesis Plus GX", "Sonic The Hedgehog", "groups in () and [] are dropped");
    check_title("Super Mario World (EN, world)", "Snes9x", "Super Mario World", "the game's name, not its tags");
    check_title("[BIOS] (World)", "SameBoy", "BIOS World", "a name that is all groups keeps their words");
    check_title("", "2048", "2048", "no name (a core without content): the core's name");
    check_title("", "", "piccolo", "no name and no core name: piccolo");
}

static void test_beacon_host()
{
    check_host("", NET_BEACON_DEFAULT_SERVER, "empty: the default server");
    check_host("beacon.example.org", "beacon.example.org", "a plain host");
    check_host("https://beacon.example.org", "beacon.example.org", "a scheme is dropped");
    check_host("beacon.example.org/some/path", "beacon.example.org", "a path is dropped");
    check_host("beacon.example.org:55430", "beacon.example.org", "a port is dropped");
    check_host("https://beacon.example.org:443/x", "beacon.example.org", "scheme, port and path");
    check_host("[::1]", "[::1]", "an IPv6 literal in brackets stays");
    check_host("[::1]:55430", "[::1]:55430", "an IPv6 literal keeps what follows the bracket");
    check_host("::1", "::1", "a bare IPv6 address (several colons) stays");
}

static void test_same_game()
{
    GuestSession session;
    session.core_path = "/cores/a.so";
    session.content_path = "/games/x.bin";
    check(guest_session_same_game(&session, "/cores/a.so", "/games/x.bin"), "the same files: a hard reset keeps the session");
    check(!guest_session_same_game(&session, "/cores/b.so", "/games/x.bin"), "another core is another game");
    check(!guest_session_same_game(&session, "/cores/a.so", "/games/y.bin"), "another content is another game");
    check(!guest_session_same_game(&session, "/cores/a.so", ""), "no content is another game");
}

// Waits for the card's upload thread (it fails at once here, no HTTP).
static void wait_card(GuestSession* session)
{
    for (uint32_t i = 0; i < 500 && guest_card_state(&session->card) == GuestCardState::sending; i++)
    {
        SDL_Delay(10);
    }
}

static NetAccess g_access;   // never started: no network, no signalling

static void test_preparing_and_refresh()
{
    g_access = NetAccess();
    GuestSession session;
    guest_session_title("Sonic (USA)", "Genesis Plus GX", session.title);
    check(std::strcmp(session.title, "Sonic") == 0, "the title for the link");
    session.players = 1;
    session.spectators = 2;
    check(!guest_session_wants_frame(&session, &g_access, NOW), "no link: no frame wanted");
    check(guest_session_update(&session, &g_access, "beacon.example.org", NOW) == GuestSessionUpdate::idle,
          "no link: nothing to do");

    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/a.so", "/games/x.bin", nullptr, true, NOW),
          "a link is made");
    check(session.live && session.preparing && !session.prepare_sent, "the new link is preparing");
    check(session.prepare_started_ms == NOW, "preparing started now");
    check(session.core_path == "/cores/a.so" && session.content_path == "/games/x.bin", "the session belongs to the game");
    check(g_access.guest_open && g_access.guest_players == 1 && g_access.guest_spectators == 2,
          "the NetAccess has the link with PLAYERS and SPECTATORS");
    check(!g_access.netplay && !session.netplay, "STREAM: not a netplay room");
    check(std::strstr(session.link_text, "beacon.example.org") != nullptr, "the link names the beacon");
    check(std::strncmp(session.link_text, "https://", 8) == 0, "a STREAM room's link opens the beacon's page");

    // Its room is never joined here: only the time-out gets it going.
    uint64_t waiting = NOW + GUEST_PREPARE_MS - 1;
    check(!guest_session_wants_frame(&session, &g_access, waiting), "waiting for the room: no frame yet");
    check(guest_session_update(&session, &g_access, "beacon.example.org", waiting) == GuestSessionUpdate::preparing,
          "waiting for the room: still preparing");
    check(!session.prepare_sent, "waiting for the room: no card sent");

    uint64_t timed_out = NOW + GUEST_PREPARE_MS;
    check(guest_session_wants_frame(&session, &g_access, timed_out), "time-out: the frame is wanted (none taken yet)");
    session.frame.pixels.assign(16, 0);   // what the app copies
    check(!guest_session_wants_frame(&session, &g_access, timed_out), "time-out: a frame was taken: not again");
    check(guest_session_update(&session, &g_access, "beacon.example.org", timed_out) == GuestSessionUpdate::preparing,
          "time-out: the card is sent");
    check(session.prepare_sent && session.preparing, "time-out: the card is on its way");
    check(session.next_refresh_ms == timed_out + GUEST_CARD_REFRESH_MS, "the refresh counts from the first send");
    check(session.frame.pixels.empty(), "the frame went to the upload");

    wait_card(&session);
    GuestCardState state = guest_card_state(&session.card);
    check(state == GuestCardState::failed || state == GuestCardState::sent, "the card's upload is over");
    session.copy_when_ready = true;
    check(guest_session_update(&session, &g_access, "beacon.example.org", timed_out + 1) == GuestSessionUpdate::link_ready,
          "the send is over: the link is ready");
    check(!session.preparing, "ready: no longer preparing");
    guest_session_link_ready(&session, timed_out + 1);
    check(!session.copy_when_ready, "ready: the copy was done (or refused) once");

    // The live link: its card again every GUEST_CARD_REFRESH_MS.
    uint64_t due = session.next_refresh_ms;
    check(!guest_session_wants_frame(&session, &g_access, due - 1), "live: not due yet");
    check(guest_session_update(&session, &g_access, "beacon.example.org", due - 1) == GuestSessionUpdate::idle,
          "live: nothing before the refresh");
    check(guest_session_wants_frame(&session, &g_access, due), "live: due, the frame is wanted");
    check(guest_session_update(&session, &g_access, "beacon.example.org", due) == GuestSessionUpdate::refreshed,
          "live: the card is sent again");
    check(session.next_refresh_ms == due + GUEST_CARD_REFRESH_MS, "live: the next refresh is a period later");
    wait_card(&session);
    check(!guest_session_wants_frame(&session, &g_access, due + 1), "live: just sent, not due");

    // A new link keeps the game it started with, and prepares again.
    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/other.so", "/games/other.bin", nullptr, true,
                                  due + 2),
          "REFRESH LINK makes a new link");
    check(session.core_path == "/cores/a.so" && session.content_path == "/games/x.bin",
          "a live session keeps the game it started with");
    check(session.preparing && !session.prepare_sent && session.prepare_started_ms == due + 2, "it prepares again");

    guest_session_end(&session, &g_access);
    guest_card_finish(&session.card);
    check(!session.live && !session.preparing && !session.prepare_sent && !session.copy_when_ready, "end: cleared");
    check(session.link_text[0] == '\0', "end: no link text");
    check(!g_access.guest_open, "end: the NetAccess's link is closed");
    check(!guest_session_wants_frame(&session, &g_access, due + 3), "ended: no frame wanted");
}

// MODE (EXPERIMENTAL FEATURES > NETPLAY): LINK offered only with NETPLAY on
// and a core that gave netpacket; a LINK room on the NetAccess; a mode
// changed with a link live asks for a new link.
static void test_mode()
{
    const GuestSessionOffer offer = guest_session_offered(true, true, true, true);
    const GuestSessionOffer nothing = guest_session_offered(false, true, true, true);
    check(offer.link && offer.rollback && offer.link_cable, "LINK, ROLLBACK and LINK CABLE offered: NETPLAY on, the core can");
    check(!nothing.link && !nothing.rollback && !nothing.link_cable, "NETPLAY off: STREAM only");
    check(!guest_session_offered(true, true, true, false).link_cable, "a core without our link cable: no LINK CABLE");
    check(!guest_session_offered(true, false, true, true).link, "a core without netpacket: no LINK");
    check(!guest_session_offered(true, true, false, true).rollback, "a core without states to send: no ROLLBACK");

    GuestSession session;
    check(guest_session_mode_now(&session, &offer) == GuestSessionMode::stream, "STREAM by default");
    check(!guest_session_set_mode(&session, GuestSessionMode::link, &nothing) && session.mode == GuestSessionMode::stream,
          "LINK not offered: it can't be chosen");
    check(!guest_session_set_mode(&session, GuestSessionMode::link, &offer) && session.mode == GuestSessionMode::link,
          "LINK chosen with no link: kept for CREATE LINK, nothing to remake");
    check(guest_session_mode_now(&session, &offer) == GuestSessionMode::link, "CREATE LINK opens LINK");
    check(guest_session_mode_now(&session, &nothing) == GuestSessionMode::stream,
          "LINK chosen, then not offered (another core): CREATE LINK opens STREAM");

    g_access = NetAccess();
    NetGuestNetplayRoom room;
    check(net_guest_core_set(&room.core, "melonDS DS", "1.4.0", "a1b2"), "the room's core");
    session.players = 1;
    session.spectators = 2;
    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/m.so", "/games/d.nds", &room, true, NOW),
          "a LINK room is made");
    check(session.live && session.netplay, "the session is a LINK room");
    check(std::strncmp(session.link_text, "https://", 8) == 0 && std::strstr(session.link_text, "&m=link&c=m") != nullptr,
          "a LINK room's link is the beacon's page, with its mode and core");
    check(guest_session_core_id("/cores/lotusgba_libretro.so") == "lotusgba" &&
              guest_session_core_id("C:\\cores\\MelonDSDS_libretro.dll") == "melondsds" &&
              guest_session_core_id("snes9x.so") == "snes9x",
          "a core's name in links");
    check(g_access.guest_open && g_access.netplay && g_access.netplay_room.seats == NET_GUEST_NETPLAY_SEATS &&
              std::strcmp(g_access.netplay_room.core.library_name, "melonDS DS") == 0,
          "the NetAccess has the room with our core and its seats");
    check(g_access.guest_players == NET_GUEST_NETPLAY_SEATS && g_access.guest_spectators == 0,
          "a room's seats, whatever PLAYERS and SPECTATORS say");
    check(session.players == 1 && session.spectators == 2, "PLAYERS and SPECTATORS are kept for STREAM");
    check(!guest_session_set_mode(&session, GuestSessionMode::link, &offer), "LINK again on a LINK room: nothing");
    check(!guest_session_netplay_lost(&session, true), "NETPLAY on: the room stays");
    check(guest_session_netplay_lost(&session, false), "NETPLAY off: the room must end");
    check(guest_session_set_mode(&session, GuestSessionMode::stream, &offer) && session.mode == GuestSessionMode::stream,
          "STREAM with a LINK room live: a new link is due");
    guest_session_end(&session, &g_access);
    guest_card_finish(&session.card);
    check(!session.netplay && !g_access.netplay && !g_access.guest_open, "end: the room is gone with the link");
    check(!guest_session_netplay_lost(&session, false), "no link: nothing lost");
    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/m.so", "/games/d.nds", nullptr, true,
                                  NOW + 1),
          "then a STREAM link");
    check(!session.netplay && !g_access.netplay && g_access.guest_players == 1, "STREAM: PLAYERS again, no room");
    check(guest_session_set_mode(&session, GuestSessionMode::link, &offer), "LINK with a STREAM link live: a new link is due");
    guest_session_end(&session, &g_access);
    guest_card_finish(&session.card);

    room.mode = NetGuestNetplayMode::rollback;
    room.seats = GUEST_SESSION_ROLLBACK_SEATS;
    net_guest_game_set(&room.game, 0x12345678, 4096, "Tetris");
    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/m.so", "/games/d.nds", &room, true, NOW + 2),
          "a ROLLBACK room is made");
    check(session.netplay && session.live_mode == GuestSessionMode::rollback && g_access.guest_players == 1 &&
              g_access.netplay_room.mode == NetGuestNetplayMode::rollback && g_access.netplay_room.game.crc == 0x12345678,
          "the NetAccess has its mode, its seat and its game");
    check(std::strstr(session.link_text, "&m=rollback&c=m") != nullptr, "its link says the mode");
    check(guest_session_set_mode(&session, GuestSessionMode::link, &offer), "LINK with a ROLLBACK room live: a new link is due");
    guest_session_end(&session, &g_access);
    guest_card_finish(&session.card);
    check(session.live_mode == GuestSessionMode::stream, "end: no mode is live");

    room.mode = guest_session_wire_mode(GuestSessionMode::link_cable);
    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/m.so", "/games/d.nds", &room, true, NOW + 3),
          "a LINK CABLE room is made");
    check(session.netplay && session.live_mode == GuestSessionMode::link_cable && g_access.guest_players == 1 &&
              g_access.netplay_room.mode == NetGuestNetplayMode::link_cable &&
              std::strstr(session.link_text, "&m=cable&c=m") != nullptr,
          "...with its mode, its seat and its link");
    BeaconRoomInfo info;
    guest_session_public_info(&session, &room, "", "", &info);
    check(info.mode == BeaconRoomMode::LINK_CABLE && std::strcmp(info.game_id, "crc32:12345678-4096") == 0,
          "the beacon's list gets its mode and the host's game");
    guest_session_end(&session, &g_access);
    guest_card_finish(&session.card);
}

static void test_end()
{
    g_access = NetAccess();
    GuestSession session;
    session.live = true;
    session.preparing = true;
    session.prepare_sent = true;
    session.copy_when_ready = true;
    std::snprintf(session.link_text, sizeof(session.link_text), "%s", "https://beacon/j/abc");
    session.told[1] = true;
    session.told[3] = true;
    session.players = 4;
    guest_session_end(&session, nullptr);   // the network is stopped
    check(!session.live && !session.preparing && !session.prepare_sent && !session.copy_when_ready, "end with no network: flags cleared");
    check(session.link_text[0] == '\0', "end with no network: no link text");
    check(!session.told[1] && !session.told[3], "end: every guest is to be told again");
    check(session.players == 4 && session.spectators == 0, "end keeps PLAYERS and SPECTATORS for the next link");
}

static void test_seats_without_link()
{
    g_access = NetAccess();
    g_access.guest_players = 7;
    g_access.guest_spectators = 1;
    GuestSession session;
    guest_session_set_seats(&session, &g_access, 3, 2);
    check(session.players == 3 && session.spectators == 2, "PLAYERS and SPECTATORS before the link are kept");
    check(g_access.guest_players == 7 && g_access.guest_spectators == 1, "before the link: the NetAccess is not touched");
    guest_session_set_seats(&session, nullptr, 6, 5);
    check(session.players == 6 && session.spectators == 2, "eight seats at most: spectators give way");
    guest_session_set_seats(&session, nullptr, 0, 0);
    check(session.players == 1 && session.spectators == 0, "at least one seat: a player");
    guest_session_set_seats(&session, nullptr, 0, 3);
    check(session.players == 0 && session.spectators == 3, "spectators only is fine");

    session.live = true;
    guest_session_set_seats(&session, &g_access, 2, 1);
    check(g_access.guest_players == 2 && g_access.guest_spectators == 1, "with a link they apply at once");

    uint8_t key[NET_KEY_SIZE] = {};
    guest_session_kick(&g_access, 0, key);   // nobody there: nothing happens
    guest_session_kick(nullptr, 0, key);     // no network: nothing happens
}

// The banned keys (NetAccess::guest_banned, NET_KEY_SIZE each) hold `key`.
static bool banned(const NetAccess* access, const uint8_t* key)
{
    for (size_t at = 0; at + NET_KEY_SIZE <= access->guest_banned.size(); at += NET_KEY_SIZE)
    {
        if (std::memcmp(&access->guest_banned[at], key, NET_KEY_SIZE) == 0)
        {
            return true;
        }
    }
    return false;
}

// A guest in peer slot `peer` with a key filled with `fill`, as if it had
// joined (the NetAccess was never started: the bye and the close go nowhere).
static void put_guest(NetAccess* access, uint32_t peer, uint8_t fill)
{
    access->peers[peer].state = NetAccessPeerState::guest;
    access->peers[peer].guest_leaving = false;
    std::memset(access->peers[peer].key, fill, NET_KEY_SIZE);
}

static void test_kick_and_ban()
{
    g_access = NetAccess();
    uint8_t first[NET_KEY_SIZE];
    uint8_t second[NET_KEY_SIZE];
    std::memset(first, 0x11, sizeof(first));
    std::memset(second, 0x22, sizeof(second));
    put_guest(&g_access, 1, 0x11);
    put_guest(&g_access, 2, 0x22);

    // The window's key is not the one in that slot now (another guest took
    // it while the lock was let go): nothing happens.
    guest_session_ban(&g_access, 1, second);
    check(net_access_guest(&g_access, 1) != nullptr, "ban with another key: the guest stays");
    check(g_access.guest_banned.empty(), "ban with another key: nobody banned");
    guest_session_kick(&g_access, 2, first);
    check(net_access_guest(&g_access, 2) != nullptr, "kick with another key: the guest stays");

    // BAN: out, and its key refused for the rest of the session.
    guest_session_ban(&g_access, 1, first);
    check(net_access_guest(&g_access, 1) == nullptr, "ban: the guest is on its way out");
    check(banned(&g_access, first), "ban: its key is kept refused");
    check(net_access_guest(&g_access, 2) != nullptr, "ban: the other guest stays");
    guest_session_ban(&g_access, 1, first);   // already leaving: nothing more
    check(g_access.guest_banned.size() == NET_KEY_SIZE, "ban: one key listed once");

    // KICK: out, but it may come back with the link.
    guest_session_kick(&g_access, 2, second);
    check(net_access_guest(&g_access, 2) == nullptr, "kick: the guest is on its way out");
    check(!banned(&g_access, second), "kick: its key is not refused");

    // No network: nothing (and nothing crashes).
    put_guest(&g_access, 3, 0x33);
    uint8_t third[NET_KEY_SIZE];
    std::memset(third, 0x33, sizeof(third));
    guest_session_ban(nullptr, 3, third);
    check(net_access_guest(&g_access, 3) != nullptr, "ban without network: nothing happens");
    guest_session_ban(&g_access, NET_MAX_PEERS, third);   // past the table: nothing happens
    check(!banned(&g_access, third), "ban past the peer table: nobody banned");
}

// A PRIVATE room without INTERNET DISCOVERY: the local network finds it, and
// it has no link until the beacon is on.
static void test_local_only()
{
    g_access = NetAccess();
    GuestSession session;
    NetGuestNetplayRoom room;
    net_guest_core_set(&room.core, "mGBA", "0.10.3", "a1b2");
    room.seats = 3;
    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/m.so", "/games/e.gba", &room, false, NOW),
          "local only: a room without the beacon");
    check(session.live && session.local_only && !session.preparing, "local only: there at once");
    check(!guest_session_wants_frame(&session, &g_access, NOW + GUEST_CARD_REFRESH_MS * 2) &&
              guest_session_update(&session, &g_access, "beacon.example.org", NOW + GUEST_CARD_REFRESH_MS * 2) == GuestSessionUpdate::idle,
          "local only: nothing is sent to the beacon");
    guest_session_go_online(&session, NOW + 10);
    check(!session.local_only && session.preparing && session.prepare_started_ms == NOW + 10, "local only: the beacon on, its link is prepared");
    guest_session_go_online(&session, NOW + 20);
    check(session.prepare_started_ms == NOW + 10, "... once");

    std::snprintf(session.title, sizeof(session.title), "%s", "Pokemon Emerald");
    net_guest_game_set(&room.game, 0x89abcdef, 1048576, "Pokemon Emerald");
    BeaconRoomInfo info;
    guest_session_public_info(&session, &room, "", "", &info);
    check(info.mode == BeaconRoomMode::LINK && std::strcmp(info.core_name, "mGBA") == 0 && std::strcmp(info.core_build, "a1b2") == 0 &&
              std::strcmp(info.title, "Pokemon Emerald") == 0 && std::strcmp(info.game_id, "crc32:89abcdef-1048576") == 0 &&
              std::strcmp(info.core_id, "m") == 0,
          "public: what the list says of the room");
    // A STREAM room: its core comes from the running game, and the beacon takes it as it is.
    session.core_path = "/cores/snes9x_libretro.so";
    guest_session_public_info(&session, nullptr, "Snes9x", "1.62.3", &info);
    info.player_seats = 2;
    uint8_t wire[BEACON_ROOM_INFO_SIZE];
    check(info.mode == BeaconRoomMode::STREAM && std::strcmp(info.core_name, "Snes9x") == 0 && std::strcmp(info.core_id, "snes9x") == 0 &&
              info.game_id[0] == '\0' && beacon_room_info_encode(&info, wire) && beacon_room_info_allowed(&info),
          "public: a STREAM room, as the beacon wants it");
    guest_session_end(&session, &g_access);
    check(!session.live && !session.local_only && !session.is_public, "end: all of it");
}

int main()
{
    test_title();
    test_beacon_host();
    test_same_game();
    test_preparing_and_refresh();
    test_mode();
    test_end();
    test_seats_without_link();
    test_kick_and_ban();
    test_local_only();
    return test_result("guest session");
}

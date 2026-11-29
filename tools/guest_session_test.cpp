// Checks REMOTE PLAY's guest-link session (guest_session.h) with no window and
// no network: the card's title, the beacon's host name, whether a game is the
// session's, the preparing time-out and the card's refresh timing (driven on a
// NetAccess that was never started, with no beacon: the card's upload fails at
// once, "no HTTP in this build"), ending the session, and GUESTS / ROLE /
// KICK with no link.
//
// Left out: guest_session_title's own fallbacks (never reached, see
// test_title), a guest actually joining (net_access_guest_ready true, guests
// told their port, KICK of a real guest) and a card that reaches a beacon:
// those need the network and a beacon.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "guest_session.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

constexpr uint64_t NOW = 10000;

static void check_title(const char* game, const char* core, const char* expected, const char* what)
{
    char title[NET_GUEST_MAX_TITLE + 1] = {};
    guest_session_title(game, core, title);
    if (std::strcmp(title, expected) != 0)
    {
        std::printf("FAIL %s: \"%s\" (expected \"%s\")\n", what, title, expected);
        g_failures++;
    }
}

static void check_host(const char* setting, const char* expected, const char* what)
{
    std::string host = guest_session_beacon_host(setting);
    if (host != expected)
    {
        std::printf("FAIL %s: \"%s\" (expected \"%s\")\n", what, host.c_str(), expected);
        g_failures++;
    }
}

static void test_title()
{
    check_title("Sonic The Hedgehog (USA) [!]", "Genesis Plus GX", "Sonic The Hedgehog", "groups in () and [] are dropped");
    // net_guest_title_clean itself gives "A game" to a name that is nothing but
    // groups or empty, so guest_session_title's own fallbacks (the groups'
    // words, the core's name, "piccolo") are never reached through it.
    check_title("[BIOS] (World)", "Genesis Plus GX", "A game", "a name that is all groups: the library's fallback");
    check_title("", "Genesis Plus GX", "A game", "an empty name: the library's fallback");
    check_title("", "", "A game", "no name and no core: the library's fallback");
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
    guest_session_title("Sonic (USA)", "core", session.title);
    check(std::strcmp(session.title, "Sonic") == 0, "the title for the link");
    session.seats = 3;
    session.level = static_cast<uint32_t>(NetGuestLevel::watch);
    check(!guest_session_wants_frame(&session, &g_access, NOW), "no link: no frame wanted");
    check(guest_session_update(&session, &g_access, "beacon.example.org", NOW) == GuestSessionUpdate::idle,
          "no link: nothing to do");

    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/a.so", "/games/x.bin", NOW),
          "a link is made");
    check(session.live && session.preparing && !session.prepare_sent, "the new link is preparing");
    check(session.prepare_started_ms == NOW, "preparing started now");
    check(session.core_path == "/cores/a.so" && session.content_path == "/games/x.bin", "the session belongs to the game");
    check(g_access.guest_open && g_access.guest_seats == 3 && g_access.guest_level == NetGuestLevel::watch,
          "the NetAccess has the link with the seats and the level");
    check(std::strstr(session.link_text, "beacon.example.org") != nullptr, "the link names the beacon");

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
    check(guest_session_make_link(&session, &g_access, "beacon.example.org", "/cores/other.so", "/games/other.bin", due + 2),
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
    session.seats = 4;
    guest_session_end(&session, nullptr);   // the network is stopped
    check(!session.live && !session.preparing && !session.prepare_sent && !session.copy_when_ready, "end with no network: flags cleared");
    check(session.link_text[0] == '\0', "end with no network: no link text");
    check(!session.told[1] && !session.told[3], "end: every guest is to be told again");
    check(session.seats == 4, "end keeps GUESTS for the next link");
}

static void test_guests_and_role_without_link()
{
    g_access = NetAccess();
    g_access.guest_seats = 7;
    g_access.guest_level = NetGuestLevel::play;
    GuestSession session;
    guest_session_set_seats(&session, &g_access, 3);
    check(session.seats == 3, "GUESTS before the link is kept");
    check(g_access.guest_seats == 7, "GUESTS before the link: the NetAccess is not touched");
    guest_session_set_level(&session, &g_access, static_cast<uint32_t>(NetGuestLevel::watch));
    check(session.level == static_cast<uint32_t>(NetGuestLevel::watch), "ROLE before the link is kept");
    check(g_access.guest_level == NetGuestLevel::play, "ROLE before the link: the NetAccess is not touched");
    guest_session_set_seats(&session, nullptr, 2);
    guest_session_set_level(&session, nullptr, static_cast<uint32_t>(NetGuestLevel::play));
    check(session.seats == 2 && session.level == static_cast<uint32_t>(NetGuestLevel::play), "no network: kept");

    session.live = true;
    guest_session_set_seats(&session, &g_access, 4);
    check(session.seats == 4 && g_access.guest_seats == 4, "GUESTS with a link applies at once");
    guest_session_set_level(&session, &g_access, static_cast<uint32_t>(NetGuestLevel::watch));
    check(g_access.guest_level == NetGuestLevel::watch, "ROLE with a link applies at once");

    uint8_t key[NET_KEY_SIZE] = {};
    guest_session_kick(&g_access, 0, key);   // nobody there: nothing happens
    guest_session_kick(nullptr, 0, key);     // no network: nothing happens
}

int main()
{
    test_title();
    test_beacon_host();
    test_same_game();
    test_preparing_and_refresh();
    test_end();
    test_guests_and_role_without_link();
    if (g_failures == 0)
    {
        std::printf("guest session: all checks passed\n");
        return 0;
    }
    std::printf("guest session: %d failure(s)\n", g_failures);
    return 1;
}

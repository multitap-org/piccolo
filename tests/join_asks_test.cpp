// Checks the host's card of a device that asks to join its netplay room, with
// no window and no network (join_asks.h): START held accepts the oldest ask
// once, a START already down isn't a hold, the bar counts down, and the game
// it comes with is said only when it is another one.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "join_asks.h"
#include "net_guest.h"
#include "test_check.h"

static JoinAsk make_ask(uint32_t peer, const char* name, double since)
{
    JoinAsk ask;
    ask.peer = peer;
    ask.key[0] = static_cast<uint8_t>(peer + 1);
    std::snprintf(ask.name, sizeof(ask.name), "%s", name);
    ask.since = since;
    return ask;
}

static void test_card()
{
    JoinAsks asks;
    JoinAsk accepted;
    check(join_asks_card(&asks) == nullptr && !join_asks_hold(&asks, true, true, 1000, &accepted), "card: none without asks");
    asks.asks.push_back(make_ask(3, "BRAVE OTTER", 10.0));
    asks.asks.push_back(make_ask(5, "CALM HERON", 12.0));
    check(join_asks_card(&asks)->peer == 3, "card: the oldest ask's");

    // START already down when the card shows: not a hold of it.
    check(!join_asks_hold(&asks, true, true, 1000, &accepted), "card: START down as it shows");
    check(!join_asks_hold(&asks, true, true, 1000 + INPUT_LONG_PRESS_MS + 10, &accepted), "card: ...isn't a hold");
    check(!join_asks_hold(&asks, true, false, 3000, &accepted), "card: let go");
    check(!join_asks_hold(&asks, true, true, 3010, &accepted) && join_asks_hold_fill(&asks, 3010 + INPUT_LONG_PRESS_MS / 2) > 0.4f,
          "card: held again, the ring fills");
    check(join_asks_hold(&asks, true, true, 3010 + INPUT_LONG_PRESS_MS, &accepted) && accepted.peer == 3 && accepted.key[0] == 4 &&
              std::strcmp(accepted.name, "BRAVE OTTER") == 0,
          "card: held long enough, the oldest ask is accepted");
    check(!join_asks_hold(&asks, true, true, 3020 + INPUT_LONG_PRESS_MS * 3, &accepted), "card: once per hold");

    // The next ask's card: the START still held isn't its hold.
    asks.asks.erase(asks.asks.begin());
    check(!join_asks_hold(&asks, true, true, 9000, &accepted) &&
              !join_asks_hold(&asks, true, true, 9000 + INPUT_LONG_PRESS_MS * 2, &accepted),
          "card: the next ask needs a hold of its own");

    // Not in GAME (a menu up): no card, no hold.
    check(!join_asks_hold(&asks, false, false, 20000, &accepted) && !join_asks_hold(&asks, false, true, 20010, &accepted) &&
              !join_asks_hold(&asks, false, true, 20010 + INPUT_LONG_PRESS_MS, &accepted),
          "card: none with a menu up");

    // The bar: what is left of the wait.
    const JoinAsk* card = join_asks_card(&asks);
    check(join_asks_bar(card, 12.0) == 1.0f && join_asks_seconds_left(card, 12.0) == 30, "bar: full as it asks");
    check(join_asks_bar(card, 12.0 + NET_ACCESS_ASK_SECONDS / 2.0) == 0.5f && join_asks_seconds_left(card, 12.5) == 30 &&
              join_asks_seconds_left(card, 13.0) == 29,
          "bar: half way, seconds rounded up");
    check(join_asks_bar(card, 100.0) == 0.0f && join_asks_seconds_left(card, 100.0) == 0, "bar: empty when it runs out");
}

static NetAccess g_access;   // never started: no network

static void test_other_game()
{
    g_access.netplay = true;
    net_guest_game_set(&g_access.netplay_room.game, 0x1111, 4096, "Pokemon Emerald");
    NetAccessPeer asking;
    check(join_asks_other_game(&g_access, &asking)[0] == '\0', "game: nothing said, nothing shown");
    net_guest_game_set(&asking.guest_game, 0, 0, "POKEMON EMERALD");
    check(join_asks_other_game(&g_access, &asking)[0] == '\0', "game: the same one by its title");
    net_guest_game_set(&asking.guest_game, 0x2222, 4096, "Pokemon Sapphire");
    check(std::strcmp(join_asks_other_game(&g_access, &asking), "Pokemon Sapphire") == 0, "game: another one is said");
}

int main()
{
    test_card();
    test_other_game();
    return test_result("join asks");
}

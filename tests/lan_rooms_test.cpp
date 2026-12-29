// Checks NETPLAY's LAN parts with no window and no network: JOIN A ROOM >
// LOCAL NETWORK's rows (lan_rooms.h: LINK rooms only, on a core installed
// here (not a mode newer than this build's), in the order they answered; the pick by address; a full room can't
// be asked) and the host's ask card (join_asks.h: START held accepts the
// oldest ask once, a START already down isn't a hold, the bar counts down).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "join_asks.h"
#include "lan_rooms.h"
#include "net_guest.h"
#include "net_host.h"   // net_init: Windows parses addresses only once its sockets are up
#include "test_check.h"

static void add_room(NetRoomList* list, const char* host, const char* core, uint8_t mode, uint8_t free,
                     uint16_t port)
{
    NetFoundRoom* found = &list->found[list->count++];
    found->room = NetDiscoveryRoom{};
    found->room.mode = mode;
    found->room.seats = 3;
    found->room.seats_free = free;
    found->room.round_trip_ms = 4;
    found->room.key_id[0] = static_cast<uint8_t>(port);
    std::snprintf(found->room.host_name, sizeof(found->room.host_name), "%s", host);
    std::snprintf(found->room.core_name, sizeof(found->room.core_name), "%s", core);
    std::snprintf(found->room.game, sizeof(found->room.game), "%s", "Pokemon Emerald");
    net_address_from_text("192.168.1.20", port, &found->address);
}

static void test_rows()
{
    NetRoomList list;
    const uint8_t link = static_cast<uint8_t>(NetGuestNetplayMode::link);
    add_room(&list, "LIVING ROOM", "mGBA", link, 2, 7001);
    const uint8_t rollback = static_cast<uint8_t>(NetGuestNetplayMode::rollback);
    add_room(&list, "KITCHEN", "mGBA", rollback + 1, 2, 7002);   // a mode newer than this build's
    add_room(&list, "STUDY", "Snes9x", link, 1, 7003);
    add_room(&list, "OFFICE", "mGBA", link, 0, 7004);
    std::vector<std::string> cores = {"mGBA", "Genesis Plus GX"};
    std::vector<LanRoomRow> rows;
    lan_rooms_rows(&list, &cores, &rows);
    check(rows.size() == 2 && std::strcmp(rows[0].host, "LIVING ROOM") == 0 && std::strcmp(rows[1].host, "OFFICE") == 0,
          "rows: LINK rooms on a core installed here, in the order they answered");
    check(std::strcmp(rows[0].core, "mGBA") == 0 && std::strcmp(rows[0].game, "Pokemon Emerald") == 0 &&
              rows[0].seats_free == 2 && rows[0].seats == 3 && rows[0].ping_ms == 4 && rows[0].key_id[0] == (7001 & 0xff) &&
              rows[0].address.port == 7001,
          "rows: a row says its host, game, core, seats, ping, key id and address");
    check(lan_rooms_may_ask(&rows[0]) && !lan_rooms_may_ask(&rows[1]), "rows: a full room can't be asked");
    NetAddress office = rows[1].address;
    check(lan_rooms_find(&rows, &office) == 1, "rows: the pick is found by its address");
    NetAddress gone;
    net_address_from_text("192.168.1.99", 7001, &gone);
    check(lan_rooms_find(&rows, &gone) == -1, "rows: a room that left isn't found");
    check(!rows[0].rollback, "rows: a LINK room says so");
    add_room(&list, "ATTIC", "mGBA", rollback, 1, 7005);
    lan_rooms_rows(&list, &cores, &rows);
    check(rows.size() == 3 && rows[2].rollback, "rows: a ROLLBACK room too, said so");
    std::vector<std::string> none;
    lan_rooms_rows(&list, &none, &rows);
    check(rows.empty(), "rows: no core installed, no rows");
}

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

int main()
{
    if (!net_init())
    {
        std::printf("FAIL net_init\n");
        return 1;
    }
    test_rows();
    test_card();
    net_shutdown();
    return test_result("lan rooms");
}

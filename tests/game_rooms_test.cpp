// Checks NETPLAY > GAME ROOMS's list with no window and no network
// (game_rooms.h): the local network's rooms and the beacon's as rows, STATUS
// from the cores installed here, FILTER, the pick found again, and the game's
// id on the public list.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game_rooms.h"
#include "net_host.h"   // net_init: Windows parses addresses only once its sockets are up
#include "test_check.h"

static void add_local(NetRoomList* list, const char* host, const char* core, const char* game, uint8_t mode, uint8_t free, uint16_t port)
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
    std::snprintf(found->room.core_version, sizeof(found->room.core_version), "%s", "1.0");
    std::snprintf(found->room.core_build, sizeof(found->room.core_build), "%s", "a1b2");
    std::snprintf(found->room.game, sizeof(found->room.game), "%s", game);
    net_address_from_text("192.168.1.20", port, &found->address);
}

static void add_public(NetPublicList* list, const char* host, BeaconRoomMode mode, uint8_t players_in, uint8_t meeting)
{
    BeaconRoomRecord* record = &list->rooms[list->count++];
    *record = BeaconRoomRecord{};
    std::memset(record->meeting.bytes, meeting, sizeof(record->meeting.bytes));
    std::snprintf(record->name, sizeof(record->name), "%s", host);
    std::snprintf(record->token, sizeof(record->token), "%s", "abcdefghijklmnopqrstuvwxyz");
    BeaconRoomInfo* info = &record->info;
    info->mode = mode;
    info->player_seats = 1;
    info->players_in = players_in;
    std::snprintf(info->title, sizeof(info->title), "%s", "Super Metroid");
    std::snprintf(info->core_name, sizeof(info->core_name), "%s", "Snes9x");
    std::snprintf(info->core_version, sizeof(info->core_version), "%s", "1.63");
    std::snprintf(info->game_id, sizeof(info->game_id), "%s", "crc32:0000abcd-4096");
}

static LinkJoinInstalled installed(const char* name, const char* version, const char* build)
{
    LinkJoinInstalled one;
    one.path = "/cores/one_libretro.so";
    one.library_name = name;
    one.version = version;
    one.build = build;
    return one;
}

static const uint8_t LINK = static_cast<uint8_t>(NetGuestNetplayMode::link);
static const uint8_t ROLLBACK = static_cast<uint8_t>(NetGuestNetplayMode::rollback);

static NetPublicList g_public;   // (too big for a thread's stack everywhere)

static void gather(std::vector<GameRoom>* rooms)
{
    NetRoomList local;
    add_local(&local, "LIVING ROOM", "mGBA", "Pokemon Emerald", LINK, 2, 7001);
    add_local(&local, "KITCHEN", "mGBA", "Pokemon Emerald", static_cast<uint8_t>(99), 2, 7002);
    add_local(&local, "OFFICE", "Gambatte", "Tetris", ROLLBACK, 0, 7004);
    g_public = NetPublicList{};
    add_public(&g_public, "LIVELY LYNX", BeaconRoomMode::ROLLBACK, 0, 1);
    add_public(&g_public, "SLEEPY BADGER", BeaconRoomMode::STREAM, 0, 2);
    add_public(&g_public, "CALM HERON", BeaconRoomMode::LINK, 1, 3);
    rooms->clear();
    game_rooms_add_local(&local, rooms);
    game_rooms_add_public(&g_public, nullptr, rooms);
}

static void test_rows()
{
    std::vector<GameRoom> rooms;
    gather(&rooms);
    check(rooms.size() == 4, "rows: not a mode newer than this build's, nor a STREAM room");
    check(rooms[0].place == GameRoomPlace::local && std::strcmp(rooms[0].host, "LIVING ROOM") == 0 &&
              std::strcmp(rooms[0].game.name, "Pokemon Emerald") == 0 && rooms[0].seats_free == 2 && rooms[0].seats == 3 &&
              rooms[0].address.port == 7001,
          "rows: a local room says its host, game, seats and where it listens");
    check(rooms[0].ping == NetPingResult::measured && rooms[0].ping_ms == 4, "rows: ...and its ping");
    check(rooms[2].place == GameRoomPlace::beacon && std::strcmp(rooms[2].host, "LIVELY LYNX") == 0 &&
              rooms[2].mode == NetGuestNetplayMode::rollback && rooms[2].game.crc == 0xabcd && rooms[2].game.size == 4096,
          "rows: a public room, with the game its id says");
    check(rooms[2].ping == NetPingResult::unknown, "rows: a public room's ping isn't known before it is measured");
    check(game_room_open(&rooms[2]) && !game_room_open(&rooms[3]) && !game_room_open(&rooms[1]), "rows: a full room isn't open");
    check(game_rooms_find(&rooms, &rooms[3]) == 3 && game_rooms_find(&rooms, &rooms[1]) == 1, "rows: the pick is found again");
    check(game_room_row_id(&rooms[0]) != game_room_row_id(&rooms[1]) && game_room_row_id(&rooms[2]) != game_room_row_id(&rooms[3]),
          "rows: each its own id");
    GameRoom gone = rooms[2];
    std::memset(gone.meeting.bytes, 9, sizeof(gone.meeting.bytes));
    check(game_rooms_find(&rooms, &gone) == -1, "rows: a room that was closed isn't");
}

static void test_link_cable()
{
    NetRoomList local;
    add_local(&local, "LIVING ROOM", "mGBA", "Pokemon Ruby", static_cast<uint8_t>(NetGuestNetplayMode::link_cable), 1, 7001);
    g_public = NetPublicList{};
    add_public(&g_public, "LIVELY LYNX", BeaconRoomMode::LINK_CABLE, 0, 1);
    std::vector<GameRoom> rooms;
    game_rooms_add_local(&local, &rooms);
    game_rooms_add_public(&g_public, nullptr, &rooms);
    check(rooms.size() == 2 && rooms[0].mode == NetGuestNetplayMode::link_cable && rooms[1].mode == NetGuestNetplayMode::link_cable,
          "link cable: listed from both lists");
    GameRoomFilter filter;
    filter.game = "Pokemon Emerald";
    filter.links_core = "mGBA";
    check(game_rooms_pass(&filter, &rooms[0]), "link cable: a room on the running game's core shows, whatever its host plays");
}

static void test_status()
{
    std::vector<GameRoom> rooms;
    gather(&rooms);
    std::vector<LinkJoinInstalled> cores = {installed("mGBA", "1.0", "a1b2"), installed("Snes9x", "1.62", "")};
    game_rooms_check(&rooms, &cores);
    check(rooms[0].status == GameRoomStatus::ready, "status: the same build");
    check(rooms[1].status == GameRoomStatus::core_missing, "status: no such core here");
    check(rooms[2].status == GameRoomStatus::core_outdated, "status: another version");
    cores[1].version = "1.63";
    game_rooms_check(&rooms, &cores);
    check(rooms[2].status == GameRoomStatus::ready, "status: the same version, the build not known: it can be tried");
}

static uint32_t passing(const std::vector<GameRoom>* rooms, const GameRoomFilter* filter)
{
    uint32_t count = 0;
    for (size_t i = 0; i < rooms->size(); i++)
    {
        count += game_rooms_pass(filter, &(*rooms)[i]) ? 1u : 0u;
    }
    return count;
}

static void test_filter()
{
    std::vector<GameRoom> rooms;
    gather(&rooms);
    GameRoomFilter filter;
    check(!game_rooms_filter_set(&filter) && passing(&rooms, &filter) == 4, "filter: empty, every room");
    filter.game = "pokemon emerald ";
    check(game_rooms_filter_set(&filter) && passing(&rooms, &filter) == 1, "filter: a game, in either case");
    check(game_rooms_filter_set(&filter), "filter: set");
    filter.game = "Pokemon Sapphire";
    check(passing(&rooms, &filter) == 0, "filter: another game");
    filter.links_core = "mGBA";
    check(passing(&rooms, &filter) == 1, "filter: ...with the PASSTHROUGH rooms on the running game's core");
    filter = GameRoomFilter{};
    filter.core = "Snes9x";
    check(passing(&rooms, &filter) == 2, "filter: a core");
    filter.by_mode = true;
    filter.mode = NetGuestNetplayMode::rollback;
    check(passing(&rooms, &filter) == 1, "filter: a core and a mode");
    filter = GameRoomFilter{};
    filter.ping_ms = 50;
    check(passing(&rooms, &filter) == 2, "filter: a ping, and the ones not known don't pass");
    rooms[2].ping = NetPingResult::measuring;
    rooms[3].ping = NetPingResult::measuring;
    check(passing(&rooms, &filter) == 4, "filter: a ping, and one being measured passes");
    rooms[2].ping = NetPingResult::measured;
    rooms[2].ping_ms = 80;
    check(passing(&rooms, &filter) == 3, "filter: a ping too long");

    std::vector<std::string> titles;
    game_rooms_titles(&rooms, "Advance Wars", &titles);
    check(titles.size() == 4 && titles[0] == "Advance Wars" && titles[3] == "Tetris", "filter: the titles once each, with the running game");
    std::vector<std::string> cores;
    game_rooms_cores(&rooms, "", &cores);
    check(cores.size() == 3 && cores[0] == "Gambatte", "filter: the cores once each");
}

static void test_game_id()
{
    NetGuestGame game;
    char text[64] = {};
    game_rooms_write_game_id(&game, text, sizeof(text));
    check(text[0] == '\0', "id: none for a game not known");
    net_guest_game_set(&game, 0x89abcdef, 1048576, "Tetris");
    game_rooms_write_game_id(&game, text, sizeof(text));
    uint32_t crc = 0;
    uint64_t size = 0;
    check(std::strcmp(text, "crc32:89abcdef-1048576") == 0 && game_rooms_read_game_id(text, &crc, &size) && crc == 0x89abcdef &&
              size == 1048576,
          "id: written and read back");
    check(!game_rooms_read_game_id("crc32:xyz", &crc, &size) && !game_rooms_read_game_id("", &crc, &size), "id: anything else isn't one");
    NetGuestGame other;
    net_guest_game_set(&other, 0, 0, "TETRIS");
    check(game_rooms_same_game(&game, &other), "game: by its title when one side says no more");
    net_guest_game_set(&other, 1, 1048576, "Tetris");
    check(!game_rooms_same_game(&game, &other), "game: by its content when both do");
}

int main()
{
    if (!net_init())
    {
        std::printf("FAIL net_init\n");
        return 1;
    }
    test_rows();
    test_link_cable();
    test_status();
    test_filter();
    test_game_id();
    net_shutdown();
    return test_result("game rooms");
}

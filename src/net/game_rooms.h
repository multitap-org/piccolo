#pragma once

// NETPLAY > GAME ROOMS's list, with no GUI (Andrés, 2026-12-29; the mockup
// docs/mockups/netplay-flow, 1A to 1D): the rooms on the local network
// (net_room_list.h) and the public ones the beacon lists (net_public_list.h)
// as one kind of row, what this device is missing for each (STATUS), and the
// FILTER. The app gathers the two lists (app_netplay.cpp); the window draws the
// rows.
//
// Every room is listed, whether its core is installed or not: STATUS says what
// is missing and JOINING gets it. Two kinds aren't: STREAM rooms (piccoletto
// joins those) and modes newer than this build's.

#include <cstdint>
#include <string>
#include <vector>

#include "beacon_wire.h"
#include "link_join.h"
#include "net_guest.h"
#include "net_ping.h"
#include "net_public_list.h"
#include "net_room_list.h"

enum class GameRoomPlace
{
    local,       // LOCAL GAME ROOMS: its host answered on the network this device is on
    beacon,      // PUBLIC GAME ROOMS
};

enum class GameRoomStatus
{
    ready,          // its core is here, the same build (or one that can't be told apart)
    core_missing,
    core_outdated,  // another version or build: one of the two devices needs an update
};

struct GameRoom
{
    GameRoomPlace place = GameRoomPlace::local;
    // Local: where its host listens, and the start of the host's key.
    NetAddress address;
    uint8_t    key_id[NET_DISCOVERY_KEY_ID_SIZE] = {};
    // Public: its meeting id, its token and the host it must be.
    BeaconId   meeting = {};
    char       token[NET_GUEST_TOKEN_SIZE + 1] = {};
    uint8_t    host_check[NET_GUEST_HOST_CHECK_SIZE] = {};

    char                host[NET_GUEST_MAX_NAME + 1] = {};
    NetGuestNetplayMode mode = NetGuestNetplayMode::link;
    NetGuestCore        core;
    NetGuestGame        game;
    uint8_t             seats_free = 0;
    uint8_t             seats = 0;
    NetPingResult       ping = NetPingResult::unknown;
    uint32_t            ping_ms = 0;              // while `ping` is measured
    GameRoomStatus      status = GameRoomStatus::core_missing;
};

// FILTER. Empty texts and 0 let everything through.
struct GameRoomFilter
{
    std::string game;               // a game's title, as the rooms say it
    // With `game`: PASSTHROUGH and LINK CABLE rooms on this core pass whatever their game is,
    // theirs may link with it (their host sees the game and decides). ""
    // when `game` isn't the one that runs here.
    std::string links_core;
    std::string core;               // a core's library_name
    bool        by_mode = false;    // only `mode`
    NetGuestNetplayMode mode = NetGuestNetplayMode::link;
    uint32_t    ping_ms = 0;        // less than this
};

// PING's choices, ANY first.
constexpr uint32_t GAME_ROOM_PINGS = 4;
constexpr uint32_t GAME_ROOM_PING_MS[GAME_ROOM_PINGS] = {0, 50, 100, 150};

// Adds the rooms of each list to `rooms`, in its order. `pings` may be nullptr (none measured).
void game_rooms_add_local(const NetRoomList* list, std::vector<GameRoom>* rooms);
void game_rooms_add_public(const NetPublicList* list, const NetPings* pings, std::vector<GameRoom>* rooms);
// STATUS of every row, from the cores installed here.
void game_rooms_check(std::vector<GameRoom>* rooms, const std::vector<LinkJoinInstalled>* installed);

// The same room in another list: by where its host listens, or by its meeting id.
bool game_room_same(const GameRoom* a, const GameRoom* b);
// `room`'s row in `rooms`, or -1: it was closed.
int32_t game_rooms_find(const std::vector<GameRoom>* rooms, const GameRoom* room);
// JOIN ROOM takes it: a seat is free.
bool game_room_open(const GameRoom* room);
// Its row's id in a list: the same while the room is open, wherever the row moves.
uint32_t game_room_row_id(const GameRoom* room);

// Two titles name the same game: letters of either case, spaces around them aside.
bool game_rooms_same_title(const char* a, const char* b);
// The same game as far as both sides say: by content when both know theirs, else by title.
bool game_rooms_same_game(const NetGuestGame* a, const NetGuestGame* b);

// FILTER lets it through. A ping still being measured does; no answer doesn't
// while PING asks for one.
bool game_rooms_pass(const GameRoomFilter* filter, const GameRoom* room);
bool game_rooms_filter_set(const GameRoomFilter* filter);
// What GAME and CORE offer: every title (every core) in `rooms`, once, in
// alphabetical order. `also` is offered whether a room has it or not (the
// running game, the one chosen): nullptr or "" for none.
void game_rooms_titles(const std::vector<GameRoom>* rooms, const char* also, std::vector<std::string>* out);
void game_rooms_cores(const std::vector<GameRoom>* rooms, const char* also, std::vector<std::string>* out);

// "crc32:89abcdef-1048576", how the public list says which game it is
// (BeaconRoomInfo::game_id). The writer gives "" for a game not known.
void game_rooms_write_game_id(const NetGuestGame* game, char* out, size_t capacity);
bool game_rooms_read_game_id(const char* text, uint32_t* crc, uint64_t* size);

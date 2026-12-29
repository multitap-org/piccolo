// NETPLAY > GAME ROOMS's list, without GUI (game_rooms.h).

#include "game_rooms.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>

// --- The two lists as rows --------------------------------------------------

static bool known_mode(uint8_t mode, NetGuestNetplayMode* out)
{
    if (mode == static_cast<uint8_t>(NetGuestNetplayMode::link))
    {
        *out = NetGuestNetplayMode::link;
        return true;
    }
    if (mode == static_cast<uint8_t>(NetGuestNetplayMode::rollback))
    {
        *out = NetGuestNetplayMode::rollback;
        return true;
    }
    return false;
}

void game_rooms_add_local(const NetRoomList* list, std::vector<GameRoom>* rooms)
{
    for (uint32_t i = 0; i < list->count; i++)
    {
        const NetFoundRoom* found = &list->found[i];
        GameRoom room;
        room.place = GameRoomPlace::local;
        if (!known_mode(found->room.mode, &room.mode) ||
            !net_guest_core_set(&room.core, found->room.core_name, found->room.core_version, found->room.core_build))
        {
            continue;
        }
        room.address = found->address;
        std::memcpy(room.key_id, found->room.key_id, sizeof(room.key_id));
        std::snprintf(room.host, sizeof(room.host), "%.*s", static_cast<int>(sizeof(room.host) - 1), found->room.host_name);
        net_guest_game_set(&room.game, found->room.game_crc, found->room.game_size, found->room.game);
        room.seats_free = found->room.seats_free;
        room.seats = found->room.seats;
        room.ping = NetPingResult::measured;
        room.ping_ms = found->room.round_trip_ms;
        rooms->push_back(room);
    }
}

// The beacon numbers its modes on its own (beacon_wire.h).
static bool public_mode(BeaconRoomMode mode, NetGuestNetplayMode* out)
{
    switch (mode)
    {
    case BeaconRoomMode::LINK:
        *out = NetGuestNetplayMode::link;
        return true;
    case BeaconRoomMode::ROLLBACK:
        *out = NetGuestNetplayMode::rollback;
        return true;
    case BeaconRoomMode::STREAM:
        break;
    }
    return false;
}

void game_rooms_add_public(const NetPublicList* list, const NetPings* pings, std::vector<GameRoom>* rooms)
{
    for (uint32_t i = 0; i < list->count; i++)
    {
        const BeaconRoomRecord* record = &list->rooms[i];
        const BeaconRoomInfo* info = &record->info;
        GameRoom room;
        room.place = GameRoomPlace::beacon;
        if (!public_mode(info->mode, &room.mode) ||
            !net_guest_core_set(&room.core, info->core_name, info->core_version, info->core_build))
        {
            continue;
        }
        room.meeting = record->meeting;
        std::snprintf(room.token, sizeof(room.token), "%s", record->token);
        std::memcpy(room.host_check, info->host_check, sizeof(room.host_check));
        std::snprintf(room.host, sizeof(room.host), "%s", record->name);
        uint32_t crc = 0;
        uint64_t size = 0;
        game_rooms_read_game_id(info->game_id, &crc, &size);   // (0, 0 when it says none we read)
        net_guest_game_set(&room.game, crc, size, info->title);
        room.seats = info->player_seats;
        room.seats_free = info->player_seats > info->players_in
                              ? static_cast<uint8_t>(info->player_seats - info->players_in) : static_cast<uint8_t>(0);
        if (pings != nullptr)
        {
            room.ping = net_pings_result(pings, &record->meeting, &room.ping_ms);
        }
        rooms->push_back(room);
    }
}

void game_rooms_check(std::vector<GameRoom>* rooms, const std::vector<LinkJoinInstalled>* installed)
{
    for (size_t i = 0; i < rooms->size(); i++)
    {
        GameRoom* room = &(*rooms)[i];
        int32_t index = -1;
        LinkJoinCore core = link_join_check(&room->core, installed->data(), installed->size(), &index);
        room->status = GameRoomStatus::core_outdated;
        if (link_join_core_usable(core))
        {
            room->status = GameRoomStatus::ready;
        }
        else if (core == LinkJoinCore::missing)
        {
            room->status = GameRoomStatus::core_missing;
        }
    }
}

// --- One room ---------------------------------------------------------------

bool game_room_same(const GameRoom* a, const GameRoom* b)
{
    if (a->place != b->place)
    {
        return false;
    }
    if (a->place == GameRoomPlace::local)
    {
        return net_address_equal(a->address, b->address) && std::memcmp(a->key_id, b->key_id, sizeof(a->key_id)) == 0;
    }
    return std::memcmp(&a->meeting, &b->meeting, sizeof(a->meeting)) == 0;
}

int32_t game_rooms_find(const std::vector<GameRoom>* rooms, const GameRoom* room)
{
    for (size_t i = 0; i < rooms->size(); i++)
    {
        if (game_room_same(&(*rooms)[i], room))
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

bool game_room_open(const GameRoom* room)
{
    return room->seats_free > 0;
}

uint32_t game_room_row_id(const GameRoom* room)
{
    uint32_t id = 0;
    if (room->place == GameRoomPlace::beacon)
    {
        std::memcpy(&id, room->meeting.bytes, sizeof(id));
        return id;
    }
    std::memcpy(&id, room->key_id, sizeof(id));
    return id * 31u + room->address.port;   // (a device may run two)
}

// --- The same game ----------------------------------------------------------

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

static size_t trimmed(const char** text)
{
    while (**text == ' ')
    {
        (*text)++;
    }
    size_t length = std::strlen(*text);
    while (length > 0 && (*text)[length - 1] == ' ')
    {
        length--;
    }
    return length;
}

bool game_rooms_same_title(const char* a, const char* b)
{
    size_t a_length = trimmed(&a);
    size_t b_length = trimmed(&b);
    if (a_length != b_length)
    {
        return false;
    }
    for (size_t i = 0; i < a_length; i++)
    {
        if (lower(a[i]) != lower(b[i]))
        {
            return false;
        }
    }
    return true;
}

bool game_rooms_same_game(const NetGuestGame* a, const NetGuestGame* b)
{
    if (a->size > 0 && b->size > 0)
    {
        return net_guest_game_same(a, b);
    }
    return game_rooms_same_title(a->name, b->name);
}

// --- FILTER -----------------------------------------------------------------

bool game_rooms_pass(const GameRoomFilter* filter, const GameRoom* room)
{
    bool may_link = !filter->links_core.empty() && room->mode == NetGuestNetplayMode::link && filter->links_core == room->core.library_name;
    if (!filter->game.empty() && !may_link && !game_rooms_same_title(filter->game.c_str(), room->game.name))
    {
        return false;
    }
    if (!filter->core.empty() && filter->core != room->core.library_name)
    {
        return false;
    }
    if (filter->by_mode && filter->mode != room->mode)
    {
        return false;
    }
    if (filter->ping_ms == 0 || room->ping == NetPingResult::measuring)
    {
        return true;
    }
    return room->ping == NetPingResult::measured && room->ping_ms < filter->ping_ms;
}

bool game_rooms_filter_set(const GameRoomFilter* filter)
{
    return !filter->game.empty() || !filter->core.empty() || filter->by_mode || filter->ping_ms > 0;
}

static bool title_before(const std::string& a, const std::string& b)
{
    size_t shared = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < shared; i++)
    {
        char x = lower(a[i]);
        char y = lower(b[i]);
        if (x != y)
        {
            return static_cast<unsigned char>(x) < static_cast<unsigned char>(y);
        }
    }
    return a.size() < b.size();
}

static void add_once(const char* text, std::vector<std::string>* out)
{
    if (text == nullptr || text[0] == '\0')
    {
        return;
    }
    for (size_t i = 0; i < out->size(); i++)
    {
        if (game_rooms_same_title((*out)[i].c_str(), text))
        {
            return;
        }
    }
    out->push_back(text);
}

void game_rooms_titles(const std::vector<GameRoom>* rooms, const char* also, std::vector<std::string>* out)
{
    out->clear();
    add_once(also, out);
    for (size_t i = 0; i < rooms->size(); i++)
    {
        add_once((*rooms)[i].game.name, out);
    }
    std::sort(out->begin(), out->end(), title_before);
}

void game_rooms_cores(const std::vector<GameRoom>* rooms, const char* also, std::vector<std::string>* out)
{
    out->clear();
    add_once(also, out);
    for (size_t i = 0; i < rooms->size(); i++)
    {
        add_once((*rooms)[i].core.library_name, out);
    }
    std::sort(out->begin(), out->end(), title_before);
}

// --- Which game exactly, on the public list ---------------------------------

void game_rooms_write_game_id(const NetGuestGame* game, char* out, size_t capacity)
{
    out[0] = '\0';
    if (game->size > 0)
    {
        std::snprintf(out, capacity, "crc32:%08" PRIx32 "-%" PRIu64, game->crc, game->size);
    }
}

// Digits of `base` up to the end of `text` or `stop`; false for none, too many, or anything else among them.
static bool read_digits(const char** text, char stop, uint64_t base, size_t most, uint64_t* out)
{
    uint64_t value = 0;
    size_t count = 0;
    for (; **text != stop && **text != '\0'; (*text)++)
    {
        char c = **text;
        uint64_t digit = 0;
        if (c >= '0' && c <= '9')
        {
            digit = static_cast<uint64_t>(c - '0');
        }
        else if (c >= 'a' && c <= 'f')
        {
            digit = static_cast<uint64_t>(c - 'a') + 10;
        }
        else
        {
            return false;
        }
        count++;
        if (digit >= base || count > most)
        {
            return false;
        }
        value = value * base + digit;
    }
    *out = value;
    return count > 0 && **text == stop;
}

bool game_rooms_read_game_id(const char* text, uint32_t* crc, uint64_t* size)
{
    *crc = 0;
    *size = 0;
    constexpr char PREFIX[] = "crc32:";
    constexpr size_t PREFIX_LENGTH = sizeof(PREFIX) - 1;
    if (std::strncmp(text, PREFIX, PREFIX_LENGTH) != 0)
    {
        return false;
    }
    const char* at = text + PREFIX_LENGTH;
    uint64_t read_crc = 0;
    uint64_t read_size = 0;
    if (!read_digits(&at, '-', 16, 8, &read_crc))
    {
        return false;
    }
    at++;   // the '-'
    if (!read_digits(&at, '\0', 10, 18, &read_size) || read_size == 0)
    {
        return false;
    }
    *crc = static_cast<uint32_t>(read_crc);
    *size = read_size;
    return true;
}

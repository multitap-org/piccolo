// NETPLAY > JOIN A ROOM > LOCAL NETWORK's list, without GUI (lan_rooms.h).

#include "lan_rooms.h"

#include <cstdio>
#include <cstring>

#include "host_log.h"
#include "net_guest.h"

bool lan_rooms_start(LanRoomScan* scan, const uint8_t* public_key)
{
    if (scan->running)
    {
        return true;
    }
    scan->list = NetRoomList{};
    if (!net_host_create_client(&scan->host))
    {
        host_log(LogLevel::warning, "Netplay: no socket to look for rooms on the local network");
        return false;
    }
    net_room_list_set_own_key(&scan->list, public_key);
    scan->running = true;
    host_log(LogLevel::info, "Netplay: looking for rooms on the local network");
    NetAddress networks[NET_ADDRESS_MAX_BROADCASTS];
    uint32_t count = net_address_broadcasts(NET_DISCOVERY_PORT, networks, NET_ADDRESS_MAX_BROADCASTS);
    for (uint32_t i = 0; i < count; i++)
    {
        char where[64];
        net_address_to_text(networks[i], where, sizeof(where));
        host_log(LogLevel::info, "Netplay: asking %s", where);
    }
    return true;
}

void lan_rooms_stop(LanRoomScan* scan)
{
    if (!scan->running)
    {
        return;
    }
    net_host_destroy(&scan->host);
    scan->running = false;
    scan->list = NetRoomList{};
}

void lan_rooms_update(LanRoomScan* scan, double now)
{
    if (scan->running)
    {
        net_room_list_update(&scan->list, &scan->host, now);
    }
}

void lan_rooms_refresh(LanRoomScan* scan)
{
    uint8_t own[NET_DISCOVERY_KEY_ID_SIZE];
    std::memcpy(own, scan->list.own_key_id, sizeof(own));
    bool own_known = scan->list.own_known;
    scan->list = NetRoomList{};
    std::memcpy(scan->list.own_key_id, own, sizeof(own));
    scan->list.own_known = own_known;
    net_room_list_ask_now(&scan->list);
}

static bool core_installed(const std::vector<std::string>* cores, const char* name)
{
    for (size_t i = 0; i < cores->size(); i++)
    {
        if ((*cores)[i] == name)
        {
            return true;
        }
    }
    return false;
}

void lan_rooms_rows(const NetRoomList* list, const std::vector<std::string>* cores, std::vector<LanRoomRow>* rows)
{
    rows->clear();
    for (uint32_t i = 0; i < list->count; i++)
    {
        const NetFoundRoom* found = &list->found[i];
        bool rollback = found->room.mode == static_cast<uint8_t>(NetGuestNetplayMode::rollback);
        if ((!rollback && found->room.mode != static_cast<uint8_t>(NetGuestNetplayMode::link)) ||
            !core_installed(cores, found->room.core_name))
        {
            continue;
        }
        LanRoomRow row;
        row.address = found->address;
        std::memcpy(row.key_id, found->room.key_id, sizeof(row.key_id));
        std::snprintf(row.host, sizeof(row.host), "%s", found->room.host_name);
        std::snprintf(row.game, sizeof(row.game), "%s", found->room.game);
        std::snprintf(row.core, sizeof(row.core), "%s", found->room.core_name);
        row.rollback = rollback;
        row.seats_free = found->room.seats_free;
        row.seats = found->room.seats;
        row.ping_ms = found->room.round_trip_ms;
        rows->push_back(row);
    }
}

int32_t lan_rooms_find(const std::vector<LanRoomRow>* rows, const NetAddress* address)
{
    for (size_t i = 0; i < rows->size(); i++)
    {
        if (net_address_equal((*rows)[i].address, *address))
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

bool lan_rooms_may_ask(const LanRoomRow* row)
{
    return row->seats_free > 0;
}

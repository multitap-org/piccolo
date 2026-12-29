// NETPLAY's rooms on the local network: the scan (lan_rooms.h).

#include "lan_rooms.h"

#include <cstring>

#include "host_log.h"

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

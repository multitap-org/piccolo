#pragma once

// NETPLAY > GAME ROOMS > LOCAL GAME ROOMS (Andrés, 2026-12-28), with no GUI:
// the netplay rooms open on the local network. The scan asks the LAN on a
// socket of its own (multitap-net's net_room_list.h: ROOMS, every
// NET_ROOM_LIST_ASK_SECONDS) while the list is on screen, and stops when it
// isn't (the app decides: app_netplay.cpp). game_rooms.h makes the rows.
//
// The browser has no LAN (PICCOLO_BROWSER): nothing is asked there.

#include <cstdint>

#include "net_host.h"
#include "net_room_list.h"

// The scan: its socket and what answered.
struct LanRoomScan
{
    bool        running = false;
    NetHost     host;
    NetRoomList list;
};

// Opens the scan's socket (net_init done: the app's net_prepare). This
// device's `public_key`: its own room is never listed. False (logged) if
// the socket can't be opened.
bool lan_rooms_start(LanRoomScan* scan, const uint8_t* public_key);
// What answered stays for the next start: a room not heard from is dropped by
// its age (net_room_list.h).
void lan_rooms_stop(LanRoomScan* scan);
// Once a loop while it runs (`now`: net_seconds()).
void lan_rooms_update(LanRoomScan* scan, double now);
// REFRESH: asks at once, and forgets the rooms that answered (those still
// open answer again).
void lan_rooms_refresh(LanRoomScan* scan);

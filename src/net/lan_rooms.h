#pragma once

// NETPLAY > JOIN A ROOM > LOCAL NETWORK (Andrés, 2026-12-28; the mockup
// docs/mockups/netplay, 3A), with no GUI: the netplay rooms open on the
// local network, as rows the window shows. The scan asks the LAN on a
// socket of its own (multitap-net's net_room_list.h: ROOMS, every
// NET_ROOM_LIST_ASK_SECONDS) while the list is on screen, and stops when
// it isn't (the app decides: app_join.cpp).
//
// A row is a room in LINK or ROLLBACK mode whose core (its library_name) is installed
// here, whatever this device runs now: JOIN's own check (link_join.h: the
// version, the build, PICK GAME) comes once the host accepts. A full room
// shows, greyed, with ASK TO JOIN off. Rows keep the order the rooms first
// answered; the pick is held by the host's address, not by row.
//
// The browser has no LAN (PICCOLO_BROWSER): the list isn't shown there.

#include <cstdint>
#include <string>
#include <vector>

#include "net_host.h"
#include "net_room_list.h"

struct LanRoomRow
{
    NetAddress address;                                  // where its host listens
    uint8_t    key_id[NET_DISCOVERY_KEY_ID_SIZE] = {};   // the host's (net_client_ask_room checks it)
    char       host[NET_DISCOVERY_ROOM_MAX_HOST + 1] = {};
    char       game[NET_DISCOVERY_ROOM_MAX_GAME + 1] = {};
    char       core[NET_DISCOVERY_ROOM_MAX_CORE + 1] = {};
    bool       rollback = false;                         // its MODE: ROLLBACK, else LINK
    uint8_t    seats_free = 0;
    uint8_t    seats = 0;
    uint32_t   ping_ms = 0;
};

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
void lan_rooms_stop(LanRoomScan* scan);
// Once a loop while it runs (`now`: net_seconds()).
void lan_rooms_update(LanRoomScan* scan, double now);
// REFRESH: asks at once, and forgets the rooms that answered (those still
// open answer again).
void lan_rooms_refresh(LanRoomScan* scan);

// The rows (pure): `list`'s rooms in a mode we know whose core is one of
// `cores` (installed library names), in the list's order.
void lan_rooms_rows(const NetRoomList* list, const std::vector<std::string>* cores, std::vector<LanRoomRow>* rows);
// The row whose host listens at `address`, or -1.
int32_t lan_rooms_find(const std::vector<LanRoomRow>* rows, const NetAddress* address);
// ASK TO JOIN takes it: a seat is free.
bool lan_rooms_may_ask(const LanRoomRow* row);

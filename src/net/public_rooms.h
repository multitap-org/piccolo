#pragma once

// NETPLAY > GAME ROOMS > PUBLIC GAME ROOMS: the beacon's list and the ping to
// each of its rooms, while the list is on screen (the app decides:
// app_netplay.cpp), with no GUI. multitap-net reads the list and measures
// (net_public_list.h, net_ping.h) but does no HTTP and needs its pings polled
// more often than once a frame, so this brings both:
//
// - the request, every NET_PUBLIC_LIST_SECONDS, on a thread of its own (a DNS
//   lookup or a slow server never holds a frame);
// - a thread that polls the pings about every millisecond, as the network's.
//
// Nothing is asked of the beacon while INTERNET DISCOVERY is off (`beacon` "").
// A browser has no list (it joins by a link), so nothing asks there.

#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "net_ping.h"
#include "net_public_list.h"

struct PublicRooms
{
    bool          running = false;
    std::string   beacon;                  // whose list it is
    NetPublicList list;
    double        next_ask = 0.0;          // net_seconds()
    double        last_ask = -1.0;
    std::string   folder;                  // where an answer is written before it is read

    // The request. The thread owns `answer` until `asking` says it's done.
    SDL_Thread*   request = nullptr;
    SDL_AtomicInt asking = {};             // PublicRoomsRequest
    std::string   request_beacon;          // whose list was asked for
    std::string   request_url;
    std::string   request_path;
    std::vector<uint8_t> answer;           // empty: it failed

    // The pings. Between the two, `pings` is touched only with `ping_lock` held.
    NetPings*     pings = nullptr;
    SDL_Mutex*    ping_lock = nullptr;
    SDL_Thread*   ping_thread = nullptr;
    SDL_AtomicInt ping_stop = {};
};

// Starts with the list of `beacon` (its host name). `public_key`: this
// device's (its own rooms aren't listed), `folder`: an existing one to write in
// (the cache). Where there is HTTP the app has started net_http.
void public_rooms_start(PublicRooms* rooms, const char* beacon, const uint8_t* public_key, const char* folder);
// Never waits: a request under way ends on its own, and its answer is used if
// the list is on screen again by then. The list itself is kept a while, so
// it's there when JOINING is cancelled.
void public_rooms_stop(PublicRooms* rooms);
// Quitting: stopped, and the request waited for (at most its own time limit).
void public_rooms_shutdown(PublicRooms* rooms);
// Once a loop while it runs (`now`: net_seconds()). True when a new list came.
bool public_rooms_update(PublicRooms* rooms, double now);
// REFRESH: asks as soon as the beacon's pace allows.
void public_rooms_refresh(PublicRooms* rooms);

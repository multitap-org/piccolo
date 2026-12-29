#pragma once

// The room this device hosts: its link, its card on the beacon, its place on
// the public list, its guests; and piccolo:// links handed to piccolo (an
// invite link among them). NETPLAY shows it (app_netplay.h). (app_guest.cpp;
// each function's comment is at its definition.)

#include <string>

#include "guest_session.h"
#include "join_asks.h"
#include "net_access.h"
#include "net_guest.h"
#include "net_host.h"
#include "netplay_room.h"

struct App;

// The hosted room: what app_guest.cpp keeps between frames (app->guest).
struct AppGuest
{
    GuestSession   session;            // the guest link: what it's for, its card, its guests (guest_session.h)
    char       name[NET_MAX_PEERS][NET_GUEST_MAX_NAME + 1] = {};   // each guest's name: `closed` comes after
                                                                              // the peer was reset, with no name
    bool       beside = false;         // the page's ?invite: its guest plays port 1 beside whoever is there
    // MODE's netplay room has the game on the network: PASSTHROUGH's netpacket or
    // ROLLBACK's frames (app_netplay_on; guest_netplay_follow).
    bool       netpacket_net = false;
    bool       netpacket_failed = false;   // app_netplay_on failed for this room's game: not tried again until it ends
    JoinAsks   asks;                   // the asks to join, copied once a frame (the card over the game)
};

// The link and its card
std::string guest_beacon_host(const App* app);
void guest_start_http();
void netplay_room_fill(App* app, const NetAccess* access, NetplayRoomState* state);
void guest_prepare(App* app);
void guest_load_seats(App* app);
void guest_apply(App* app, const NetplayRoomAction* action);
void guest_end(App* app, NetAccess* access);
// Joining takes the game into another room: a netplay room of our own ends first
// (its guests are told). Not under the network lock.
void guest_end_for_join(App* app);
void guest_update_locked(App* app);
void guest_hold_accept(App* app, bool held);
// The netplay modes (NETPLAY's MODE): every loop after net_update, and
// the access's netplay events (app_net.cpp's loop, under the network lock).
GuestSessionOffer guest_offered(App* app);
void guest_netplay_follow(App* app);
void guest_netplay_game_ending(App* app);
void guest_netplay_event(App* app, const NetAccessEvent* event, const char* name);

// piccolo:// links
void handle_links(App* app);

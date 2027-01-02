#pragma once

// NETPLAY in a phone's one panel (Andrés, 2027-01-01; the mockup
// docs/mockups/netplay-mobile): what the desktop has in one window
// (netplay_window.h) is pages here, each one a single list. On phones, TVs and
// consoles; the QUICK MENU's NETPLAY tab is the page above them.
//
//   HOST THIS GAME      MODE, ROOM
//   JOIN A ROOM         FILTER > GAME, CORE, MODE, PING
//   <HOST>'S ROOM       getting ready and asking (JOINING)
//   YOUR ROOM           SHOW QR, SEATS, a player (KICK, BAN)
//   <HOST>'S ROOM       who is in it, as its guest
//
// What this device is doing (NetplayView) decides which of them may show, so a
// room created, closed, joined or left changes the page by itself
// (netplay_panel_follow). No GUI here: netplay_panel.h draws them.

#include <cstddef>
#include <cstdint>

#include "net_access.h"    // NET_KEY_SIZE, NET_NO_PEER
#include "netplay_room.h"
#include "panel_strip.h"
#include "side_panel.h"

// What this device is doing.
enum class NetplayView
{
    looking,    // it may join or host
    joining,    // it gets ready for somebody's room, or waits for its host
    hosting,
    guest,      // in somebody else's room
};

enum class NetplayPage
{
    none,           // (the page above: the QUICK MENU's tab, TOOLS or the game)
    host,           // HOST THIS GAME
    mode,           // ... MODE's list
    place,          // ... ROOM's: PRIVATE or PUBLIC
    rooms,          // JOIN A ROOM
    filter,
    filter_game,
    filter_core,
    filter_mode,
    filter_ping,
    joining,
    our_room,
    qr,
    seats,          // PLAYERS and SPECTATORS of a STREAM room
    player,         // NetplayPanel::peer
    their_room,
};

// JOINING's button that goes on with the join, in turn (netplay_join_focus). It
// takes the focus when it changes, so one button does it all.
enum class NetplayJoinFocus
{
    none,
    core,
    game,
    join,
    host_game,
};

struct NetplayPanel
{
    bool        on = false;              // NETPLAY shows here, not in its window
    SidePanel   side;
    PanelStripGroup strip_group;
    NetplayPage page = NetplayPage::none;
    NetplayPage from = NetplayPage::none;   // the page left: its row takes the focus on the way back
    uint32_t    peer = NET_NO_PEER;      // `player`: who, and the row to come back to
    uint8_t     peer_key[NET_KEY_SIZE] = {};
    bool        opening = false;
    bool        page_changed = false;
    bool        covered = false;         // another window was over it: the focus comes back where it was
    NetplayJoinFocus join_focus = NetplayJoinFocus::none;   // `joining`: whose turn it was at the last draw
    // The focused row's help: its texts are made while drawing, and the bar is drawn last.
    char        help_name[128] = {};
    char        help_text[768] = {};
};

// Opens on `page`; none: the one for what this device is doing.
void netplay_panel_open(NetplayPanel* panel, NetplayPage page);
void netplay_panel_show(NetplayPanel* panel, NetplayPage page);
// A guest's page.
void netplay_panel_show_player(NetplayPanel* panel, uint32_t peer, const uint8_t* key);
// Its guest in `room`; nullptr: it left (the page goes back to YOUR ROOM).
const NetplayRoomGuest* netplay_panel_guest(const NetplayPanel* panel, const NetplayRoomState* room);
// The page BACK goes to; none: out of NETPLAY.
NetplayPage netplay_page_parent(NetplayPage page);
bool netplay_panel_back(NetplayPanel* panel);
// Once a loop: a page that `view` has no use for gives way to the one it needs.
// `game`: a game runs (HOST THIS GAME needs one).
void netplay_panel_follow(NetplayPanel* panel, NetplayView view, bool game);
// JOIN A ROOM or its FILTER: the lists are asked for.
bool netplay_panel_lists_rooms(const NetplayPanel* panel);

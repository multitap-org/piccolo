#pragma once

// What NETPLAY says and offers, whoever draws it: its window on the desktop
// (netplay_window.cpp) and its pages in the one panel elsewhere
// (netplay_panel.cpp). No GUI here. The room this device hosts has its own
// (netplay_room_text.cpp, which the browser's page uses too).

#include <cstddef>
#include <cstdint>

#include "netplay_window.h"
#include "piccolo_text.h"

// "A · B": `text` after what `out` has; nothing for an empty one.
void netplay_join_texts(const char* text, char* out, size_t out_size);

// --- GAME ROOMS -------------------------------------------------------------

// What FILTER lets through, "ALL GAMES" for everything.
void netplay_filter_text(const GameRoomFilter* filter, const NetplayWindowState* state, char* out, size_t out_size);
// The names GAME and CORE offer (NetplayWindow::titles and cores), as the rooms are now.
void netplay_filter_names(NetplayWindow* window, const NetplayWindowState* state);
// After GAME changed: on the running game, what links with it passes too.
void netplay_filter_follow_game(GameRoomFilter* filter, const NetplayWindowState* state);
constexpr uint32_t NETPLAY_FILTER_MODES = 3;
extern const NetGuestNetplayMode NETPLAY_FILTER_MODE_ORDER[NETPLAY_FILTER_MODES];
// PING's choice `index` (GAME_ROOM_PING_MS): "ANY", "< 50 MS".
void netplay_filter_ping_text(const NetplayWindowState* state, uint32_t index, char* out, size_t out_size);

Str netplay_rooms_group_name(GameRoomPlace place);
// Why one of the two groups has no room to show.
Str netplay_rooms_group_empty(const NetplayWindowState* state, GameRoomPlace place);
Str netplay_rooms_not_offered(const NetplayWindowState* state);
Str netplay_rooms_status_name(GameRoomStatus status);
void netplay_rooms_help(const GameRoom* room, const NetplayWindowState* state, char* out, size_t out_size);

// --- HOST THIS GAME and ROOM ------------------------------------------------

// CREATE ROOM, or what stands in its way and a press fixes: ENABLE NETWORK, ENABLE INTERNET DISCOVERY.
struct NetplayCreateButton
{
    NetplayRoomPress press = NetplayRoomPress::create;
    const char* label = "";
    const char* help = "";
    bool        enabled = false;
};
void netplay_create_button(const NetplayWindowState* state, NetplayCreateButton* button);

// COPY LINK, or SHARE LINK where the system can.
struct NetplayLinkButton
{
    const char* label = "";
    const char* help = "";
    bool        enabled = false;
};
void netplay_link_button(const NetplayWindowState* state, NetplayLinkButton* button);
void netplay_link_pressed(const NetplayWindowState* state, NetplayRoomAction* action);

// What a device that asks to join says: that it wants to, or with which other game.
void netplay_ask_text(const NetplayWindowState* state, const NetplayRoomAsk* ask, char* out, size_t out_size);
// What a guest of the room this device hosts does: its port in STREAM, its game elsewhere.
void netplay_guest_text(const NetplayWindowState* state, const NetplayRoomGuest* guest, char* out, size_t out_size);
// Who has the seat (1..): a peer, or NET_MAX_PEERS.
uint32_t netplay_guest_in_seat(const NetplayRoomState* room, uint32_t seat);

// A seat of the room this device joined, 0 its host's.
struct NetplayTheirSeat
{
    const char* name = nullptr;      // nullptr: free
    const char* doing = "";
    bool        lit = false;         // it plays
    bool        has_ping = false;
};
void netplay_their_seat(const NetplayWindowState* state, uint32_t seat, NetplayTheirSeat* out);

// --- JOINING ----------------------------------------------------------------

// "LIVING ROOM'S ROOM" (`format` takes the host), or `unknown` until the host's name is known.
void netplay_host_title(const NetplayWindowState* state, Str format, Str unknown, const char* host, char* out, size_t out_size);
// "POKEMON EMERALD · ROLLBACK · 1 SEAT FREE"
void netplay_joining_room(const NetplayWindowState* state, char* out, size_t out_size);

NetplayJoinFocus netplay_join_focus(const NetplayJoinState* join);

// CORE, GAME and a LINK CABLE room's HOST'S GAME.
struct NetplayJoinStep
{
    uint32_t    number = 0;
    const char* title = "";
    char        text[256] = {};
    const char* note = nullptr;          // a warning or what to know, under it
    bool        done = false;
    float       progress = -1.0f;        // 0..1: a download
    const char* button = nullptr;        // nullptr: none
    const char* button_help = "";
    bool        button_enabled = true;
    NetplayWindowPress press = NetplayWindowPress::none;   // the button's
    NetplayJoinFocus   focus = NetplayJoinFocus::none;     // ...and its turn
};
constexpr uint32_t NETPLAY_JOIN_STEPS = 3;
// Fills steps[NETPLAY_JOIN_STEPS]; returns how many (none until the room is known).
uint32_t netplay_join_steps(const NetplayWindowState* state, NetplayJoinStep* steps);
// What the join waits for, or why the last ask didn't work; "" when there's nothing to say.
void netplay_joining_line(const NetplayWindowState* state, char* out, size_t out_size);
// JOIN ROOM's: what it does, or why it can't yet.
void netplay_join_help(const NetplayWindowState* state, char* out, size_t out_size);

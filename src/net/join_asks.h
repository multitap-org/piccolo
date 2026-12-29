#pragma once

// A netplay room's asks to join, on the host, with no GUI (Andrés, 2026-12-28
// and 29; the mockup docs/mockups/netplay-flow, 2A, 2C and 2D). A device that
// found the room on the local network or on the public list asks
// (net_access.h, "LAN asks"); the host's user answers in ROOM's row (ACCEPT /
// REFUSE), or over the game on a card (netplay_room_add_ask_hud).
//
// START held (any controller, as the pairing request's card) accepts the
// oldest ask; the bar is the time the ask has left (NET_ACCESS_ASK_SECONDS:
// when it runs out the NetAccess refuses it). The card shows in GAME only;
// with a menu or a window up, the rows in NETPLAY answer.
//
// The asks are copied from the NetAccess once a frame under the network
// lock (join_asks_take), so the card and the hold read them without it.

#include <cstdint>
#include <vector>

#include "input_hold.h"
#include "net_access.h"

struct JoinAsk
{
    uint32_t peer = NET_NO_PEER;
    uint8_t  key[NET_KEY_SIZE] = {};            // which asker (an answer checks it's still the same one)
    char     name[NET_GUEST_MAX_NAME + 1] = {};
    char     game[NET_GUEST_MAX_TITLE + 1] = {};   // the game it comes with, when it isn't the host's (else "")
    double   since = 0.0;                       // net_seconds() when it asked
};

struct JoinAsks
{
    std::vector<JoinAsk> asks;     // oldest first
    InputHold hold;                // START held on the card
    uint32_t  hold_peer = NET_NO_PEER;   // the ask the hold is for (another one's card starts a new hold)
    uint8_t   hold_key[NET_KEY_SIZE] = {};
};

// Under the network lock (`access` nullptr: the network is off, no asks).
void join_asks_take(JoinAsks* asks, const NetAccess* access);
// What an asker plays, when it said so and it isn't the game of `access`'s
// room; else "" (Andrés, 2026-12-29: the host can refuse a game that doesn't fit).
const char* join_asks_other_game(const NetAccess* access, const NetAccessPeer* asking);
// The card's ask (the oldest), or nullptr.
const JoinAsk* join_asks_card(const JoinAsks* asks);
// Every frame: START `held` while the card shows (`in_game`). True when it
// was held long enough: `accepted` is the card's ask (answer it under the
// lock: net_access_guest_answer).
bool join_asks_hold(JoinAsks* asks, bool in_game, bool held, uint64_t now_ms, JoinAsk* accepted);
// The card's countdown: what is left of NET_ACCESS_ASK_SECONDS (1..0), in
// whole seconds (rounded up), and START's fill (0..1).
float    join_asks_bar(const JoinAsk* ask, double now);
uint32_t join_asks_seconds_left(const JoinAsk* ask, double now);
float    join_asks_hold_fill(const JoinAsks* asks, uint64_t now_ms);

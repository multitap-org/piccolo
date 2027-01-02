#pragma once

// The netplay room this device hosts, as the user sees it, with no window of
// its own (Andrés, 2026-12-29; the mockup docs/mockups/netplay-flow, 2A to
// 2D). NETPLAY's window (netplay_window.h), its pages in the one panel
// (netplay_panel.h) and the browser's page (web_quick_remote.cpp) draw the same room from this:
//
// - netplay_room_state fills what they show from the NetAccess: who is in,
//   who asks to join, why no room can be created;
// - netplay_room_text.cpp holds the texts and rules they share, without the
//   rest, so the browser's test builds it alone;
// - they record what was pressed in a NetplayRoomAction, and
//   netplay_room_apply does what is the session's (guest_session_*) under the
//   network lock. Creating and closing a room need the app: apply hands those
//   back (app_guest.cpp);
// - the cards over the game: a device that wants to join, and LINK COPIED.
//
// MODE's four names (Andrés, 2026-12-29): STREAM, ROLLBACK, LINK CABLE and
// PASSTHROUGH. PASSTHROUGH is netpacket (GuestSessionMode::link, `m=link` in
// the invite links); LINK CABLE is GuestSessionMode::link_cable (`m=cable`).

#include <cstddef>
#include <cstdint>

#include "guest_session.h"
#include "hud_view.h"
#include "input_net.h"
#include "join_asks.h"
#include "localization.h"
#include "net_access.h"
#include "net_guest.h"
#include "piccolo_text.h"

// The host's row and one per seat.
constexpr uint32_t NETPLAY_ROOM_SEAT_NAMES = NET_GUEST_NETPLAY_MAX_SEATS + 1;

// What the app does itself (netplay_room_apply returns it).
enum class NetplayRoomPress
{
    none,
    create,            // CREATE ROOM
    new_link,          // REFRESH LINK
    close,             // CLOSE ROOM
    enable_network,    // ENABLE NETWORK: networking on for this run (app_net.cpp)
    enable_internet,   // ENABLE INTERNET DISCOVERY: the beacon on for this run (app_net.cpp)
};

// A device asking to join.
struct NetplayRoomAsk
{
    uint32_t peer = NET_NO_PEER;
    uint8_t  key[NET_KEY_SIZE] = {};             // which asker (ACCEPT checks it's still the same one)
    char     name[NET_GUEST_MAX_NAME + 1] = {};
    char     game[NET_GUEST_MAX_TITLE + 1] = {}; // the game it comes with, when it isn't the host's ("" : the same, or not said)
    bool     ping_known = false;
    uint32_t round_trip_ms = 0;
};

// One guest in the room.
struct NetplayRoomGuest
{
    bool     present = false;                    // a guest is on this peer
    uint8_t  key[NET_KEY_SIZE] = {};             // which guest (KICK checks it's still the same one)
    char     name[NET_GUEST_MAX_NAME + 1] = {};  // "?" when it gave none
    int32_t  port = INPUT_NO_PORT;               // where it plays (the router)
    bool     ping_known = false;
    uint32_t round_trip_ms = 0;
    uint8_t  netplay_seat = 0;                   // its seat in a netplay room (1..), 0: none yet
    bool     netplay_ready = false;              // its game runs our core
    bool     netplay_unverified = false;         // ...with a build id unknown (a warning)
};

struct NetplayRoomState
{
    const Localization* strings = nullptr;
    bool             network = false;            // the network runs (else: NETWORK IS OFF)
    bool             network_enabled = false;    // ENABLE NETWORKING (or its switch): else ENABLE NETWORK is offered
    char             listen_failed[128] = {};    // on but not running: LISTEN FAILED ON PORT n
    bool             game = false;               // a game runs (a room needs one)
    bool             internet = false;           // the beacon is on
    bool             clipboard = true;           // there's one to copy the link to
    bool     can_share = false;                  // the system can send a text to another app: SHARE LINK, not COPY LINK
    bool             netplay = false;            // EXPERIMENTAL FEATURES > NETPLAY: the modes besides STREAM
    GuestSessionOffer offered;                   // the modes the running game can do
    char             our_name[NET_GUEST_MAX_NAME + 1] = {};   // this device, as its guests see it (a public room's is made up): the app's
    uint32_t         room_seats = NET_GUEST_NETPLAY_SEATS;   // a netplay room's guests: the mode's
    bool             players = false;            // ...play one console together (ROLLBACK), each seat a PLAYER
    char             seat_names[NETPLAY_ROOM_SEAT_NAMES][24] = {};   // "GBA 1" (the host's), "GBA 2"...: the app's, "" : CONSOLE n
    NetplayRoomGuest guests[NET_MAX_PEERS];
    uint32_t         failures = 0;               // COULDN'T CONNECT
    NetplayRoomAsk   asks[NET_ACCESS_MAX_ASKING_TOTAL];
    uint32_t         ask_count = 0;
    char             public_name[NET_GUEST_MAX_NAME + 1] = {};   // the host's name on the beacon's list, "" until it answers
};

struct NetplayRoomAction
{
    NetplayRoomPress press = NetplayRoomPress::none;
    bool     seats_changed = false;              // PLAYERS or SPECTATORS changed (a live room takes them at once)
    int32_t  players = 0;
    int32_t  spectators = 0;
    bool     mode_changed = false;               // MODE was picked (`mode`)
    GuestSessionMode mode = GuestSessionMode::stream;
    bool     public_changed = false;             // ROOM was picked: PRIVATE or PUBLIC (`is_public`)
    bool     is_public = false;
    bool     copy_link = false;                  // COPY LINK
    bool     share_link = false;                 // SHARE LINK: Android's share sheet, else the clipboard
    bool     kick = false;                       // KICK on `kick_peer`, if it's still `kick_key`
    bool     ban = false;                        // BAN on `kick_peer`, if it's still `kick_key`
    uint32_t kick_peer = 0;
    uint8_t  kick_key[NET_KEY_SIZE] = {};
    bool     answer = false;                     // ACCEPT or REFUSE on `answer_peer`, if it's still `answer_key`
    bool     answer_accept = false;
    uint32_t answer_peer = NET_NO_PEER;
    uint8_t  answer_key[NET_KEY_SIZE] = {};
};

// KICK or BAN on a guest, ACCEPT or REFUSE on a device that asks: `key` says which one was shown.
void netplay_room_action_guest(NetplayRoomAction* action, bool ban, uint32_t peer, const uint8_t* key);
void netplay_room_action_answer(NetplayRoomAction* action, bool accept, uint32_t peer, const uint8_t* key);

// Under the network lock (`access` nullptr: the network is off). `asks`: the
// frame's copy of who asks to join (join_asks_take). `game`: a
// game runs, `network_enabled`: ENABLE NETWORKING is on (its setting or this
// run's switch), `internet`: the beacon is on. `input_net` / `input`: the
// router, for who plays where. The app adds what the modes need
// (netplay_room_fill, app_guest.cpp).
void netplay_room_state(NetplayRoomState* state, const NetAccess* access, const JoinAsks* asks, const InputNet* input_net,
                        const InputSystem* input, bool game, bool network_enabled, uint16_t port, bool internet,
                        const Localization* strings);
// Under the network lock (`access` nullptr: the network is off): the seats,
// KICK, BAN, ACCEPT / REFUSE, and the link copied (the card says so from
// `now_ms`). Returns what the app does itself.
NetplayRoomPress netplay_room_apply(GuestSession* session, const NetplayRoomAction* action, NetAccess* access,
                                    uint64_t now_ms);

// [LINK] COPIED / TO THE CLIPBOARD, a few seconds after the copy.
void netplay_room_add_copied_hud(const GuestSession* session, const Localization* strings, HudStack* stack,
                                 uint64_t now_ms);
// A device that wants to join, over the game (`in_game`), the oldest ask's:
//
//   +-[NETPLAY] SLEEPY BADGER ------------------+
//   | WANTS TO JOIN WITH ANOTHER GAME:          |   only when it isn't the host's
//   | POKEMON SAPPHIRE                          |
//   | o [START] ACCEPT                          |
//   +==============================-------------+   the time its ask has left
void netplay_room_add_ask_hud(const JoinAsks* asks, const Localization* strings, bool in_game, bool touch,
                              double net_now, HudStack* stack, uint64_t now_ms);

// --- netplay_room_text.cpp --------------------------------------------------

// Why CREATE ROOM is greyed out, or nullptr when it isn't. Without INTERNET
// DISCOVERY only a PRIVATE netplay room works: the local network finds it.
const char* netplay_room_create_blocked(const GuestSession* session, const NetplayRoomState* state);
// With no room live, what stands in the way and one press fixes, for this run
// only (nothing saved): enable_network, enable_internet, or none.
NetplayRoomPress netplay_room_enable(const GuestSession* session, const NetplayRoomState* state);
// What that press does; nullptr when there is none.
const char* netplay_room_enable_help(const GuestSession* session, const NetplayRoomState* state);
// The live room's link can be shared: its preparation is over, and it isn't local only.
bool netplay_room_has_link(const GuestSession* session);
// Why it can't (netplay_room_has_link is false), or what to do with it.
const char* netplay_room_link_help(const GuestSession* session, const NetplayRoomState* state);

// "PLAYERS 1 OF 2   SPECTATORS 0 OF 2", and FULL when nobody else fits (STREAM).
void netplay_room_count(const NetplayRoomState* state, int32_t players, int32_t spectators, char* out, size_t out_size);
// A netplay room: "GUESTS 1 OF 3", and FULL when every seat is taken.
void netplay_room_seat_count(const NetplayRoomState* state, char* out, size_t out_size);
// A seat's name: "GBA 2", "PLAYER 2", or "CONSOLE 2" for a system without a short name.
void netplay_room_seat_name(const NetplayRoomState* state, uint32_t seat, char* out, size_t out_size);
// "GBA 2 · PLAYING" (or SELECTING A GAME); a guest without a seat: what it does alone.
void netplay_room_role(const NetplayRoomState* state, const NetplayRoomGuest* guest, char* out, size_t out_size);

// The room (the live one, or the one CREATE ROOM makes) is a netplay room: seats, not PLAYERS and SPECTATORS.
bool netplay_room_has_seats(const GuestSession* session, const NetplayRoomState* state);
// MODE's value: the live room's, else the one CREATE ROOM makes.
GuestSessionMode netplay_room_mode(const GuestSession* session, const NetplayRoomState* state);
// The modes in the order every place lists them.
constexpr uint32_t NETPLAY_ROOM_MODES = 4;
extern const GuestSessionMode NETPLAY_ROOM_MODE_ORDER[NETPLAY_ROOM_MODES];
Str netplay_room_mode_name(GuestSessionMode mode);
Str netplay_room_mode_text(GuestSessionMode mode);
// ROOM's two values, PRIVATE and PUBLIC, and who finds the room with each.
Str netplay_room_place_name(bool is_public);
Str netplay_room_place_help(const GuestSession* session, const NetplayRoomState* state, bool is_public);
// A room can be made in `mode` now; netplay_room_mode_help says why not after what the mode does.
bool netplay_room_mode_offered(const GuestSession* session, const NetplayRoomState* state, GuestSessionMode mode);
void netplay_room_mode_help(const GuestSession* session, const NetplayRoomState* state, GuestSessionMode mode, char* out,
                            size_t out_size);
// Why there is only STREAM to choose ("": there is more): the browser's page
// says it once, its greyed modes have no help of their own.
const char* netplay_room_other_modes(const GuestSession* session, const NetplayRoomState* state);
// The live room's ROOM: "PRIVATE", or "PUBLIC · LIVELY LYNX" with its name on the beacon's list.
void netplay_room_listed(const GuestSession* session, const NetplayRoomState* state, char* out, size_t out_size);
// What CREATE ROOM does, or why it can't.
const char* netplay_room_create_help(const GuestSession* session, const NetplayRoomState* state);
// A guest's room says its mode as the wire does.
Str netplay_room_wire_mode_name(NetGuestNetplayMode mode);
Str netplay_room_wire_mode_text(NetGuestNetplayMode mode);
// The mode decides a netplay room's `room_seats` and `players` (once `offered` is set).
void netplay_room_set_seats(const GuestSession* session, NetplayRoomState* state);

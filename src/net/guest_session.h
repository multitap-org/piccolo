#pragma once

// NETPLAY's guest-link session, with no GUI: a link live on the
// NetAccess for one game, its card on the beacon, and what each guest was told.
// The window (netplay_window.h) shows it and passes the presses on; the app
// (app_guest.cpp) gathers what it knows (the settings, the running game, the
// frame) and calls these.
//
// What keeps it: closing the window; a hard reset (the same core and content
// started again, Andrés, 2026-11-25).
// What ends it (guest_session_end; the app decides when): CLOSE ROOM,
// the game closing, another game or core loading (a guest can't control
// what's shown, so the host can't swap games under it), networking stopping,
// and quitting.
//
// A new link (CREATE ROOM, or REFRESH LINK: a fresh link, the guests in stay)
// is `preparing` (Andrés): the link shows only once it's ready, so a link
// pasted anywhere already has its card. Its room on the beacon must be
// joined, then the card is sent; GUEST_PREPARE_MS at most is waited for the
// room (no WebRTC here, or a beacon that's slow). When that send is done,
// sent or not, the link is ready and, if REFRESH LINK asked for it
// (`copy_when_ready`), goes to the clipboard.
//
// Without INTERNET DISCOVERY a netplay room is `local_only` (Andrés,
// 2026-12-29): nothing is asked of the beacon or sent to it, the devices on
// the local network find the room by themselves, and it has no link to share
// until the setting is turned on (guest_session_go_online).
//
// ROOM, PRIVATE or PUBLIC (Andrés, 2026-12-29): a PUBLIC one is on the
// beacon's list too (guest_session_list_public), through a link of its own.
//
// A live link's picture follows the game (Andrés): the frame is taken again
// and the card sent every GUEST_CARD_REFRESH_MS, unless the last send is
// still going.
//
// MODE (EXPERIMENTAL FEATURES > NETPLAY; Andrés, 2026-12-28): STREAM is the
// above, guests in piccoletto. PASSTHROUGH (`link`) makes the link a netplay
// room (net_access_guest_set_netplay): each guest runs its own console of the
// core on its own device, with its own game and save, and the cores'
// netpacket crosses the network (the app hands it to host-libretro:
// app_guest.cpp). It is offered only while NETPLAY is on and the running
// core gave the netpacket interface (guest_session_offered); a room
// takes NET_GUEST_NETPLAY_SEATS guests, piccolo only. ROLLBACK (Andrés,
// 2026-12-29) is a netplay room too, for one more player: the host's game
// runs on both devices and only the pads cross (rollback_play.h). It is
// offered for a core whose states can be sent. LINK CABLE (Andrés, 2026-12-29)
// is ROLLBACK with two consoles joined by a cable, each player with their own
// game, offered for a core with our link cable. The mode is chosen
// before CREATE ROOM; changed with a link live, that link ends (its guests
// are told) and a new one opens in the new mode.
//
// The network loop drives it once a frame under the network lock: if
// guest_session_wants_frame, the app copies the running frame into
// `session->frame` (the session can't reach the core), then
// guest_session_update does the sending and says what happened.

#include <cstdint>
#include <string>

#include "beacon_wire.h"
#include "guest_card.h"
#include "input_net.h"
#include "net_access.h"

// MODE: what CREATE ROOM opens. (Kept in the settings by this order: guest_mode.)
enum class GuestSessionMode
{
    stream,   // guests stream the game in piccoletto (the guest links as they were before LINK)
    link,     // PASSTHROUGH, a netplay LINK room on the wire: each guest runs its own console
    rollback, // a netplay ROLLBACK room: the same game on both devices, only the pads cross
    link_cable, // ...the same with two linked consoles, each player's own game: both run on both devices
};

// ROLLBACK's guests: 2 players, the host is the first.
// (LINK CABLE's too: two consoles, and the host has the first.)
constexpr uint8_t GUEST_SESSION_ROLLBACK_SEATS = 1;

// What MODE offers besides STREAM.
struct GuestSessionOffer
{
    bool link = false;
    bool rollback = false;
    bool link_cable = false;
};

struct GuestSession
{
    bool     live = false;                       // a link is open on the NetAccess
    GuestSessionMode mode = GuestSessionMode::stream;   // MODE, kept for CREATE ROOM (only when offered)
    GuestSessionMode live_mode = GuestSessionMode::stream;   // the live link's
    bool     netplay = false;                    // the live link is a netplay room (any mode but STREAM)
    bool     want_public = false;                // ROOM: PUBLIC, kept for CREATE ROOM
    bool     is_public = false;                  // the live room is on the beacon's list
    bool     public_told = false;                // the beacon didn't list it, and the user was told so
    bool     local_only = false;                 // the live room was made without INTERNET DISCOVERY: no link yet
    char     title[NET_GUEST_MAX_TITLE + 1] = {};
    int32_t  players = 2;                        // PLAYERS: guests that play (Andrés, 2026-12-18)
    int32_t  spectators = 0;                     // SPECTATORS: guests that only watch
    char     link_text[NET_GUEST_MAX_LINK] = {};
    NetGuestLink link;
    std::string core_path;                       // the game the session belongs to (a hard reset
    std::string content_path;                    // starts the same ones again: the session stays)
    GuestCardFrame frame;                        // the frame for the card's picture (a copy, taken when the window
                                                 // opened or a refresh is due; handed to the upload thread when sent)
    GuestCardUpload card;
    // The seats on the join page: sent when they change and every
    // GUEST_SEATS_REFRESH_MS (the beacon forgets nothing else about them).
    GuestSeatsUpload seats_upload;
    NetGuestSeats    seats_sent = {};
    uint64_t         next_seats_ms = 0;
    uint64_t next_refresh_ms = 0;                // a live link takes the picture again then (GUEST_CARD_REFRESH_MS)
    // CREATE ROOM / REFRESH LINK: the link shows only once it's ready (Andrés): its room
    // on the beacon joined, and the card sent (or given up on), so a link
    // pasted anywhere already has its card. GUEST_PREPARE_MS at most.
    bool     preparing = false;
    bool     prepare_sent = false;               // the card for this link is on its way
    uint64_t prepare_started_ms = 0;
    bool     copy_when_ready = false;            // REFRESH LINK: copied once it shows
    uint64_t copied_ms = 0;                      // when it was copied (the notification card), 0: never
    // The port each guest was last told (NET_GUEST_PORT_MESSAGE), per peer.
    uint8_t  told_port[NET_MAX_PEERS] = {};
    bool     told[NET_MAX_PEERS] = {};
};

// What guest_session_update did this call.
enum class GuestSessionUpdate
{
    idle,         // nothing was due (or no link)
    preparing,    // a new link is still being prepared (its card sent now, or waiting for it)
    link_ready,   // the new link became ready now: the app calls guest_session_link_ready
    refreshed,    // the live link's card was sent again
};

// The card's title: the game's name cleaned (net_guest_title_clean: groups in
// () and [] dropped, "Super Mario World (USA)" -> "Super Mario World"; a name
// that is nothing but groups keeps their words). A game without a name (a
// core running without content) is called by its core's name, and "piccolo"
// when even that is empty: never empty, so a link can always be made.
// `title`: NET_GUEST_MAX_TITLE + 1 bytes.
void guest_session_title(const char* game_name, const char* core_name, char* title);

// The beacon's host name for guest links: BEACON SERVER's text without a
// scheme, a path or a UDP port ("beacon.get-piccolo.app:55430" ->
// "beacon.get-piccolo.app"), the default server when it's empty. The link and
// the card live on the same name.
std::string guest_session_beacon_host(const char* setting_text);

// CREATE ROOM (or REFRESH LINK), under the network lock: opens a link on
// `access` with the session's PLAYERS and SPECTATORS, and starts preparing it. The
// session belongs to `core_path` / `content_path` when it wasn't live.
// `netplay`: a netplay room with our core (nullptr: STREAM), its mode and its
// seats, whatever PLAYERS says. `internet`: INTERNET DISCOVERY is on, else the
// room is local_only. False when no link could be made (no randomness).
bool guest_session_make_link(GuestSession* session, NetAccess* access, const char* beacon_host,
                             const char* core_path, const char* content_path, const NetGuestNetplayRoom* netplay,
                             bool internet, uint64_t now_ms);
// INTERNET DISCOVERY was turned on while a local_only room is live: its link is prepared now.
void guest_session_go_online(GuestSession* session, uint64_t now_ms);

// How a room is described on the beacon's list (`info`; the seats and the
// host's check are the library's to fill in). `netplay`: the room, or nullptr
// for a STREAM one, whose core is `core_name` `core_version`.
void guest_session_public_info(const GuestSession* session, const NetGuestNetplayRoom* netplay, const char* core_name,
                               const char* core_version, BeaconRoomInfo* info);
// Puts the live room on the beacon's list, under the network lock. False when
// it can't be there (the game's name holds something the beacon doesn't take).
bool guest_session_list_public(GuestSession* session, NetAccess* access, const BeaconRoomInfo* info);

// What MODE can offer: nothing but STREAM unless NETPLAY is on; PASSTHROUGH when the
// running core gave the netpacket interface, ROLLBACK when its states can be sent,
// LINK CABLE when two of it can be played so (rollback_play_cable_offered).
GuestSessionOffer guest_session_offered(bool netplay_feature, bool core_netpacket, bool core_states, bool core_cable);
// A netplay room's mode, as the wire says it, and back (STREAM is none: link).
GuestSessionMode guest_session_mode_of(NetGuestNetplayMode mode);
// ROLLBACK and LINK CABLE: the same frames run on both devices (rollback_play.h).
bool guest_session_mode_plays_frames(GuestSessionMode mode);
NetGuestNetplayMode guest_session_wire_mode(GuestSessionMode mode);
bool guest_session_mode_offered(const GuestSessionOffer* offer, GuestSessionMode mode);

// A core's name in links and in Play's folders: its file name without the
// folder, the extension and "_libretro", in lowercase
// ("/cores/lotusgba_libretro.so" -> "lotusgba").
std::string guest_session_core_id(const char* core_path);
// The mode CREATE ROOM opens now: the one chosen, STREAM when that isn't offered.
GuestSessionMode guest_session_mode_now(const GuestSession* session, const GuestSessionOffer* offer);
// MODE chosen. True when a live link is of the other mode now: the app ends
// it (guest_session_end).
bool guest_session_set_mode(GuestSession* session, GuestSessionMode mode, const GuestSessionOffer* offer);
// A live netplay room whose reason went (NETPLAY turned off): it must end.
bool guest_session_netplay_lost(const GuestSession* session, bool netplay_feature);

// The game is the one the session belongs to (a hard reset keeps it).
bool guest_session_same_game(const GuestSession* session, const char* core_path,
                             const char* content_path);

// The session is over: guests told, link closed (`access` nullptr: the
// network is stopped). Under the network lock.
void guest_session_end(GuestSession* session, NetAccess* access);

// Whether guest_session_update will send a card now, with the frame: the app
// copies the running frame into `session->frame` first when this is true.
bool guest_session_wants_frame(GuestSession* session, const NetAccess* access, uint64_t now_ms);

// Once a frame under the network lock, with the frame taken if
// guest_session_wants_frame said so: sends the card of a new link once its
// room is joined (or after GUEST_PREPARE_MS) and finishes the preparation
// when that send is done; sends a live link's card again every
// GUEST_CARD_REFRESH_MS. `access` is the running NetAccess.
GuestSessionUpdate guest_session_update(GuestSession* session, const NetAccess* access, const char* beacon_host,
                                        uint64_t now_ms);

// The link shows (its room joined, its card sent or given up on): after
// REFRESH LINK it goes to the clipboard now, and the notification
// card says so from `now_ms` if the copy worked.
void guest_session_link_ready(GuestSession* session, uint64_t now_ms);

// The link field was clicked: the link goes to the clipboard (the card says
// so from `now_ms` if it got there).
// False when the clipboard refused it (none there: KMSDRM, a console).
bool guest_session_copy_link(GuestSession* session, uint64_t now_ms);

// Tells each guest its port when it changed (once a frame, under the lock).
void guest_session_tell_ports(GuestSession* session, NetAccess* access, const InputNet* input_net,
                              const InputSystem* input);

// PLAYERS and SPECTATORS (`access` nullptr: the network is off): together at most NET_GUEST_MAX_SEATS (spectators
// give way) and at least one seat. Kept for CREATE ROOM, applied at once to a
// live link (fewer seats never drop anyone or change a guest's role).
void guest_session_set_seats(GuestSession* session, NetAccess* access, int32_t players, int32_t spectators);

// KICK: only the guest on `peer` that still has `key` (the network lock was
// let go while drawing: another may have taken its place). `access` nullptr:
// nothing.
void guest_session_kick(NetAccess* access, uint32_t peer, const uint8_t* key);
// BAN: the same as KICK (and the same check), but the guest's key stays
// refused until the room closes (CLOSE ROOM; REFRESH LINK keeps it). A kicked guest
// can come back with the link.
void guest_session_ban(NetAccess* access, uint32_t peer, const uint8_t* key);

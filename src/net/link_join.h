#pragma once

// Joining a netplay room (PASSTHROUGH, ROLLBACK or LINK CABLE), with no GUI (Andrés, 2026-12-28
// and 29; the mockup docs/mockups/netplay-flow, 3 and 4). Each device runs its
// own core, game and save (net_guest.h, "Netplay rooms"). NETPLAY's JOINING
// (netplay_window.h) shows it and passes the presses on; the app (app_join.cpp)
// runs the connection (a NetClientService), starts the game and hands the
// core's packets over, and calls these.
//
// There are two ways in. A room picked from GAME ROOMS is `prepared`: the list
// says its core and game, so this device gets both ready first and only then
// asks the host, who isn't kept waiting. An invite link says neither, so it
// connects first and gets ready with its seat already kept.
//
// The steps, in order:
//   preparing     (prepared only) its core and game are found on this device;
//                 JOIN ROOM asks (link_join_ask). A host that doesn't accept,
//                 or a room that is full or gone, comes back here with
//                 `refusal`, so nothing has to be got ready again
//   connecting    the host is being reached; prepared: asked too (`asking`),
//                 until its user accepts
//   waiting_room  connected; the host says its room right after the welcome
//                 (a room that never says one in LINK_JOIN_ROOM_MS is a STREAM
//                 room: piccoletto's, ended with stream_room)
//   choosing      the room is known: its core is looked for on this device
//                 (link_join_check), a game is picked, JOIN ROOM. Prepared,
//                 both are there already and it goes on by itself
//                 (link_join_go_on)
//   starting      the game loads with the room's core
//   checking      the game runs and its core gave netpacket: its core was said
//                 to the host (net_client_guest_send_core), waiting for its OK
//   playing       the host took our core: linked (our console is seat + 1)
//   host_left     the host went away while we played: the game runs on alone
//                 (Andrés, 2026-12-28)
//   ended         over before the game ran on its own (`end` says why)
// From any step but host_left and ended, our game stopping (it closed, or
// another game loaded) ends the join: the app says stopped to the host first.
//
// The seat is the room's: it is reserved when we connect (Andrés,
// 2026-12-28), so a full room says so before a game is picked.

#include <cstdint>
#include <string>
#include <vector>

#include "net_access.h"
#include "net_client.h"
#include "net_guest.h"

// A connected room that hasn't said it is a netplay room by then is not one.
constexpr uint64_t LINK_JOIN_ROOM_MS = 5000;
// A host that didn't accept refuses this device for this long (its
// NET_ACCESS_REFUSED_SECONDS): JOIN ROOM waits it out.
constexpr uint64_t LINK_JOIN_AGAIN_MS = static_cast<uint64_t>(NET_ACCESS_REFUSED_SECONDS * 1000.0);

enum class LinkJoinStep
{
    idle,
    preparing,
    connecting,
    waiting_room,
    choosing,
    starting,
    checking,
    playing,
    host_left,
    ended,
};

// The room's core on this device.
enum class LinkJoinCore
{
    unknown,         // no room yet
    same_build,      // installed, the same build as the host's
    unverified,      // installed, the same name and version, a build id unknown (a core installed by hand): a warning
    missing,         // no installed core has the room's library_name
    other_version,   // installed, another version: a warning (Andrés, 2026-12-30), a host of before that refuses it
    other_build,     // installed, another build: the same
};

// Why a join ended.
enum class LinkJoinEnd
{
    none,
    cancelled,      // CANCEL, or the window closed before the game
    refused,        // the host refused or closed us (`refusal`)
    stream_room,    // the room is not a netplay room (a STREAM room is for piccoletto)
    no_netpacket,   // the game's core gave no netpacket interface: it can't link
    game_stopped,   // our game stopped
    start_failed,   // JOIN ROOM's start didn't go through (it failed, or SAFE START was closed)
    after_host,     // our game stopped after the host had left (that was said already)
};

// One installed core, as the app finds it (the core catalog and the
// downloader's installed list).
struct LinkJoinInstalled
{
    std::string path;           // the core file
    std::string library_name;   // retro_system_info.library_name
    std::string version;        // library_version
    std::string build;          // the downloader's build id ("" = unknown)
};

struct LinkJoin
{
    LinkJoinStep        step = LinkJoinStep::idle;
    uint64_t            step_ms = 0;            // when the step began
    NetGuestNetplayRoom room;                   // the host's room (choosing on)
    uint8_t             seat = 0;               // our netpacket client id (our console is seat + 1)
    bool                unverified = false;     // the host took our core without it being the same build
    LinkJoinCore        core = LinkJoinCore::unknown;
    std::string         core_path;              // the installed core that is used ("" = none: unknown or missing)
    std::string         game_path;              // the game picked ("" = none yet)
    bool                host_game_here = false; // LINK CABLE: this device has the host's game too (the app looks: game_finder.h)
    bool                took_running = false;   // the game already ran: joined with it, not started (link_join_take_running)
    LinkJoinEnd         end = LinkJoinEnd::none;
    NetClientRefusal    refusal = NetClientRefusal::none;   // end == refused
    bool                prepared = false;       // picked from GAME ROOMS: this device got ready before it asked
    bool                asking = false;         // connecting: it waits for the host's user too
    uint64_t            again_ms = 0;           // preparing: the host refused, no new ask before this (0: any time)
};

// The link was opened: connecting from `now_ms` (a join in any step starts over).
void link_join_start(LinkJoin* join, uint64_t now_ms);
// A room of GAME ROOMS was picked: preparing for `room`, as the list says it.
void link_join_prepare(LinkJoin* join, const NetGuestNetplayRoom* room, uint64_t now_ms);
// JOIN ROOM while preparing: the core and the game are here (a LINK CABLE
// room's host's too), and the host
// didn't just refuse. link_join_ask: connecting, asking (the app connects).
bool link_join_may_ask(const LinkJoin* join, uint64_t now_ms);
bool link_join_ask(LinkJoin* join, uint64_t now_ms);
// Seconds until JOIN ROOM may ask again, rounded up (0: now).
uint32_t link_join_again_seconds(const LinkJoin* join, uint64_t now_ms);
// choosing, once the core was checked: a prepared join has everything already.
// True once: the app starts the game as if JOIN ROOM was pressed. If the room
// changed its core meanwhile, JOINING says so and it is pressed again.
bool link_join_go_on(LinkJoin* join);
// The connection, the host's `ready`.
void link_join_ready(LinkJoin* join, uint64_t now_ms);
// The host's netplay room and our seat: choosing (the app checks the core next).
// Said again while our game is linked, the host's game started over (a HARD
// RESET, a RELOAD): starting, so link_join_game says our core again and the
// app puts our netpacket on the network anew. Our game itself isn't touched.
void link_join_room(LinkJoin* join, const NetGuestNetplayRoom* room, uint8_t seat, uint64_t now_ms);
// Once a loop: a room that never says it is one ends (stream_room).
void link_join_update(LinkJoin* join, uint64_t now_ms);

// The room's core among `count` installed cores (pure). Of those with its
// library_name the best decides (`index` set to it, -1 when none has it):
// the same build, then unverified (either build id unknown), then why not.
LinkJoinCore link_join_check(const NetGuestCore* host, const LinkJoinInstalled* installed, size_t count,
                             int32_t* index);
// The check for the room, while preparing or choosing: `core` and `core_path` set.
void link_join_check_cores(LinkJoin* join, const std::vector<LinkJoinInstalled>* installed);
// The check lets this device join (any build of the room's core).
bool link_join_core_usable(LinkJoinCore core);
// It is here, but known not to be the host's: worth an update.
bool link_join_core_differs(LinkJoinCore core);

// SELECT GAME is offered (preparing or choosing, the core usable); the game picked.
bool link_join_may_pick(const LinkJoin* join);
void link_join_pick_game(LinkJoin* join, const char* game_path);
// JOIN ROOM is offered (choosing, the core usable, a game picked, LINK CABLE: the host's here too); pressed: starting.
bool link_join_may_join(const LinkJoin* join);
bool link_join_press_join(LinkJoin* join, uint64_t now_ms);
// The browser's join panel: its Join was the player's yes, given with the
// game that already runs with the room's core (`game_path`). While choosing
// with the core usable: that game is the one picked and JOIN is as pressed
// (starting, `took_running`), but nothing starts: link_join_game takes it as
// our game at once. False otherwise (JOINING stays up to say why or to pick).
bool link_join_take_running(LinkJoin* join, const char* game_path, uint64_t now_ms);

// What the app does after link_join_game.
enum class LinkJoinGameAction
{
    none,
    send_core,   // our game runs: say its core to the host (and hand its packets over)
    stopped,     // our game stopped: say so to the host, take the packets back, leave
    leave,       // the core can't link (no_netpacket): leave the room
};
// Every loop from `starting` on: whether a game runs with the room's core
// (the one at `core_path`: the app compares the running core's file), and
// whether that core can play this room's way (it gave netpacket; for ROLLBACK, its states can be sent).
LinkJoinGameAction link_join_game(LinkJoin* join, bool ours_running, bool netpacket, uint64_t now_ms);
// In `starting`: JOIN ROOM's start didn't go through. The join ends.
void link_join_start_failed(LinkJoin* join, uint64_t now_ms);

// The host took our core (netplay_core_ok).
void link_join_core_ok(LinkJoin* join, bool unverified, uint64_t now_ms);
// The connection ended: `refused` (before ready: `refusal`), or `closed`
// after it (`bye`: what the host said; none when it went silent). While our
// game runs with the host's OK that is host_left; a prepared join whose game
// hasn't started is preparing again; else the join ends.
void link_join_closed(LinkJoin* join, bool refused, NetClientRefusal refusal, NetGuestBye bye, uint64_t now_ms);
// CANCEL or the window's X: ends the join, unless our game already runs
// (then only the window closes). True when it ended.
bool link_join_cancel(LinkJoin* join, uint64_t now_ms);
// After ended or host_left was dealt with: idle again.
void link_join_reset(LinkJoin* join);

// The connection is up or coming (connecting .. playing).
bool link_join_connected(const LinkJoin* join);
// Our game was started for the room and runs (checking, playing, host_left).
bool link_join_in_game(const LinkJoin* join);
// A refusal for a bye after the welcome (netplay_core, netplay_build,
// kicked...), as the host's words before it would be: none for ended or none.
NetClientRefusal link_join_bye_refusal(NetGuestBye bye);

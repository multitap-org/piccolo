#pragma once

// NETPLAY's ROLLBACK mode, with no GUI (Andrés, 2026-12-29): the same core and
// game on both devices, only the pads cross. The host's and the guest's side,
// from the packets of the room's link pipe (net_link_pipe.h; the messages are
// multitap-net's net_rollback.h) to the frames of the game's core
// (host-libretro's libretro_rollback.h). 2 players: the host is player 1, the
// guest player 2; each plays with that port of its device (rollback_play_port).
//
// The app turns it on once the room is live and the game runs
// (rollback_play_host_on), or once the host took our core
// (rollback_play_guest_on); calls rollback_play_update every loop and
// rollback_play_frame where the session would run the core
// (CoreSession::driver); and turns it off before the game or the
// connection goes.
//
// A round: the guest says its game (ready); the host stops at its frame and
// sends the ports, the options and the state (setup, start, chunks); the guest
// loads it and says so (loaded); both play from there. The host starts another
// one when its options or ports change, when the guest's game started over,
// or when the two games drifted apart (the desync check). A second drift within
// RESYNC_MS plays on in delay mode, a third one ends it. It is also another
// round when the core fails on either device (its state outgrew the room it had
// as the round began, or wasn't taken back): the guest asks for it. A second
// failure within RESYNC_MS on the same device ends it.
//
// How far each side guesses (`depth`) follows how fast its core replays, and
// how long its own pad waits (`delay`) follows the ping: each side picks its
// own, nothing has to change on both at once.
//
// The guest plays the host's game, so nothing of it may reach the guest's own
// files: its save RAM is written first, then never again while this game runs
// (LibretroHost::saves_off, until the game is unloaded), and its options and
// ports come back when it ends. The app doesn't write an AUTO state then either.
//
// LINK CABLE (Andrés, 2026-12-29) is the same over two consoles joined by a
// cable, each player's own game going on from where it is. Both devices run
// both (cable_console.h: the other player's), and a round's state is the two
// and the cable. What differs, besides a longer start:
//   - ready is the guest's game: the host looks for it among its own (`finding`,
//     the app does: rollback_play_wanted_game), says how its core is set, and the
//     guest sends its console (`taking`). Both play on alone meanwhile, except
//     the guest once its console is on its way. Then the host's stands too, the
//     two consoles are joined there, and the rounds are as above.
//   - Each console keeps its own player's options and ports on both devices: some
//     are read only as a game loads. The guest's changed: it says so (setup), and
//     the host starts another round.
//   - Each player's save stays theirs: the other's is only in the memory of the
//     console that stands for them. When it ends, both play on alone from where
//     they are.
//   - RESET is each player's own console's. PAUSE is the host's, as above.
//
// Threads: the pipe's sink runs on the network thread and only copies packets
// into `inbox`, under `lock`. Everything else is the main thread's.

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "cable_console.h"
#include "libretro_host.h"
#include "libretro_link_session.h"
#include "libretro_rollback.h"
#include "net_guest.h"
#include "net_link_pipe.h"
#include "net_rollback.h"

enum class RollbackPlayStep
{
    off,
    alone,       // host: nobody plays along; its game runs as always
    finding,     // LINK CABLE, host: the guest's game is looked for; its own runs
    taking,      // LINK CABLE, host: the guest's console comes in; its own runs
    waiting,     // guest: it said its game, the host's state hasn't started to come
    sending,     // host: the state goes out, or the guest loads it; the game stands (LINK CABLE, guest: its console goes out)
    receiving,   // guest: the state comes in; the game stands
    playing,
    ended,       // guest: it is over (`end`); the game runs on alone
};

// What rollback_play_frame did with a frame that was due.
enum class RollbackPlayFrame
{
    own,       // nothing: the session runs the core as always
    ran,       // a frame ran: its picture and sound are the core's
    waited,    // none ran: the other side is behind, or the round isn't ready
};

struct RollbackPlayInfo
{
    uint32_t ping_ms = 0;        // the round trip (0 = not known yet)
    uint32_t delay = 1;          // frames our own pad waits
    uint32_t depth = 0;          // frames we guess at most (0 = delay mode)
    uint32_t resyncs = 0;        // rounds started because the games drifted apart, or the core failed
    uint32_t percent = 0;        // of the state sent or received
};

// What LINK CABLE needs besides ROLLBACK's.
struct RollbackPlayCable
{
    LibretroLinkSession* session = nullptr;   // the game's core is console 0 of it, and the only one
    std::string          folder;              // the other player's console's, inside piccolo's cache
    std::string          host_game;           // guest: the host's game on this device ("": a core that runs without one)
};

constexpr uint32_t ROLLBACK_PLAY_HASHES = 8;   // desync checks kept to compare

struct RollbackPlay
{
    RollbackPlayStep step = RollbackPlayStep::off;
    bool             is_host = false;
    LibretroHost*    core = nullptr;
    NetLinkPipe*     pipe = nullptr;
    NetGuestGame     game;                         // the room's; LINK CABLE: ours
    NetRollbackEnd   end = NetRollbackEnd::left;   // why (step ended; host: why the last guest's rounds ended)
    RollbackPlayInfo info;

    // The network thread's (under `lock`).
    std::mutex           lock;
    std::vector<uint8_t> inbox;             // [u32 size][packet]...
    bool                 inbox_full = false;
    bool                 peer_on = false;
    bool                 peer_changed = false;

    std::vector<uint8_t> taken;             // the inbox being read (swapped, so both keep their room)
    bool                 connected = false; // the other side can be reached
    std::vector<uint8_t> packet;            // one packet being written

    // The round.
    uint32_t         epoch = 0;
    LibretroRollback engine;
    bool             engine_made = false;
    RollbackSync     sync;
    uint32_t         acked = 0;             // of our inputs, what the other side has
    uint32_t         heard_frame = 0;       // the other side's frame, last heard
    uint8_t          other_depth = 0;
    bool             delay_mode = false;    // nothing is guessed any more
    std::vector<uint8_t> packed;            // host: the state going out
    size_t           packed_sent = 0;
    size_t           packed_got = 0;        // ...of it, what the guest said it has
    uint32_t         state_size = 0;
    NetRollbackReceive receive;             // guest
    uint64_t         step_ms = 0;           // when the step began
    uint64_t         resynced_ms = 0;       // the last drift (0 = none lately)
    uint32_t         drifts = 0;            // ...and how many lately
    bool             failed = false;        // the core failed in this round's last frame: rollback_play_update sees to it
    uint64_t         failed_ms = 0;         // the last time it did, here (0 = none lately)
    uint64_t         setup_hash = 0;        // the options and ports the round began with
    uint32_t         setup_wait = 0;        // updates until they are looked at again

    // LINK CABLE.
    bool                 cable = false;
    LibretroLinkSession* session = nullptr;
    CableConsole         console;           // the other player's
    NetGuestGame         wanted;            // host, finding: the guest's game
    std::vector<uint8_t> own_state;         // our console before the cable went in: back to it if no round is played
    uint64_t             searching_ms = 0;  // host: the last time the guest was told it still looks

    // The desync check, host: both sides' hashes by slot.
    uint32_t hash_frames[2][ROLLBACK_PLAY_HASHES] = {};
    uint64_t hashes[2][ROLLBACK_PLAY_HASHES] = {};
    bool     hash_there[2][ROLLBACK_PLAY_HASHES] = {};

    bool     reset_asked = false;           // RESET with the next pad
    bool     paused = false;                // host: it said so
    bool     host_paused = false;           // guest: the host said so
    uint64_t now_ms = 0;                    // rollback_play_update's, for the frame after it
    uint64_t sent_ms = 0;                   // the last inputs packet
    uint32_t sent_frame = 0;
    uint32_t clock_heard = 0;               // the other side's clock_ms, last heard
    uint64_t clock_heard_ms = 0;
    double   ping_ms = 0.0;                 // smoothed; 0 = none yet
    double   frame_cost_ns = 0.0;           // the core's frame, smoothed; 0 = none yet
    uint32_t tuned_frame = 0;               // when delay and depth were last picked

    // Guest: its own options and ports, to put back.
    std::vector<NetRollbackOption> own_options;
    std::vector<unsigned>          own_ports;
};

// The host's room is live and its game runs. False (logged) if the core can't
// (rollback_play_offered). `cable`: a LINK CABLE room (nullptr: ROLLBACK).
bool rollback_play_host_on(RollbackPlay* play, LibretroHost* core, NetLinkPipe* pipe, const NetGuestGame* game,
                           const RollbackPlayCable* cable, uint64_t now_ms);
// Our game runs and joins the host's. Before the core is said to the host
// (net_client_guest_send_core), so nothing the host sends is missed. `game` is
// the one that runs here.
bool rollback_play_guest_on(RollbackPlay* play, LibretroHost* core, NetLinkPipe* pipe, const NetGuestGame* game,
                            const RollbackPlayCable* cable, uint64_t now_ms);
// Over on this side: the other one is told (`reason`), the engine goes, a
// guest gets its options and ports back. The sink is empty once it returns.
void rollback_play_off(RollbackPlay* play, NetRollbackEnd reason);

// Whether this core can play by ROLLBACK: its state can be kept and sent.
bool rollback_play_offered(LibretroHost* core);
// ...and by LINK CABLE: `core` is console 0 of `session`.
bool rollback_play_cable_offered(LibretroLinkSession* session, LibretroHost* core);

// LINK CABLE, host: the guest's game while it is looked for (step finding),
// else nullptr; and what came of it: its path as the core gets it (out of its
// archive; "" for a core that runs without one), or that it isn't here, which
// ends it (game_missing).
const NetGuestGame* rollback_play_wanted_game(const RollbackPlay* play);
void rollback_play_game_found(RollbackPlay* play, const char* path, uint64_t now_ms);
void rollback_play_game_missing(RollbackPlay* play, uint64_t now_ms);

// Every loop, whether a frame is due or not: what arrived, what goes out.
void rollback_play_update(RollbackPlay* play, uint64_t now_ms);
// The port (0-based) this device's player is on while a guest and a host play
// together, or are about to; -1: nobody else plays. LINK CABLE: each one's own
// console, so its port 1.
int32_t rollback_play_port(const RollbackPlay* play);
// A frame is due, with `pads` (rollback_play_port's is ours): run, and our pad sent at once.
// `own`: run the core as always.
RollbackPlayFrame rollback_play_frame(RollbackPlay* play, const LibretroInputState* pads);

// Host: its game is paused, or not. The guest is told, and stands too.
void rollback_play_set_paused(RollbackPlay* play, bool paused);
// Host (LINK CABLE: either one, its own console): RESET, on both at the same
// frame. False when it isn't playing (the app resets the core as always).
bool rollback_play_reset(RollbackPlay* play);

// The two games are tied: no REWIND, state loads, FAST FORWARD, SLOW MOTION,
// run-ahead or console options of our own until it is over.
bool rollback_play_tied(const RollbackPlay* play);

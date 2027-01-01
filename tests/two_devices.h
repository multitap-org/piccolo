#pragma once

// Two devices playing by rollback in one process, for the tests of
// rollback_play.h: each with its own copy of a test core and its real link
// pipe, and a made-up network in between that delays, loses and shuffles the
// unreliable packets.

#include <cstdint>
#include <vector>

#include "rollback_play.h"

constexpr uint64_t TICK_MS = 16;

struct WirePacket
{
    uint32_t             arrives = 0;   // the tick
    std::vector<uint8_t> frame;
    bool                 fast = false;
};

struct Device
{
    LibretroHost host;
    RollbackPlay play;
    NetLinkPipe  pipe;
    std::vector<WirePacket> coming;     // to this device, in the order sent
    uint32_t     player = 0;
    uint32_t     ran = 0;               // frames of the round's engine shown
};

struct World
{
    Device*  devices[2] = {};           // the host, the guest
    uint32_t tick = 100;
    uint32_t latency = 2;               // ticks
    uint32_t jitter = 2;
    uint32_t loss = 10;                 // percent, of the unreliable ones
    uint32_t random = 12345;
    bool     hold = false;              // no frame runs (what is on the way arrives)
};

// A player's buttons, the same ones each time.
uint16_t buttons_at(uint32_t player, uint32_t tick);

// What a device's service does each poll: takes the pipe's batch, puts the
// sender's seat in, and the other's pipe gets it when it arrives.
void wire_send(World* world, uint32_t from);
void wire_arrive(World* world, uint32_t at);

// One loop of a device, and `ticks` of both.
void device_tick(World* world, uint32_t index);
void run(World* world, uint32_t ticks);

bool both_play(const World* world);
bool run_until_playing(World* world);
// The two games are in the same state (LINK CABLE: both consoles and the cable).
bool same_state(World* world);
// The same once both are at the same frame with every input in.
bool settle_same(World* world);

// The device's core won't take its next state back: the frame that goes back to
// it fails.
void refuse_next_load(Device* device);

// The services' peers: the guest's core taken, or gone.
void connect(World* world, bool on);

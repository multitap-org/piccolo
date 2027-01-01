// Two devices playing (two_devices.h).

#include "two_devices.h"

#include <cstdio>

#include "test_check.h"

static uint32_t next_random(World* world)
{
    world->random = world->random * 1664525u + 1013904223u;
    return world->random >> 8;
}

uint16_t buttons_at(uint32_t player, uint32_t tick)
{
    uint32_t span = tick / (3 + player * 2);
    uint32_t x = span * 2654435761u + player * 40503u;
    x ^= x >> 13;
    return static_cast<uint16_t>(x & 0x0FFFu);
}

void wire_send(World* world, uint32_t from)
{
    NetLinkPipeBatch* batch = net_link_pipe_take(&world->devices[from]->pipe);
    Device* to = world->devices[1 - from];
    for (uint32_t i = 0; i < batch->count; i++)
    {
        const NetLinkPipeEntry* entry = &batch->entries[i];
        check(entry->to == 1 - from, "a packet for the other device's seat");
        if (entry->fast && next_random(world) % 100 < world->loss)
        {
            continue;
        }
        WirePacket packet;
        packet.fast = entry->fast;
        packet.arrives = world->tick + world->latency + (entry->fast ? next_random(world) % (world->jitter + 1) : 0);
        const uint8_t* bytes = batch->bytes.data() + entry->offset;
        packet.frame.assign(bytes, bytes + entry->size);
        to->coming.push_back(packet);
    }
}

void wire_arrive(World* world, uint32_t at)
{
    Device* device = world->devices[at];
    for (size_t i = 0; i < device->coming.size();)
    {
        WirePacket* packet = &device->coming[i];
        if (packet->arrives > world->tick)
        {
            i++;
            continue;
        }
        uint16_t from = 0;
        uint16_t to = 0;
        const uint8_t* data = nullptr;
        size_t size = 0;
        bool read = packet->fast ? net_guest_read_netplay_fast(packet->frame.data(), packet->frame.size(), &from, &to, &data, &size)
                                 : net_guest_read_netplay_frame(packet->frame.data(), packet->frame.size(), &from, &to, &data, &size);
        check(read, "a frame the services would take");
        net_link_pipe_deliver(&device->pipe, static_cast<uint16_t>(1 - at), data, size);
        device->coming.erase(device->coming.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

void device_tick(World* world, uint32_t index)
{
    Device* device = world->devices[index];
    wire_arrive(world, index);
    rollback_play_update(&device->play, world->tick * TICK_MS);
    if (!world->hold)
    {
        LibretroInputState pads;
        int32_t port = rollback_play_port(&device->play);   // the player's, from then on (-1: alone, on port 1)
        pads.joypad_buttons[port < 0 ? 0 : port] = buttons_at(device->player, world->tick);
        RollbackPlayFrame frame = rollback_play_frame(&device->play, &pads);
        if (frame == RollbackPlayFrame::own)
        {
            libretro_host_set_input(&device->host, &pads);
            libretro_host_run_frame(&device->host);
        }
        device->ran += frame == RollbackPlayFrame::ran ? 1 : 0;
    }
    wire_send(world, index);
}

void run(World* world, uint32_t ticks)
{
    for (uint32_t i = 0; i < ticks; i++)
    {
        device_tick(world, 0);
        device_tick(world, 1);
        world->tick++;
    }
}

bool both_play(const World* world)
{
    return world->devices[0]->play.step == RollbackPlayStep::playing &&
           world->devices[1]->play.step == RollbackPlayStep::playing;
}

bool run_until_playing(World* world)
{
    for (uint32_t i = 0; i < 600 && !both_play(world); i++)
    {
        run(world, 1);
    }
    return both_play(world);
}

static bool state_of(Device* device, std::vector<uint8_t>* state)
{
    return device->play.console.running ? libretro_link_pair_snapshot(&device->play.console.pair, state)
                                        : libretro_host_serialize(&device->host, state);
}

bool same_state(World* world)
{
    std::vector<uint8_t> a;
    std::vector<uint8_t> b;
    return state_of(world->devices[0], &a) && state_of(world->devices[1], &b) && a == b;
}

static Device* g_refuses = nullptr;
static bool (*g_own_load)(const void* data, size_t size) = nullptr;

static bool refuse_once(const void* data, size_t size)
{
    (void)data;
    (void)size;
    g_refuses->host.core.retro_unserialize = g_own_load;
    return false;
}

void refuse_next_load(Device* device)
{
    g_refuses = device;
    g_own_load = device->host.core.retro_unserialize;
    device->host.core.retro_unserialize = refuse_once;
}

// Both at the same frame with every input in: the same game?
bool settle_same(World* world)
{
    RollbackPlay* a = &world->devices[0]->play;
    RollbackPlay* b = &world->devices[1]->play;
    world->hold = true;
    run(world, 60);
    world->hold = false;
    // The one behind runs up to the other: its inputs are all here.
    for (uint32_t i = 0; i < 64 && both_play(world) && a->engine.frame != b->engine.frame; i++)
    {
        bool first = a->engine.frame < b->engine.frame;
        if (libretro_rollback_advance(first ? &a->engine : &b->engine) != RollbackAdvance::ran)
        {
            break;
        }
    }
    if (!both_play(world) || a->engine.frame != b->engine.frame)
    {
        std::printf("     host at frame %u, guest at %u\n", a->engine.frame, b->engine.frame);
        return false;
    }
    return libretro_rollback_correct(&a->engine) && libretro_rollback_correct(&b->engine) && same_state(world);
}

void connect(World* world, bool on)
{
    uint16_t guest = on ? 1 : NET_LINK_PIPE_OFF;
    uint16_t host = on ? static_cast<uint16_t>(NET_GUEST_NETPLAY_HOST) : NET_LINK_PIPE_OFF;
    net_link_pipe_reconcile(&world->devices[0]->pipe, &guest, 1);
    net_link_pipe_reconcile(&world->devices[1]->pipe, &host, 1);
}

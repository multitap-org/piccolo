// Checks rollback_play.h: two devices playing the same game by ROLLBACK, each
// with its own copy of the test core (its state mixes both ports' buttons
// every frame, so any input applied to the wrong frame changes it), its real
// link pipe, and a made-up network in between that delays, loses and shuffles
// the unreliable packets:
//   - the state goes to the guest, both play and end the same; RESET on both;
//     the host's pause; the ping, the delay;
//   - options changed on the host reach the guest, and come back after;
//   - a desync is repaired, then delay mode, then it ends;
//   - another game, a guest that leaves and another that comes;
//   - the guest's save file is never the host's.
//
// Usage: piccolo_rollback_play_test <test core> <scratch folder>
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "host_fs.h"
#include "host_log.h"
#include "rollback_play.h"
#include "test_check.h"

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

static uint32_t next_random(World* world)
{
    world->random = world->random * 1664525u + 1013904223u;
    return world->random >> 8;
}

static uint16_t buttons_at(uint32_t player, uint32_t tick)
{
    uint32_t span = tick / (3 + player * 2);
    uint32_t x = span * 2654435761u + player * 40503u;
    x ^= x >> 13;
    return static_cast<uint16_t>(x & 0x0FFFu);
}

// What a device's service does each poll: takes the pipe's batch, puts the
// sender's seat in, and the other's pipe gets it when it arrives.
static void wire_send(World* world, uint32_t from)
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

static void wire_arrive(World* world, uint32_t at)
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

static void device_tick(World* world, uint32_t index)
{
    Device* device = world->devices[index];
    wire_arrive(world, index);
    rollback_play_update(&device->play, world->tick * TICK_MS);
    if (!world->hold)
    {
        LibretroInputState pads;
        pads.joypad_buttons[0] = buttons_at(device->player, world->tick);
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

static void run(World* world, uint32_t ticks)
{
    for (uint32_t i = 0; i < ticks; i++)
    {
        device_tick(world, 0);
        device_tick(world, 1);
        world->tick++;
    }
}

static bool both_play(const World* world)
{
    return world->devices[0]->play.step == RollbackPlayStep::playing &&
           world->devices[1]->play.step == RollbackPlayStep::playing;
}

static bool run_until_playing(World* world)
{
    for (uint32_t i = 0; i < 600 && !both_play(world); i++)
    {
        run(world, 1);
    }
    return both_play(world);
}

static bool same_state(World* world)
{
    std::vector<uint8_t> a;
    std::vector<uint8_t> b;
    return libretro_host_serialize(&world->devices[0]->host, &a) && libretro_host_serialize(&world->devices[1]->host, &b) &&
           a == b;
}

// Both at the same frame with every input in: the same game?
static bool settle_same(World* world)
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
        if (!libretro_rollback_advance(first ? &a->engine : &b->engine))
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

// The services' peers: the guest's core taken, or gone.
static void connect(World* world, bool on)
{
    uint16_t guest = on ? 1 : NET_LINK_PIPE_OFF;
    uint16_t host = on ? static_cast<uint16_t>(NET_GUEST_NETPLAY_HOST) : NET_LINK_PIPE_OFF;
    net_link_pipe_reconcile(&world->devices[0]->pipe, &guest, 1);
    net_link_pipe_reconcile(&world->devices[1]->pipe, &host, 1);
}

static NetGuestGame game_of(uint32_t crc)
{
    NetGuestGame game;
    net_guest_game_set(&game, crc, 4096, "Test");
    return game;
}

static void join(World* world, uint32_t guest_crc)
{
    NetGuestGame game = game_of(guest_crc);
    Device* guest = world->devices[1];
    guest->coming.clear();
    world->devices[0]->coming.clear();
    check(rollback_play_guest_on(&guest->play, &guest->host, &guest->pipe, &game, world->tick * TICK_MS), "the guest's side on");
    connect(world, true);
}

static void leave(World* world)
{
    rollback_play_off(&world->devices[1]->play, NetRollbackEnd::left);
    run(world, 10);
    connect(world, false);
    run(world, 2);
}

static std::string option_value(Device* device, const char* key)
{
    const char* value = libretro_options_get(&device->host.options, key);
    return value != nullptr ? value : "";
}

static void test_play(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    NetGuestGame game = game_of(7);
    check(rollback_play_offered(&host->host), "the test core can play by ROLLBACK");
    check(rollback_play_host_on(&host->play, &host->host, &host->pipe, &game, world->tick * TICK_MS), "the host's side on");
    run(world, 50);
    check(host->play.step == RollbackPlayStep::alone && !rollback_play_tied(&host->play), "the host plays alone meanwhile");
    check(!rollback_play_reset(&host->play), "RESET is the app's while alone");

    // An option of the host's, for the guest to take.
    const LibretroOption* option = nullptr;
    for (size_t i = 0; i < host->host.options.options.size() && option == nullptr; i++)
    {
        option = host->host.options.options[i].values.size() > 1 ? &host->host.options.options[i] : nullptr;
    }
    check(option != nullptr, "the test core has an option to change");
    std::string key = option != nullptr ? option->key : "";
    std::string guest_value = option_value(guest, key.c_str());
    std::string host_value;
    for (size_t i = 0; option != nullptr && i < option->values.size(); i++)
    {
        host_value = option->values[i] != guest_value ? option->values[i] : host_value;
    }
    check(libretro_options_set(&host->host.options, key.c_str(), host_value.c_str()), "the host's option");

    join(world, 7);
    check(rollback_play_tied(&guest->play) && guest->host.saves_off, "the guest's game is the host's now");
    check(run_until_playing(world), "the state goes over and both play");
    check(option_value(guest, key.c_str()) == host_value, "the guest runs with the host's options");
    run(world, 600);
    check(both_play(world) && host->play.engine.frame > 500 && guest->play.engine.frame > 500, "ten seconds played");
    check(host->play.info.resyncs == 0 && guest->play.info.resyncs == 0, "no desync");
    check(guest->play.engine.stats.rollbacks > 0, "it did guess and go back");
    std::printf("played: host frame %u (%llu rollbacks, %llu stalls), guest frame %u (%llu, %llu), ping %u and %u ms, delay %u and %u\n",
                host->play.engine.frame, static_cast<unsigned long long>(host->play.engine.stats.rollbacks),
                static_cast<unsigned long long>(host->play.engine.stats.stalls), guest->play.engine.frame,
                static_cast<unsigned long long>(guest->play.engine.stats.rollbacks),
                static_cast<unsigned long long>(guest->play.engine.stats.stalls), host->play.info.ping_ms,
                guest->play.info.ping_ms, host->play.info.delay, guest->play.info.delay);
    check(host->play.info.ping_ms >= 60 && host->play.info.ping_ms <= 140, "the ping is measured");
    check(settle_same(world), "both end the same");

    check(rollback_play_reset(&host->play) && !rollback_play_reset(&guest->play), "RESET is the host's");
    run(world, 200);
    check(host->play.info.resyncs == 0 && settle_same(world), "RESET happens on both at the same frame");

    // Paused by the host: the guest is told, and stands within its depth.
    rollback_play_set_paused(&host->play, true);
    uint32_t paused_at = host->play.engine.frame;
    for (uint32_t i = 0; i < 100; i++)
    {
        wire_arrive(world, 0);
        rollback_play_update(&host->play, world->tick * TICK_MS);
        wire_send(world, 0);
        device_tick(world, 1);
        world->tick++;
    }
    check(guest->play.host_paused && host->play.engine.frame == paused_at && guest->play.engine.frame <= paused_at + 20,
          "the host's pause stands the guest too");
    rollback_play_set_paused(&host->play, false);
    run(world, 120);
    check(!guest->play.host_paused && host->play.engine.frame > paused_at + 80 && settle_same(world), "and they go on");

    // Another option while playing: a new round, not a desync.
    uint32_t epoch = host->play.epoch;
    check(libretro_options_set(&host->host.options, key.c_str(), guest_value.c_str()), "the host changes it back");
    run(world, 200);
    check(host->play.epoch == epoch + 1 && host->play.info.resyncs == 0 && both_play(world) &&
              option_value(guest, key.c_str()) == guest_value && settle_same(world),
          "an option changed while playing starts a new round");
    libretro_options_set(&host->host.options, key.c_str(), host_value.c_str());
    run(world, 200);

    leave(world);
    check(option_value(guest, key.c_str()) == guest_value, "the guest's own options are back");
    check(guest->play.step == RollbackPlayStep::off && guest->host.saves_off, "its game is still the host's");
    check(host->play.step == RollbackPlayStep::alone && host->play.end == NetRollbackEnd::left && !rollback_play_tied(&host->play),
          "the host goes on alone");
    libretro_options_set(&host->host.options, key.c_str(), guest_value.c_str());
}

// The guest's game off its track, as a core that isn't deterministic would.
// Settled first: with a pad still to come, going back to an older state would
// put it right again.
static void disturb(World* world)
{
    check(settle_same(world), "the same until it is disturbed");
    Device* device = world->devices[1];
    std::vector<uint8_t> state;
    libretro_host_serialize(&device->host, &state);
    for (size_t i = 0; i < state.size(); i++)
    {
        state[i] = static_cast<uint8_t>(state[i] ^ 0x55u);
    }
    libretro_host_unserialize(&device->host, state.data(), state.size());
}

static void test_drift(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    join(world, 7);
    check(run_until_playing(world), "drift: they play");
    run(world, 100);
    disturb(world);
    run(world, 300);
    check(both_play(world) && host->play.info.resyncs == 1 && host->play.info.depth > 0, "drift: a new round repairs it");
    check(settle_same(world), "drift: the same again");
    disturb(world);
    run(world, 300);
    check(both_play(world) && host->play.info.resyncs == 2 && host->play.delay_mode && guest->play.delay_mode &&
              host->play.info.depth == 0,
          "drift: a second one soon after plays on without guessing");
    check(host->play.info.delay >= 3 && settle_same(world), "drift: delay mode ends the same, the pads waiting for the ping");
    uint64_t rollbacks = host->play.engine.stats.rollbacks + guest->play.engine.stats.rollbacks;
    check(rollbacks == 0, "drift: nothing guessed");
    disturb(world);
    run(world, 300);
    check(host->play.step == RollbackPlayStep::alone && guest->play.step == RollbackPlayStep::ended &&
              guest->play.end == NetRollbackEnd::out_of_sync && !rollback_play_tied(&guest->play),
          "drift: a third one ends it");
    leave(world);
}

static void test_refusals(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    join(world, 8);
    run(world, 30);
    check(guest->play.step == RollbackPlayStep::ended && guest->play.end == NetRollbackEnd::other_game &&
              host->play.step == RollbackPlayStep::alone,
          "another game is refused");
    leave(world);

    join(world, 7);
    check(run_until_playing(world), "a guest after another plays");
    run(world, 100);
    connect(world, false);   // gone without a word
    run(world, 5);
    check(host->play.step == RollbackPlayStep::alone && guest->play.step == RollbackPlayStep::ended,
          "a lost connection ends it on both");
    leave(world);

    join(world, 7);
    check(run_until_playing(world), "and again");
    rollback_play_off(&host->play, NetRollbackEnd::left);
    run(world, 10);
    check(guest->play.step == RollbackPlayStep::ended && guest->play.end == NetRollbackEnd::left, "the host's end reaches the guest");
    leave(world);
}

// The save RAM of a device's core, its first byte set.
static void set_save(Device* device, uint8_t value)
{
    uint8_t* ram = static_cast<uint8_t*>(device->host.core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
    check(ram != nullptr, "the test core has save RAM");
    if (ram != nullptr)
    {
        ram[0] = value;
    }
}

static uint8_t saved_byte(const std::string* path)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    uint8_t value = 0;
    if (host_fs_read_file(path->c_str(), &data, &size) && size > 0)
    {
        value = data[0];
    }
    delete[] data;
    return value;
}

static void test_saves(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    check(!guest->host.memory_files.empty(), "the guest's game has a save file");
    if (guest->host.memory_files.empty())
    {
        return;
    }
    std::string path = guest->host.memory_files[0].path;
    NetGuestGame game = game_of(7);
    check(rollback_play_host_on(&host->play, &host->host, &host->pipe, &game, world->tick * TICK_MS), "saves: the host's side on");
    set_save(host, 11);
    set_save(guest, 22);
    join(world, 7);
    check(saved_byte(&path) == 22, "the guest's own save is written before the host's game comes");
    check(run_until_playing(world), "saves: they play");
    const uint8_t* ram = static_cast<const uint8_t*>(guest->host.core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
    check(ram != nullptr && ram[0] == 11, "the guest plays with the host's save");
    leave(world);
    libretro_host_save_memory(&guest->host);
    check(saved_byte(&path) == 22, "and never writes it over its own");
    rollback_play_off(&host->play, NetRollbackEnd::left);
}

static bool load(Device* device, const char* core, const std::string* folder, const std::string* content)
{
    static std::string saves[2];   // (the config points at it)
    saves[device->player] = *folder;
    host_fs_make_directories(folder->c_str());
    LibretroHostConfig config;
    config.saves_directory = saves[device->player].c_str();
    return libretro_host_load_core(&device->host, core, &config) && libretro_host_load_game(&device->host, content->c_str()) &&
           net_link_pipe_create(&device->pipe);
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf("FAIL usage: piccolo_rollback_play_test <test core> <scratch folder>\n");
        return 1;
    }
    host_log_set_min_level(LogLevel::info);
    std::string scratch = argv[2];
    host_fs_make_directories(scratch.c_str());

    // Two instances need two files: a core is one global instance per library.
    uint8_t* core = nullptr;
    size_t core_size = 0;
    std::string name = host_fs_file_name(argv[1]);
    std::string copy = scratch + "/second_" + name;
    check(host_fs_read_file(argv[1], &core, &core_size) && host_fs_write_file(copy.c_str(), core, core_size), "second copy written");
    delete[] core;
    std::string content = scratch + "/game.bin";
    check(host_fs_write_file(content.c_str(), reinterpret_cast<const uint8_t*>("MULTITAP game"), 13), "the game's file");

    World* world = new World();
    world->devices[0] = new Device();
    world->devices[1] = new Device();
    world->devices[1]->player = 1;
    std::string folders[2] = {scratch + "/host", scratch + "/guest"};
    check(load(world->devices[0], argv[1], &folders[0], &content), "the host's core and game");
    check(load(world->devices[1], copy.c_str(), &folders[1], &content), "the guest's");
    if (g_test_failures == 0)
    {
        test_saves(world);   // (first: the guest's saves stay off once the host's game came)
        test_play(world);
        test_drift(world);
        test_refusals(world);
    }
    for (uint32_t i = 0; i < 2; i++)
    {
        rollback_play_off(&world->devices[i]->play, NetRollbackEnd::left);
        libretro_host_unload_game(&world->devices[i]->host);
        libretro_host_unload_core(&world->devices[i]->host);
        net_link_pipe_destroy(&world->devices[i]->pipe);
        delete world->devices[i];
    }
    delete world;
    return test_result("rollback play");
}

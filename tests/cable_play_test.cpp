// Checks LINK CABLE netplay (rollback_play.h with a RollbackPlayCable): two
// devices, each with its own game of the test link core running, its own save
// and its own options, over the made-up network of two_devices.h. Each device
// ends up running both consoles:
//   - the guest's game is looked for on the host, which plays on meanwhile;
//     one that isn't there ends it and the guest's game goes on as it was;
//   - each player's console goes on from its own state, save and options on
//     both devices, words cross the cable, and both devices end the same;
//   - RESET is each player's own console's; an option changed by either player
//     starts a new round;
//   - a desync is repaired, then delay mode, then it ends and each plays on alone;
//   - a core that fails gets a new round, and when it fails again it ends;
//   - a guest gone in the middle of the start leaves the host's game as it was;
//   - nothing of the other player stays in this device's files.
//
// Usage: piccolo_cable_play_test <test link core> <scratch folder>
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "host_fs.h"
#include "host_log.h"
#include "libretro_link_session.h"
#include "rollback_play.h"
#include "test_check.h"
#include "two_devices.h"

constexpr const char* SALT = "test_link_salt";

// What each device has of its own.
struct Own
{
    LibretroLinkSession session;
    std::string         folder;     // its saves
    RollbackPlayCable   cable;
    NetGuestGame        game;
};

static Own g_own[2];

static uint8_t* memory_of(LibretroHost* host, unsigned id)
{
    return static_cast<uint8_t*>(host->core.retro_get_memory_data(id));
}

static uint32_t words_got(LibretroHost* host)
{
    uint32_t words = 0;
    std::memcpy(&words, memory_of(host, RETRO_MEMORY_SYSTEM_RAM), sizeof(words));
    return words;
}

static std::string salt_of(LibretroHost* host)
{
    const char* value = libretro_options_get(&host->options, SALT);
    return value != nullptr ? value : "";
}

static uint32_t files_in(const std::string* folder)
{
    std::vector<HostFsEntry> entries;
    uint32_t files = 0;
    if (host_fs_is_directory(folder->c_str()) && host_fs_list_entries(folder->c_str(), &entries))
    {
        for (size_t i = 0; i < entries.size(); i++)
        {
            files += entries[i].is_directory ? 0u : 1u;
        }
    }
    return files;
}

// The device plays alone, its own game running and nobody on its cable.
static bool plays_alone(World* world, uint32_t index)
{
    Device* device = world->devices[index];
    return !rollback_play_tied(&device->play) && !device->play.console.running &&
           !libretro_link_session_has_follower(&g_own[index].session) && !libretro_host_linked(&device->host) &&
           files_in(&g_own[index].cable.folder) == 0;
}

static void host_on(World* world)
{
    Device* host = world->devices[0];
    check(rollback_play_host_on(&host->play, &host->host, &host->pipe, &g_own[0].game, &g_own[0].cable, world->tick * TICK_MS),
          "the host's side on");
}

static void join(World* world)
{
    Device* guest = world->devices[1];
    guest->coming.clear();
    world->devices[0]->coming.clear();
    check(rollback_play_guest_on(&guest->play, &guest->host, &guest->pipe, &g_own[1].game, &g_own[1].cable,
                                 world->tick * TICK_MS),
          "the guest's side on");
    connect(world, true);
}

static void leave(World* world)
{
    rollback_play_off(&world->devices[1]->play, NetRollbackEnd::left);
    run(world, 10);
    connect(world, false);
    run(world, 2);
}

// Until the host was told the guest's game, and it is found.
static bool run_until_found(World* world)
{
    RollbackPlay* play = &world->devices[0]->play;
    for (uint32_t i = 0; i < 100 && rollback_play_wanted_game(play) == nullptr; i++)
    {
        run(world, 1);
    }
    const NetGuestGame* wanted = rollback_play_wanted_game(play);
    if (wanted == nullptr || !net_guest_game_same(wanted, &g_own[1].game))
    {
        return false;
    }
    rollback_play_game_found(play, "", world->tick * TICK_MS);
    return true;
}

static bool start(World* world)
{
    join(world);
    return run_until_found(world) && run_until_playing(world);
}

static void test_missing(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    join(world);
    run(world, 20);
    check(rollback_play_wanted_game(&host->play) != nullptr && !rollback_play_tied(&host->play) &&
              guest->play.step == RollbackPlayStep::waiting && !rollback_play_tied(&guest->play),
          "both play on while the guest's game is looked for");
    run(world, 1200);
    check(guest->play.step == RollbackPlayStep::waiting, "a long search isn't taken for a host that doesn't answer");
    rollback_play_game_missing(&host->play, world->tick * TICK_MS);
    run(world, 20);
    check(host->play.step == RollbackPlayStep::alone && guest->play.step == RollbackPlayStep::ended &&
              guest->play.end == NetRollbackEnd::game_missing && plays_alone(world, 0) && plays_alone(world, 1),
          "a game the host doesn't have ends it, and the guest is told");
    leave(world);
}

static void test_play(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    join(world);
    check(run_until_found(world), "the host is told the guest's game");
    check(run_until_playing(world), "both consoles go over and both play");
    check(rollback_play_tied(&host->play) && rollback_play_tied(&guest->play), "both are tied");
    LibretroHost* consoles[2][2] = {{&host->host, host->play.console.host}, {guest->play.console.host, &guest->host}};
    bool saves = true;
    bool salts = true;
    for (uint32_t device = 0; device < 2; device++)
    {
        for (uint32_t player = 0; player < 2 && consoles[device][player] != nullptr; player++)
        {
            saves = saves && memory_of(consoles[device][player], RETRO_MEMORY_SAVE_RAM)[0] == 11 * (player + 1);
            salts = salts && salt_of(consoles[device][player]) == std::to_string(player + 1);
        }
    }
    check(saves, "each console has its player's save on both devices");
    check(salts, "and its player's options");

    run(world, 600);
    check(both_play(world) && host->play.engine.frame > 500 && guest->play.engine.frame > 500, "ten seconds played");
    check(host->play.info.resyncs == 0 && guest->play.info.resyncs == 0, "no desync");
    check(guest->play.engine.stats.rollbacks > 0 && host->play.engine.stats.rollbacks > 0, "both did guess and go back");
    check(settle_same(world), "both devices end the same");
    check(words_got(&host->host) > 0 && words_got(&guest->host) > 0, "words crossed the cable both ways");
    std::printf("played: host frame %u (%llu rollbacks), guest frame %u (%llu)\n", host->play.engine.frame,
                static_cast<unsigned long long>(host->play.engine.stats.rollbacks), guest->play.engine.frame,
                static_cast<unsigned long long>(guest->play.engine.stats.rollbacks));

    // (A RESET clears the test core's RAM: its words start again.)
    uint32_t kept = words_got(&host->host);
    check(rollback_play_reset(&guest->play), "RESET: the guest may, its own console");
    run(world, 30);
    check(host->play.info.resyncs == 0 && settle_same(world) && words_got(&guest->host) < kept && words_got(&host->host) >= kept,
          "RESET: the guest's console alone, on both devices");
    check(rollback_play_reset(&host->play), "RESET: the host its own");
    run(world, 30);
    check(host->play.info.resyncs == 0 && settle_same(world) && words_got(&host->host) < kept, "RESET: on both too");

    for (uint32_t i = 0; i < 2; i++)
    {
        Device* device = world->devices[i];
        uint32_t epoch = host->play.epoch;
        check(libretro_options_set(&device->host.options, SALT, "0"), "an option changed");
        run(world, 200);
        check(host->play.epoch == epoch + 1 && host->play.info.resyncs == 0 && both_play(world) &&
                  salt_of(world->devices[1 - i]->play.console.host) == "0" &&
                  salt_of(&world->devices[1 - i]->host) == (i == 0 ? "2" : "0") && settle_same(world),
              "an option changed while playing starts a new round, for that player's console only");
    }
    libretro_options_set(&host->host.options, SALT, "1");
    libretro_options_set(&guest->host.options, SALT, "2");
    run(world, 200);

    memory_of(&guest->host, RETRO_MEMORY_SAVE_RAM)[0] = 23;   // the guest's game saves...
    leave(world);
    check(guest->play.step == RollbackPlayStep::off && plays_alone(world, 0) && plays_alone(world, 1), "each plays on alone");
    check(memory_of(&host->host, RETRO_MEMORY_SAVE_RAM)[0] == 11, "with the host's save still its own");
    check(memory_of(&guest->host, RETRO_MEMORY_SAVE_RAM)[0] == 23 && !guest->host.saves_off, "and the guest's what it played");
    libretro_host_save_memory(&host->host);
    libretro_host_save_memory(&guest->host);
    memory_of(&guest->host, RETRO_MEMORY_SAVE_RAM)[0] = 22;
}

// The guest's own console off its track.
static void disturb(World* world)
{
    check(settle_same(world), "the same until it is disturbed");
    uint8_t* ram = memory_of(&world->devices[1]->host, RETRO_MEMORY_SYSTEM_RAM);
    for (uint32_t i = 16; i < 48; i++)
    {
        ram[i] = static_cast<uint8_t>(ram[i] ^ 0x55u);
    }
}

static void test_drift(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    check(start(world), "drift: they play");
    run(world, 100);
    disturb(world);
    run(world, 300);
    check(both_play(world) && host->play.info.resyncs == 1 && host->play.info.depth > 0 && settle_same(world),
          "drift: a new round repairs it");
    disturb(world);
    run(world, 300);
    check(both_play(world) && host->play.info.resyncs == 2 && host->play.delay_mode && guest->play.delay_mode &&
              settle_same(world),
          "drift: a second one plays on without guessing");
    disturb(world);
    run(world, 300);
    check(host->play.step == RollbackPlayStep::alone && guest->play.step == RollbackPlayStep::ended &&
              guest->play.end == NetRollbackEnd::out_of_sync && plays_alone(world, 0) && plays_alone(world, 1),
          "drift: a third one ends it, and each plays on alone");
    leave(world);
}

// A core that fails on device `index`.
static void test_failure(World* world, uint32_t index)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    Device* fails = world->devices[index];
    check(start(world), "failure: they play");
    run(world, 100);
    uint32_t epoch = host->play.epoch;
    refuse_next_load(fails);
    run(world, 300);
    check(both_play(world) && host->play.epoch == epoch + 1 && fails->play.info.resyncs == 1 && settle_same(world),
          "failure: a new round, and both play on the same");
    refuse_next_load(fails);
    run(world, 300);
    check(host->play.step == RollbackPlayStep::alone && guest->play.step == RollbackPlayStep::ended &&
              guest->play.end == NetRollbackEnd::out_of_sync && plays_alone(world, 0) && plays_alone(world, 1),
          "failure: a second one soon after ends it, and each plays on alone");
    leave(world);
}

static void test_cut_start(World* world)
{
    Device* host = world->devices[0];
    Device* guest = world->devices[1];
    // At each point of the start, a tick later every time.
    for (uint32_t ticks = 0; ticks < 24; ticks++)
    {
        join(world);
        check(run_until_found(world), "cut: the guest's game is found");
        run(world, ticks);
        connect(world, false);   // gone without a word
        run(world, 5);
        check(host->play.step == RollbackPlayStep::alone && plays_alone(world, 0) && plays_alone(world, 1),
              "cut: each plays on alone");
        check(memory_of(&host->host, RETRO_MEMORY_SAVE_RAM)[0] == 11 && memory_of(&guest->host, RETRO_MEMORY_SAVE_RAM)[0] == 22,
              "cut: with its own save");
        leave(world);
    }
    check(start(world), "and another guest plays after them all");
    run(world, 60);
    check(settle_same(world), "the same on both");
    rollback_play_off(&host->play, NetRollbackEnd::left);
    run(world, 10);
    check(guest->play.step == RollbackPlayStep::ended && guest->play.end == NetRollbackEnd::left && plays_alone(world, 1),
          "the host's end reaches the guest");
    leave(world);
}

static bool load(World* world, uint32_t index, const char* core, const std::string* scratch)
{
    Device* device = world->devices[index];
    Own* own = &g_own[index];
    own->folder = *scratch + (index == 0 ? "/host" : "/guest");
    own->cable.session = &own->session;
    own->cable.folder = own->folder + "/link-guest";
    net_guest_game_set(&own->game, 7 + index, 4096, index == 0 ? "Red" : "Blue");
    host_fs_make_directories(own->folder.c_str());
    // What a crash left: the app cleans it as it starts.
    std::string left = own->cable.folder + "/left/save.srm";
    check(host_fs_write_file(left.c_str(), "x", 1) && host_fs_exists(left.c_str()),
          "a copy left by a crash");
    cable_console_clean(own->cable.folder.c_str());
    check(!host_fs_exists(left.c_str()), "...is deleted at the next start");
    if (!libretro_link_session_create(&own->session) || !net_link_pipe_create(&device->pipe))
    {
        return false;
    }
    device->host.link = &own->session;
    std::string salt = std::to_string(index + 1);
    LibretroOptionValue option;
    option.key = SALT;
    option.value = salt.c_str();
    LibretroHostConfig config;
    config.saves_directory = own->folder.c_str();
    config.saved_options = &option;
    config.saved_option_count = 1;
    if (!libretro_host_load_core(&device->host, core, &config) || !libretro_host_load_game(&device->host, nullptr))
    {
        return false;
    }
    memory_of(&device->host, RETRO_MEMORY_SAVE_RAM)[0] = static_cast<uint8_t>(11 * (index + 1));
    return true;
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf("FAIL usage: piccolo_cable_play_test <test link core> <scratch folder>\n");
        return 1;
    }
    host_log_set_min_level(LogLevel::warning);
    std::string scratch = argv[2];
    host_fs_make_directories(scratch.c_str());
    std::string copy = scratch + "/second_" + host_fs_file_name(argv[1]);   // a core is one instance per file
    check(host_fs_copy(argv[1], copy.c_str()), "second copy written");

    World* world = new World();
    world->devices[0] = new Device();
    world->devices[1] = new Device();
    world->devices[1]->player = 1;
    check(load(world, 0, argv[1], &scratch), "the host's core and game");
    check(load(world, 1, copy.c_str(), &scratch), "the guest's");
    if (g_test_failures == 0)
    {
        host_on(world);
        run(world, 50);
        check(rollback_play_cable_offered(&g_own[0].session, &world->devices[0]->host), "the core can play so");
        check(plays_alone(world, 0), "the host plays alone meanwhile");
        test_missing(world);
        test_play(world);
        test_drift(world);
        test_failure(world, 0);
        test_failure(world, 1);
        test_cut_start(world);
    }
    for (uint32_t i = 0; i < 2; i++)
    {
        Device* device = world->devices[i];
        rollback_play_off(&device->play, NetRollbackEnd::left);
        libretro_host_unload_game(&device->host);
        libretro_host_unload_core(&device->host);
        net_link_pipe_destroy(&device->pipe);
        libretro_link_session_destroy(&g_own[i].session);
        delete device;
    }
    delete world;
    return test_result("cable play");
}

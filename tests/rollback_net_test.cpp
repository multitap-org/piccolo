// ROLLBACK over the real network, on loopback: two devices as the app sets
// them up, a host (NetService) with a ROLLBACK room listed on the LAN and a
// guest (NetClientService) that asks to join it, each with its own copy of
// the test core. The guest's core is taken, the host's state goes over the
// link, both play for a few seconds in real time with their network threads
// running, and at the same frame both games are the same.
//
// The rules of play themselves (loss, desyncs, options, pause...) are in
// rollback_play_test.cpp, on a made-up network.
//
// With "cable" it is a LINK CABLE room: each its own game of the test link core,
// both consoles on both devices.
//
// Usage: piccolo_rollback_net_test <test core> <scratch folder> [cable]
// Exit code 0 = all checks passed. Each failure is printed.

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "host_fs.h"
#include "host_log.h"
#include "libretro_link_session.h"
#include "net_client_service.h"
#include "net_service.h"
#include "rollback_play.h"
#include "test_check.h"

constexpr uint32_t TICK_MS = 16;
constexpr uint32_t PLAYED_FRAMES = 240;
constexpr uint32_t GUEST_CRC = 8;   // LINK CABLE: its own game

struct Player
{
    LibretroHost host;
    RollbackPlay play;
    NetLinkPipe* pipe = nullptr;   // its service's
    std::string  folder;
    LibretroLinkSession session;   // LINK CABLE's
    RollbackPlayCable   cable;
};

struct Room
{
    NetService*       host = nullptr;
    NetClientService* guest = nullptr;
    Player*           players[2] = {};
    NetGuestCore      core;
    bool              asked = false;
    bool              seated = false;    // guest: the room came
    bool              core_ok = false;
    bool              closed = false;
    NetGuestNetplayRoom info;            // what the guest was told
    uint32_t          tick = 0;
    bool              hold = false;      // no frame runs
    bool              cable = false;     // a LINK CABLE room
};

static uint64_t now_ms()
{
    std::chrono::steady_clock::duration now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

static uint16_t buttons_at(uint32_t player, uint32_t tick)
{
    uint32_t x = (tick / (3 + player * 2)) * 2654435761u + player * 40503u;
    x ^= x >> 13;
    return static_cast<uint16_t>(x & 0x0FFFu);
}

static NetDeviceInfo piccolo_device(const char* name)
{
    NetDeviceInfo info;
    net_device_info_set_name(&info, name);
    info.kind = NetAppKind::piccolo;
    info.offers = NET_CAPS_ALL;
    info.uses = NET_CAPS_ALL;
    return info;
}

// The host's user accepts the ask.
static void host_events(Room* room)
{
    net_service_lock(room->host);
    NetAccessEvent event;
    while (net_service_next(room->host, &event))
    {
        if (event.type != NetAccessEventType::guest_asking)
        {
            continue;
        }
        const NetAccessPeer* asking = net_access_guest_asking(&room->host->access, event.peer);
        room->asked = asking != nullptr && net_access_guest_answer(&room->host->access, event.peer, asking->key, true);
    }
    net_service_unlock(room->host);
}

static void guest_events(Room* room)
{
    net_client_service_lock(room->guest);
    NetClientEvent event;
    while (net_client_service_next(room->guest, &event))
    {
        if (event.type == NetClientEventType::netplay_room)
        {
            room->seated = true;
            room->info = event.netplay_room;
            check(net_client_guest_send_core(&room->guest->client, &room->core), "the guest says its core");
        }
        else if (event.type == NetClientEventType::netplay_core_ok)
        {
            room->core_ok = true;
        }
        else if (event.type == NetClientEventType::closed || event.type == NetClientEventType::refused)
        {
            room->closed = true;
        }
    }
    net_client_service_unlock(room->guest);
}

static void tick(Room* room)
{
    host_events(room);
    guest_events(room);
    for (uint32_t i = 0; i < 2; i++)
    {
        Player* player = room->players[i];
        rollback_play_update(&player->play, now_ms());
        if (room->hold)
        {
            continue;
        }
        LibretroInputState pads;
        int32_t port = rollback_play_port(&player->play);   // the player's, from then on (-1: alone, on port 1)
        pads.joypad_buttons[port < 0 ? 0 : port] = buttons_at(i, room->tick);
        if (rollback_play_frame(&player->play, &pads) == RollbackPlayFrame::own)
        {
            libretro_host_set_input(&player->host, &pads);
            libretro_host_run_frame(&player->host);
        }
    }
    RollbackPlay* host = &room->players[0]->play;
    if (rollback_play_wanted_game(host) != nullptr)
    {
        check(rollback_play_wanted_game(host)->crc == GUEST_CRC, "the host is told the guest's game");
        rollback_play_game_found(host, "", now_ms());
    }
    room->tick++;
    std::this_thread::sleep_for(std::chrono::milliseconds(TICK_MS));
}

static bool both_play(const Room* room)
{
    return room->players[0]->play.step == RollbackPlayStep::playing && room->players[1]->play.step == RollbackPlayStep::playing;
}

static bool both_past(const Room* room, uint32_t frame)
{
    return both_play(room) && room->players[0]->play.engine.frame >= frame && room->players[1]->play.engine.frame >= frame;
}

static bool open_room(Room* room, const std::string* scratch)
{
    NetKeypair host_key;
    net_keypair_generate(&host_key);
    NetDeviceInfo host_info = piccolo_device("LIVING ROOM");
    std::string trust = *scratch + "/host_devices.cfg";
    host_fs_remove_file(trust.c_str());
    room->host = new NetService();
    if (!net_service_start(room->host, 0, &host_info, &host_key, trust.c_str()))
    {
        return false;
    }
    NetGuestLink link;
    NetGuestNetplayRoom opened;
    opened.mode = room->cable ? NetGuestNetplayMode::link_cable : NetGuestNetplayMode::rollback;
    opened.seats = 1;
    opened.core = room->core;
    net_guest_game_set(&opened.game, 7, 4096, "Test");
    check(net_guest_link_make(&link), "a link");
    net_service_lock(room->host);
    net_access_guest_open(&room->host->access, &link, 1, 0);
    net_access_guest_set_netplay(&room->host->access, &opened);
    net_access_guest_set_lan_room(&room->host->access, "LIVING ROOM", "Test");
    uint16_t port = net_host_port(&room->host->access.session.host);
    net_service_unlock(room->host);

    NetKeypair guest_key;
    net_keypair_generate(&guest_key);
    NetDeviceInfo guest_info = piccolo_device("OFFICE");
    room->guest = new NetClientService();
    if (!net_client_service_start(room->guest, &guest_key, &guest_info, ""))
    {
        return false;
    }
    NetAddress address;
    net_address_from_text("127.0.0.1", port, &address);
    net_client_service_lock(room->guest);
    bool asks = net_client_ask_room(&room->guest->client, address, host_key.public_key);
    net_client_service_unlock(room->guest);
    return asks;
}

static bool state_of(Player* player, std::vector<uint8_t>* state)
{
    return player->play.cable ? libretro_link_pair_snapshot(&player->play.console.pair, state)
                              : libretro_host_serialize(&player->host, state);
}

static void test_play(Room* room)
{
    Player* host = room->players[0];
    Player* guest = room->players[1];
    host->pipe = &room->host->link;
    guest->pipe = &room->guest->link;
    NetGuestGame game;
    net_guest_game_set(&game, 7, 4096, "Test");
    check(rollback_play_host_on(&host->play, &host->host, host->pipe, &game, room->cable ? &host->cable : nullptr, now_ms()), "the host's side on");
    for (uint32_t i = 0; i < 600 && !room->core_ok && !room->closed; i++)
    {
        tick(room);
    }
    check(room->asked && room->seated && room->core_ok, "the guest asked, was accepted, and its core taken");
    NetGuestNetplayMode mode = room->cable ? NetGuestNetplayMode::link_cable : NetGuestNetplayMode::rollback;
    check(room->info.mode == mode && net_guest_game_same(&room->info.game, &game),
          "the room told it the mode and the game");
    if (!room->core_ok)
    {
        return;
    }
    NetGuestGame theirs = room->info.game;
    theirs.crc = room->cable ? GUEST_CRC : theirs.crc;
    check(rollback_play_guest_on(&guest->play, &guest->host, guest->pipe, &theirs, room->cable ? &guest->cable : nullptr, now_ms()),
          "the guest's side on");
    for (uint32_t i = 0; i < 1500 && !both_past(room, PLAYED_FRAMES) && !room->closed; i++)
    {
        tick(room);
    }
    check(both_past(room, PLAYED_FRAMES), "both play over the network");
    check(host->play.info.resyncs == 0 && guest->play.info.resyncs == 0, "no desync");
    std::printf("played: host frame %u (%llu rollbacks, %llu stalls), guest frame %u (%llu, %llu), ping %u ms, delay %u and %u\n",
                host->play.engine.frame, static_cast<unsigned long long>(host->play.engine.stats.rollbacks),
                static_cast<unsigned long long>(host->play.engine.stats.stalls), guest->play.engine.frame,
                static_cast<unsigned long long>(guest->play.engine.stats.rollbacks),
                static_cast<unsigned long long>(guest->play.engine.stats.stalls), host->play.info.ping_ms,
                host->play.info.delay, guest->play.info.delay);

    // Every pad arrives; then the one behind runs up to the other.
    room->hold = true;
    for (uint32_t i = 0; i < 40; i++)
    {
        tick(room);
    }
    LibretroRollback* a = &host->play.engine;
    LibretroRollback* b = &guest->play.engine;
    bool runs = both_play(room);
    while (runs && a->frame != b->frame)
    {
        runs = libretro_rollback_advance(a->frame < b->frame ? a : b) == RollbackAdvance::ran;
    }
    std::vector<uint8_t> states[2];
    check(runs && libretro_rollback_correct(a) && libretro_rollback_correct(b) &&
              state_of(host, &states[0]) && state_of(guest, &states[1]) &&
              states[0] == states[1],
          "at the same frame, both games are the same");
    room->hold = false;

    // The guest leaves: the host goes on alone.
    rollback_play_off(&guest->play, NetRollbackEnd::left);
    for (uint32_t i = 0; i < 300 && host->play.step != RollbackPlayStep::alone; i++)
    {
        tick(room);
    }
    check(host->play.step == RollbackPlayStep::alone && host->play.end == NetRollbackEnd::left && !room->closed,
          "the guest left, and the host goes on alone");
}

static bool load(Player* player, const char* core, const std::string* content)
{
    host_fs_make_directories(player->folder.c_str());
    LibretroHostConfig config;
    config.saves_directory = player->folder.c_str();
    return libretro_host_load_core(&player->host, core, &config) && libretro_host_load_game(&player->host, content->c_str());
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf("FAIL usage: piccolo_rollback_net_test <test core> <scratch folder>\n");
        return 1;
    }
    host_log_set_min_level(LogLevel::info);
    std::string scratch = argv[2];
    host_fs_make_directories(scratch.c_str());
    if (!net_init())
    {
        std::printf("FAIL net_init\n");
        return 1;
    }

    // Two instances need two files: a core is one global instance per library.
    uint8_t* core = nullptr;
    size_t core_size = 0;
    std::string copy = scratch + "/second_" + host_fs_file_name(argv[1]);
    check(host_fs_read_file(argv[1], &core, &core_size) && host_fs_write_file(copy.c_str(), core, core_size), "second copy written");
    delete[] core;
    std::string content = scratch + "/game.bin";
    check(host_fs_write_file(content.c_str(), reinterpret_cast<const uint8_t*>("MULTITAP game"), 13), "the game's file");

    Room* room = new Room();
    room->cable = argc > 3 && std::strcmp(argv[3], "cable") == 0;
    check(net_guest_core_set(&room->core, "Test core", "1.0", "a1b2c3"), "the core's name");
    for (uint32_t i = 0; i < 2; i++)
    {
        room->players[i] = new Player();
        room->players[i]->folder = scratch + (i == 0 ? "/host" : "/guest");
        if (room->cable)
        {
            Player* player = room->players[i];
            check(libretro_link_session_create(&player->session), "a link session");
            player->host.link = &player->session;
            player->cable.session = &player->session;
            player->cable.folder = player->folder + "/link-guest";
        }
        check(load(room->players[i], i == 0 ? argv[1] : copy.c_str(), &content), "a core and its game");
    }
    check(open_room(room, &scratch), "the room opens and the guest asks to join");
    if (g_test_failures == 0)
    {
        test_play(room);
    }
    for (uint32_t i = 0; i < 2; i++)
    {
        rollback_play_off(&room->players[i]->play, NetRollbackEnd::left);   // before its pipe goes with the service
    }
    if (room->guest != nullptr)
    {
        net_client_service_stop(room->guest);
        delete room->guest;
    }
    net_service_stop(room->host);
    delete room->host;
    for (uint32_t i = 0; i < 2; i++)
    {
        libretro_host_unload_game(&room->players[i]->host);
        libretro_host_unload_core(&room->players[i]->host);
        if (room->cable)
        {
            libretro_link_session_destroy(&room->players[i]->session);
        }
        delete room->players[i];
    }
    delete room;
    net_shutdown();
    return test_result("rollback net");
}

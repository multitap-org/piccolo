// Checks device_game.h against a made-up device (a folder on this disk, which
// can be away, refuse a file or take for ever): the cache and when it is used
// again, games of several files and the ones missing, CANCEL and going on, the
// saves (one here is never written over) and two games of one name.
//
// Usage: piccolo_device_game_test <scratch folder>
// Exit code 0 = all checks passed. Each failure is printed.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "content_cache.h"
#include "device_address.h"
#include "device_browse.h"
#include "device_game.h"
#include "host_fs.h"
#include "test_check.h"

// The other device: `root` has ROMS and SAVES as its shared folders.
struct FakeDevice
{
    std::string              root;
    uint8_t                  key[NET_KEY_SIZE] = {};
    DeviceGameAnswer         connection = DeviceGameAnswer::ok;
    std::string              broken;   // a file that can't be read there
    std::string              stuck;    // one that never ends, until CANCEL
    std::atomic<bool>        reached{false};   // the stuck one was asked
    std::vector<std::string> got;      // what was asked for
};

static DeviceGameAnswer fake_connect(void* user, double, const std::atomic<bool>*)
{
    return static_cast<FakeDevice*>(user)->connection;
}

static DeviceGameAnswer fake_list(void* user, const char* path, std::vector<NetShareEntry>* entries,
                                  const std::atomic<bool>*)
{
    const FakeDevice* device = static_cast<FakeDevice*>(user);
    std::string folder = device->root + "/" + path;
    std::vector<HostFsEntry> files;
    entries->clear();
    if (!host_fs_is_directory(folder.c_str()))
    {
        return DeviceGameAnswer::not_found;
    }
    host_fs_list_directory(folder.c_str(), &files);
    for (size_t i = 0; i < files.size(); i++)
    {
        NetShareEntry entry;
        entry.name = files[i].name;
        entry.size = files[i].size;
        entry.mtime = files[i].mtime;
        entry.kind = files[i].is_directory ? NetShareKind::folder : NetShareKind::file;
        if (path[0] == '\0')
        {
            entry.kind = entry.name == "SAVES" ? NetShareKind::saves : NetShareKind::games;
        }
        entries->push_back(entry);
    }
    return DeviceGameAnswer::ok;
}

static DeviceGameAnswer fake_get(void* user, const char* into, const char* local, const char* remote,
                                 const NetShareEntry* file, std::atomic<uint64_t>* copied, std::string* hash,
                                 const std::atomic<bool>* cancel)
{
    FakeDevice* device = static_cast<FakeDevice*>(user);
    device->got.push_back(remote);
    if (device->broken == remote)
    {
        return DeviceGameAnswer::failed;
    }
    while (device->stuck == remote)
    {
        device->reached = true;
        *copied = file->size / 2;
        if (*cancel)
        {
            return DeviceGameAnswer::cancelled;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file((device->root + "/" + remote).c_str(), &data, &size))
    {
        return DeviceGameAnswer::not_found;
    }
    std::string to = std::string(into) + "/" + local;
    std::string text(static_cast<const char*>(static_cast<const void*>(data)), size);
    delete[] data;
    host_fs_write_file(to.c_str(), text.data(), text.size());
    host_fs_set_mtime(to.c_str(), file->mtime);
    *copied = size;
    *hash = "";
    for (size_t i = 0; i < text.size() && i < 32; i++)
    {
        char digits[3] = {};
        std::snprintf(digits, sizeof(digits), "%02x", static_cast<unsigned>(static_cast<uint8_t>(text[i])));
        *hash += digits;
    }
    return DeviceGameAnswer::ok;
}

struct Fixture
{
    std::string base;
    std::string saves;
    FakeDevice  deck;
    FakeDevice  nas;
    std::string core = "mGBA";
    bool        file_only = false;   // DeviceGameRequest::file_only for the next play
    DeviceGame  game;
};

static void put(const std::string& path, const char* text, uint64_t mtime)
{
    host_fs_write_file(path.c_str(), text, std::strlen(text));
    host_fs_set_mtime(path.c_str(), mtime);
}

static std::string read(const std::string& path)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_exists(path.c_str()) || !host_fs_read_file(path.c_str(), &data, &size))
    {
        return "(none)";
    }
    std::string text(static_cast<const char*>(static_cast<const void*>(data)), size);
    delete[] data;
    return text;
}

static DeviceGameSource source_of(FakeDevice* device)
{
    DeviceGameSource source;
    source.user = device;
    source.connect = fake_connect;
    source.list = fake_list;
    source.get = fake_get;
    return source;
}

static void begin(Fixture* fixture, FakeDevice* device, const char* path, bool without_save)
{
    DeviceGameSource source = source_of(device);
    DeviceGameRequest request;
    request.address = device_address_make(device->key, path);
    request.device_name = device == &fixture->deck ? "Steam Deck" : "NAS";
    request.core = fixture->core;
    request.cache = fixture->base + "/cache";
    request.cache_max = 1024 * 1024;
    request.saves = fixture->saves;
    request.saves_folder = fixture->core;
    request.saves_record = fixture->base + "/device_saves.cfg";
    request.without_save = without_save;
    request.file_only = fixture->file_only;
    device->got.clear();
    device_game_start(&fixture->game, &source, &request);
}

static DeviceGameStatus wait_end(Fixture* fixture)
{
    DeviceGameStatus status;
    for (int i = 0; i < 5000; i++)
    {
        device_game_status(&fixture->game, &status);
        if (status.step == DeviceGameStep::ready || status.step == DeviceGameStep::failed)
        {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return status;
}

static DeviceGameStatus play(Fixture* fixture, FakeDevice* device, const char* path, bool without_save)
{
    begin(fixture, device, path, without_save);
    return wait_end(fixture);
}

static bool ready(const DeviceGameStatus* status)
{
    return status->step == DeviceGameStep::ready;
}

static bool failed(const DeviceGameStatus* status, DeviceGameFailure failure)
{
    return status->step == DeviceGameStep::failed && status->failure == failure;
}

static bool ends_with(const std::string& text, const char* end)
{
    size_t length = std::strlen(end);
    return text.size() >= length && text.compare(text.size() - length, length, end) == 0;
}

static bool got(const FakeDevice* device, const char* remote)
{
    return std::find(device->got.begin(), device->got.end(), remote) != device->got.end();
}

static void test_one_file(Fixture* fixture)
{
    FakeDevice* deck = &fixture->deck;
    put(deck->root + "/ROMS/gba/Fusion.gba", "FUSION", 1700000000);
    put(deck->root + "/SAVES/mGBA/Fusion.srm", "THEIR SAVE", 1700000100);
    put(deck->root + "/SAVES/mGBA/Fusion.rtc", "CLOCK", 1700000100);
    put(deck->root + "/SAVES/mGBA/Fusion 2.srm", "ANOTHER GAME", 1700000100);
    put(deck->root + "/SAVES/Fusion.srm", "AN OLD ONE", 1600000000);
    DeviceGameStatus status = play(fixture, deck, "ROMS/gba/Fusion.gba", false);
    check(ready(&status) && ends_with(status.content_path, "/gba/Fusion.gba") && read(status.content_path) == "FUSION" &&
              !status.offline && status.own_folder.empty(),
          "one file: in the cache, inside its folder's name");
    check(status.save_copied && read(fixture->saves + "/mGBA/Fusion.srm") == "THEIR SAVE" &&
              read(fixture->saves + "/mGBA/Fusion.rtc") == "CLOCK" &&
              !host_fs_exists((fixture->saves + "/mGBA/Fusion 2.srm").c_str()),
          "one file: with its save, all of it and no other game's");
    uint64_t size = 0;
    uint64_t mtime = 0;
    check(host_fs_file_info((fixture->saves + "/mGBA/Fusion.srm").c_str(), &size, &mtime) && mtime == 1700000100,
          "one file: the save keeps its date");
    std::string first = status.content_path;

    status = play(fixture, deck, "ROMS/gba/Fusion.gba", false);
    check(ready(&status) && status.content_path == first && deck->got.empty() && !status.save_copied,
          "again: nothing is copied");

    // Played here, and there too, later.
    put(fixture->saves + "/mGBA/Fusion.srm", "MY SAVE", 1700000200);
    put(deck->root + "/SAVES/mGBA/Fusion.srm", "THEIR NEWER SAVE", 1800000000);
    status = play(fixture, deck, "ROMS/gba/Fusion.gba", false);
    check(ready(&status) && deck->got.empty() && read(fixture->saves + "/mGBA/Fusion.srm") == "MY SAVE",
          "a save here is never written over, however new the other is");
    check(read(deck->root + "/SAVES/mGBA/Fusion.srm") == "THEIR NEWER SAVE", "and nothing is written there");
    host_fs_remove_file((fixture->saves + "/mGBA/Fusion.srm").c_str());
    status = play(fixture, deck, "ROMS/gba/Fusion.gba", false);
    check(ready(&status) && deck->got.empty() && !host_fs_exists((fixture->saves + "/mGBA/Fusion.srm").c_str()),
          "nor is half of another device's added to what's here");

    // The device goes away.
    deck->connection = DeviceGameAnswer::away;
    status = play(fixture, deck, "ROMS/gba/Fusion.gba", false);
    check(ready(&status) && status.offline && status.content_path == first, "away: the copy here starts");
    status = play(fixture, deck, "ROMS/gba/Zero.gba", false);
    check(failed(&status, DeviceGameFailure::away), "away: a game not here says so");
    deck->connection = DeviceGameAnswer::ok;

    put(deck->root + "/ROMS/gba/Fusion.gba", "FUSION 1.1", 1700000500);
    status = play(fixture, deck, "ROMS/gba/Fusion.gba", false);
    check(ready(&status) && status.content_path != first && read(status.content_path) == "FUSION 1.1",
          "a file that changed there is copied again");
    host_fs_remove_file((deck->root + "/ROMS/gba/Fusion.gba").c_str());
    status = play(fixture, deck, "ROMS/gba/Fusion.gba", false);
    check(ready(&status) && status.offline && read(status.content_path) == "FUSION 1.1",
          "one deleted there still starts from here");
    status = play(fixture, deck, "ROMS/gba/Nothing.gba", false);
    check(failed(&status, DeviceGameFailure::not_found), "one that never was isn't found");

    put(deck->root + "/ROMS/gba/pack.zip", "ZIP", 1700000000);
    put(deck->root + "/SAVES/mGBA/Inside.srm", "INSIDE", 1700000000);
    status = play(fixture, deck, "ROMS/gba/pack.zip#sub/Inside.gba", false);
    check(ready(&status) && ends_with(status.content_path, "/gba/pack.zip#sub/Inside.gba") &&
              read(fixture->saves + "/mGBA/Inside.srm") == "INSIDE",
          "a game in a zip: the zip is copied, the save is the game's");
}

static void test_many_files(Fixture* fixture)
{
    FakeDevice* deck = &fixture->deck;
    std::string folder = deck->root + "/ROMS/psx";
    put(folder + "/Saga.m3u", "disc1\\Saga 1.cue\nSaga 2.cue\n", 1700000000);
    put(folder + "/disc1/Saga 1.cue", "FILE \"SAGA 1.BIN\" BINARY\n", 1700000000);
    put(folder + "/disc1/Saga 1.bin", "DISC ONE", 1700000000);
    put(folder + "/Saga 2.cue", "FILE \"Saga 2 (Track 1).bin\" BINARY\nFILE \"Saga 2 (Track 2).bin\" BINARY\n", 1700000000);
    put(folder + "/Saga 2 (Track 1).bin", "DISC TWO", 1700000000);
    put(folder + "/Saga 2.sbi", "SBI", 1700000000);
    DeviceGameStatus status = play(fixture, deck, "ROMS/psx/Saga.m3u", false);
    check(failed(&status, DeviceGameFailure::files_missing) && status.names.size() == 1 &&
              status.names[0] == "Saga 2 (Track 2).bin",
          "many files: the one missing is named");
    check(!got(deck, "ROMS/psx/disc1/Saga 1.bin") && !got(deck, "ROMS/psx/Saga 2 (Track 1).bin"),
          "many files: and no big one was copied");
    put(folder + "/Saga 2 (Track 2).bin", "MUSIC", 1700000000);

    // CANCEL in the middle, and again.
    deck->stuck = "ROMS/psx/Saga 2 (Track 1).bin";
    deck->reached = false;
    begin(fixture, deck, "ROMS/psx/Saga.m3u", false);
    for (int i = 0; i < 5000 && !deck->reached; i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    device_game_status(&fixture->game, &status);
    check(status.step == DeviceGameStep::copying && status.file == "Saga 2 (Track 1).bin" && status.total == 24 &&
              status.copied >= 8 && status.copied < 24,
          "many files: how far it is, of all of them together");
    check(device_game_busy(&fixture->game), "many files: busy meanwhile");
    device_game_cancel(&fixture->game);
    status = wait_end(fixture);
    check(failed(&status, DeviceGameFailure::cancelled), "cancel: it ends");
    deck->stuck.clear();
    deck->connection = DeviceGameAnswer::away;
    status = play(fixture, deck, "ROMS/psx/Saga.m3u", false);
    check(failed(&status, DeviceGameFailure::away), "cancel: what is here isn't whole, so it doesn't start");
    deck->connection = DeviceGameAnswer::ok;
    status = play(fixture, deck, "ROMS/psx/Saga.m3u", false);
    std::string path = status.content_path.substr(0, status.content_path.rfind('/'));
    check(ready(&status) && !got(deck, "ROMS/psx/disc1/Saga 1.bin") && got(deck, "ROMS/psx/Saga 2 (Track 1).bin"),
          "cancel: the next time only the rest is copied");
    check(read(path + "/disc1/SAGA 1.BIN") == "DISC ONE" && read(path + "/Saga 2 (Track 2).bin") == "MUSIC" &&
              read(path + "/Saga 2.sbi") == "SBI",
          "many files: all here, called as the sheets call them");

    // One track changes there, the playlist doesn't.
    put(folder + "/Saga 2 (Track 2).bin", "BETTER MUSIC", 1700000900);
    status = play(fixture, deck, "ROMS/psx/Saga.m3u", false);
    check(ready(&status) && deck->got.size() == 1 && read(path + "/Saga 2 (Track 2).bin") == "BETTER MUSIC",
          "many files: only the one that changed is copied again");
    host_fs_remove_file((folder + "/Saga 2 (Track 2).bin").c_str());
    status = play(fixture, deck, "ROMS/psx/Saga.m3u", false);
    check(ready(&status) && status.offline && status.names.empty(), "many files: one gone there, the copy here starts");

    put(folder + "/Evil.cue", "FILE \"../../SAVES/mGBA/Fusion.srm\" BINARY\n", 1700000000);
    status = play(fixture, deck, "ROMS/psx/Evil.cue", false);
    check(failed(&status, DeviceGameFailure::files_outside) && !got(deck, "SAVES/mGBA/Fusion.srm"),
          "a sheet that asks for a file outside is refused");
    deck->broken = "ROMS/psx/Plain.bin";
    put(folder + "/Plain.cue", "FILE \"Plain.bin\" BINARY\n", 1700000000);
    put(folder + "/Plain.bin", "PLAIN", 1700000000);
    status = play(fixture, deck, "ROMS/psx/Plain.cue", false);
    check(failed(&status, DeviceGameFailure::copy_failed) && status.names.size() == 1 && status.names[0] == "Plain.bin",
          "a file that can't be read there is named");
    deck->broken.clear();
}

static void test_save_fails(Fixture* fixture)
{
    FakeDevice* deck = &fixture->deck;
    put(deck->root + "/ROMS/gba/Zelda.gba", "ZELDA", 1700000000);
    put(deck->root + "/SAVES/gba/Zelda.srm", "HOURS OF PLAY", 1700000000);
    put(deck->root + "/SAVES/gba/Zelda.rtc", "CLOCK", 1700000000);
    deck->broken = "SAVES/gba/Zelda.srm";
    DeviceGameStatus status = play(fixture, deck, "ROMS/gba/Zelda.gba", false);
    check(failed(&status, DeviceGameFailure::save_failed), "save: one that can't be copied stops the start");
    check(!host_fs_exists((fixture->saves + "/mGBA/Zelda.rtc").c_str()) &&
              !host_fs_exists((fixture->saves + "/mGBA/Zelda.srm").c_str()),
          "save: no half of it is left here");
    deck->connection = DeviceGameAnswer::away;
    status = play(fixture, deck, "ROMS/gba/Zelda.gba", false);
    check(failed(&status, DeviceGameFailure::away), "save: nor does it start later without asking, the device away");
    deck->connection = DeviceGameAnswer::ok;
    status = play(fixture, deck, "ROMS/gba/Zelda.gba", true);
    check(ready(&status) && !status.save_copied, "save: the player may start without it");
    deck->broken.clear();
    status = play(fixture, deck, "ROMS/gba/Zelda.gba", false);
    check(ready(&status) && status.save_copied && read(fixture->saves + "/mGBA/Zelda.srm") == "HOURS OF PLAY",
          "save: found in the folder the other device uses");
}

static void test_two_devices(Fixture* fixture)
{
    FakeDevice* deck = &fixture->deck;
    FakeDevice* nas = &fixture->nas;
    put(deck->root + "/ROMS/gb/Tetris.gb", "TETRIS", 1700000000);
    put(deck->root + "/SAVES/mGBA/Tetris.srm", "DECK SAVE", 1700000000);
    put(nas->root + "/ROMS/gb/Tetris.gb", "TETRIS HACK", 1700000000);
    put(nas->root + "/SAVES/mGBA/Tetris.srm", "NAS SAVE", 1700000000);
    put(nas->root + "/ROMS/Same/Tetris.gb", "TETRIS", 1700000000);
    DeviceGameStatus first = play(fixture, deck, "ROMS/gb/Tetris.gb", false);
    DeviceGameStatus second = play(fixture, nas, "ROMS/gb/Tetris.gb", false);
    check(ready(&first) && ready(&second) && read(first.content_path) == "TETRIS" &&
              read(second.content_path) == "TETRIS HACK",
          "two devices: each game is its own in the cache");
    check(first.own_folder.empty() && second.own_folder == "NAS" &&
              read(fixture->saves + "/mGBA/Tetris.srm") == "DECK SAVE" &&
              read(fixture->saves + "/mGBA/NAS/Tetris.srm") == "NAS SAVE",
          "two devices: and so are its saves");
    DeviceGameStatus third = play(fixture, nas, "ROMS/Same/Tetris.gb", false);
    check(ready(&third) && third.own_folder.empty() && nas->got.size() == 1,
          "two devices: the same game shares the save, which isn't copied again");
}

// The cache's limit: games open now stay, and a game bigger than it still goes.
static void test_limit(Fixture* fixture)
{
    std::string big(700 * 1024, 'x');
    put(fixture->nas.root + "/ROMS/gba/Big 1.gba", big.c_str(), 1700000000);
    put(fixture->nas.root + "/ROMS/gba/Big 2.gba", big.c_str(), 1700000000);
    std::string huge(1200 * 1024, 'y');
    put(fixture->nas.root + "/ROMS/gba/Huge.gba", huge.c_str(), 1700000000);
    DeviceGameStatus first = play(fixture, &fixture->nas, "ROMS/gba/Big 1.gba", false);
    DeviceGameStatus second = play(fixture, &fixture->nas, "ROMS/gba/Big 2.gba", false);
    check(ready(&first) && ready(&second) && !host_fs_exists(first.content_path.c_str()) &&
              host_fs_exists(second.content_path.c_str()),
          "limit: room is made by the one used longest ago");
    check(content_cache_size((fixture->base + "/cache").c_str()) <= 1024 * 1024 + 4096, "limit: kept");
    DeviceGameStatus third = play(fixture, &fixture->nas, "ROMS/gba/Huge.gba", false);
    check(ready(&third) && read(third.content_path).size() == huge.size(), "limit: a game bigger than it still plays");
    check(read(fixture->saves + "/mGBA/Fusion.rtc") == "CLOCK" && read(fixture->saves + "/mGBA/Tetris.srm") == "DECK SAVE",
          "limit: no save goes with the cache");
}

// An archive, before its game is picked: its file only, and its save when the game starts.
static void test_file_only(Fixture* fixture)
{
    put(fixture->nas.root + "/ROMS/gba/Pack.zip", "ZIP", 1700000000);
    put(fixture->nas.root + "/SAVES/mGBA/Inner.srm", "INNER SAVE", 1700000000);
    fixture->file_only = true;
    DeviceGameStatus look = play(fixture, &fixture->nas, "ROMS/gba/Pack.zip", false);
    fixture->file_only = false;
    check(ready(&look) && ends_with(look.content_path, "/gba/Pack.zip") && read(look.content_path) == "ZIP",
          "file only: the archive is here");
    fixture->nas.connection = DeviceGameAnswer::away;
    DeviceGameStatus away = play(fixture, &fixture->nas, "ROMS/gba/Pack.zip#Inner.gba", false);
    check(failed(&away, DeviceGameFailure::away), "file only: its game doesn't start yet without the device (its save)");
    fixture->nas.connection = DeviceGameAnswer::ok;
    DeviceGameStatus started = play(fixture, &fixture->nas, "ROMS/gba/Pack.zip#Inner.gba", false);
    check(ready(&started) && started.content_path == look.content_path + "#Inner.gba" &&
              !got(&fixture->nas, "ROMS/gba/Pack.zip") && read(fixture->saves + "/mGBA/Inner.srm") == "INNER SAVE",
          "file only: its game starts from it, with its save");

    // Another game of the same archive, the device away: its save was never looked for.
    fixture->nas.connection = DeviceGameAnswer::away;
    DeviceGameStatus second = play(fixture, &fixture->nas, "ROMS/gba/Pack.zip#Second.gba", false);
    check(failed(&second, DeviceGameFailure::save_unknown), "file only: the archive's other games ask about theirs");
    fixture->nas.connection = DeviceGameAnswer::ok;
}

// Saves are each core's: another core with the device away may have one there.
static void test_another_core(Fixture* fixture)
{
    FakeDevice* deck = &fixture->deck;
    put(deck->root + "/ROMS/gba/Wario.gba", "WARIO", 1700000000);
    put(deck->root + "/SAVES/gpSP/Wario.srm", "GPSP SAVE", 1700000000);
    DeviceGameStatus first = play(fixture, deck, "ROMS/gba/Wario.gba", false);
    deck->connection = DeviceGameAnswer::away;
    DeviceGameStatus same = play(fixture, deck, "ROMS/gba/Wario.gba", false);
    check(ready(&first) && ready(&same) && same.offline, "cores: the one that looked starts with the device away");
    fixture->core = "gpSP";
    DeviceGameStatus other = play(fixture, deck, "ROMS/gba/Wario.gba", false);
    check(failed(&other, DeviceGameFailure::save_unknown), "cores: another one asks first");
    deck->connection = DeviceGameAnswer::ok;
    other = play(fixture, deck, "ROMS/gba/Wario.gba", false);
    check(ready(&other) && other.save_copied && read(fixture->saves + "/gpSP/Wario.srm") == "GPSP SAVE",
          "cores: and gets its save once the device is back");
    fixture->core = "VBA-M";
    deck->connection = DeviceGameAnswer::away;
    DeviceGameStatus without = play(fixture, deck, "ROMS/gba/Wario.gba", true);
    DeviceGameStatus again = play(fixture, deck, "ROMS/gba/Wario.gba", false);
    check(ready(&without) && ready(&again), "cores: START WITHOUT IT is asked once");
    deck->connection = DeviceGameAnswer::ok;
    fixture->core = "mGBA";
}

// The game was moved there but the device is connected: another core's save is
// looked for all the same, and nobody says that the device is away.
static void test_moved_there(Fixture* fixture)
{
    FakeDevice* deck = &fixture->deck;
    std::string folder = deck->root + "/ROMS/psx";
    put(deck->root + "/ROMS/gba/Golf.gba", "GOLF", 1700000000);
    put(folder + "/Race.cue", "FILE \"Race.bin\" BINARY\n", 1700000000);
    put(folder + "/Race.bin", "RACE", 1700000000);
    put(deck->root + "/SAVES/gpSP/Golf.srm", "GOLF SAVE", 1700000000);
    put(deck->root + "/SAVES/gpSP/Race.srm", "RACE SAVE", 1700000000);
    DeviceGameStatus game = play(fixture, deck, "ROMS/gba/Golf.gba", false);
    DeviceGameStatus disc = play(fixture, deck, "ROMS/psx/Race.cue", false);
    check(ready(&game) && ready(&disc), "moved: both are here");
    host_fs_remove_file((deck->root + "/ROMS/gba/Golf.gba").c_str());
    host_fs_remove_file((folder + "/Race.bin").c_str());
    fixture->core = "gpSP";
    game = play(fixture, deck, "ROMS/gba/Golf.gba", false);
    check(ready(&game) && game.offline && game.save_copied && read(fixture->saves + "/gpSP/Golf.srm") == "GOLF SAVE",
          "moved: the copy here starts, with the save that is still there");
    disc = play(fixture, deck, "ROMS/psx/Race.cue", false);
    check(ready(&disc) && disc.offline && disc.save_copied && read(fixture->saves + "/gpSP/Race.srm") == "RACE SAVE",
          "moved: the same when only one of its files is gone");
    fixture->core = "mGBA";
}

static DeviceBrowseStatus look_at(DeviceBrowse* browse, FakeDevice* device, const std::string& address)
{
    DeviceGameSource source = source_of(device);
    device_browse_start(browse, &source, address.c_str());
    DeviceBrowseStatus status;
    for (int i = 0; i < 5000 && status.step != DeviceBrowseStep::done && status.step != DeviceBrowseStep::failed; i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        device_browse_take(browse, &status);
    }
    return status;
}

// LOAD GAME's look at a device's folders (device_browse.h).
static void test_browse(Fixture* fixture)
{
    DeviceBrowse browse;
    std::string device = device_address_prefix(fixture->nas.key);
    device.pop_back();   // the device alone
    DeviceBrowseStatus roots = look_at(&browse, &fixture->nas, device);
    check(roots.step == DeviceBrowseStep::done && roots.address == device && roots.entries.size() == 2,
          "browse: the device alone is its shared folders");
    DeviceBrowseStatus again;
    device_browse_take(&browse, &again);
    check(again.step == DeviceBrowseStep::idle && again.entries.empty(), "browse: a folder is given once");
    DeviceBrowseStatus games = look_at(&browse, &fixture->nas, device + "/ROMS/gba");
    bool seen = false;
    for (size_t i = 0; i < games.entries.size(); i++)
    {
        seen = seen || games.entries[i].name == "Pack.zip";
    }
    check(games.step == DeviceBrowseStep::done && seen, "browse: a folder's files");
    DeviceBrowseStatus none = look_at(&browse, &fixture->nas, device + "/ROMS/nothing");
    check(none.step == DeviceBrowseStep::failed && none.answer == DeviceGameAnswer::not_found, "browse: a folder that isn't there");
    fixture->nas.connection = DeviceGameAnswer::away;
    DeviceBrowseStatus away = look_at(&browse, &fixture->nas, device);
    check(away.step == DeviceBrowseStep::failed && away.answer == DeviceGameAnswer::away, "browse: the device is away");
    fixture->nas.connection = DeviceGameAnswer::ok;
    device_browse_stop(&browse);
    uint8_t key[NET_KEY_SIZE] = {};
    std::string path;
    check(device_address_key(device.c_str(), key) && std::memcmp(key, fixture->nas.key, NET_KEY_SIZE) == 0 &&
              !device_address_split(device.c_str(), key, &path) && !device_address_key("device:", key),
          "address: a device alone has a key and no path");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL no scratch folder given\n");
        return 1;
    }
    Fixture* fixture = new Fixture();
    fixture->base = std::string(argv[1]) + "/run-" +
                    std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    fixture->saves = fixture->base + "/saves";
    fixture->deck.root = fixture->base + "/deck";
    fixture->nas.root = fixture->base + "/nas";
    fixture->nas.key[0] = 1;
    host_fs_make_directories(fixture->base.c_str());
    test_one_file(fixture);
    test_many_files(fixture);
    test_save_fails(fixture);
    test_two_devices(fixture);
    test_file_only(fixture);
    test_another_core(fixture);
    test_moved_there(fixture);
    test_browse(fixture);
    test_limit(fixture);
    device_game_stop(&fixture->game);
    delete fixture;
    return test_result("device game");
}

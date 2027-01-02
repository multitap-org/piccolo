// Checks game_finder.h, the other player's game among this device's files:
// found by what it is and not by its name, in folders inside folders, in a zip
// (taken out as the core gets it), first where the app says; another file of
// the same size isn't it; a folder that leads back to itself ends; a search
// that is stopped.
//
// Usage: piccolo_game_finder_test <scratch folder>
// Exit code 0 = all checks passed. Each failure is printed.

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "game_finder.h"
#include "host_fs.h"
#include "host_log.h"
#include "miniz.h"
#include "test_check.h"

constexpr size_t GAME_SIZE = 5000;

static std::vector<uint8_t> game_bytes(uint8_t seed)
{
    std::vector<uint8_t> bytes(GAME_SIZE);
    for (size_t i = 0; i < bytes.size(); i++)
    {
        bytes[i] = static_cast<uint8_t>(i * 7 + seed);
    }
    return bytes;
}

static NetGuestGame game_of(const std::vector<uint8_t>* bytes, const char* name)
{
    NetGuestGame game;
    net_guest_game_set(&game, static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, bytes->data(), bytes->size())), bytes->size(), name);
    return game;
}

static void write(const std::string& path, const std::vector<uint8_t>* bytes)
{
    check(host_fs_write_file(path.c_str(), bytes->data(), bytes->size()), "a file written");
}

static void put(std::vector<uint8_t>* out, uint32_t value, uint32_t bytes)
{
    for (uint32_t i = 0; i < bytes; i++)
    {
        out->push_back(static_cast<uint8_t>(value >> (8 * i)));
    }
}

// A zip with one file, stored as it is.
static std::vector<uint8_t> zip_of(const std::string& name, const std::vector<uint8_t>* bytes)
{
    uint32_t crc = static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, bytes->data(), bytes->size()));
    uint32_t size = static_cast<uint32_t>(bytes->size());
    std::vector<uint8_t> common;   // from "version needed" to the name's length, the same in both headers
    put(&common, 20, 2);
    put(&common, 0, 2);
    put(&common, 0, 2);
    put(&common, 0, 4);
    put(&common, crc, 4);
    put(&common, size, 4);
    put(&common, size, 4);
    put(&common, static_cast<uint32_t>(name.size()), 2);
    std::vector<uint8_t> zip;
    put(&zip, 0x04034b50, 4);
    zip.insert(zip.end(), common.begin(), common.end());
    put(&zip, 0, 2);
    zip.insert(zip.end(), name.begin(), name.end());
    zip.insert(zip.end(), bytes->begin(), bytes->end());
    uint32_t directory = static_cast<uint32_t>(zip.size());
    put(&zip, 0x02014b50, 4);
    put(&zip, 20, 2);
    zip.insert(zip.end(), common.begin(), common.end());
    put(&zip, 0, 2);
    put(&zip, 0, 4);
    put(&zip, 0, 2);
    put(&zip, 0, 4);
    put(&zip, 0, 4);
    zip.insert(zip.end(), name.begin(), name.end());
    uint32_t directory_size = static_cast<uint32_t>(zip.size()) - directory;
    put(&zip, 0x06054b50, 4);
    put(&zip, 0, 4);
    put(&zip, 1, 2);
    put(&zip, 1, 2);
    put(&zip, directory_size, 4);
    put(&zip, directory, 4);
    put(&zip, 0, 2);
    return zip;
}

static void wait_for(GameFinder* finder)
{
    for (uint32_t i = 0; i < 1000 && finder->state == GameFinderState::searching; i++)
    {
        game_finder_update(finder);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

static bool holds(const std::string* path, const std::vector<uint8_t>* bytes)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    bool same = host_fs_read_file(path->c_str(), &data, &size) && std::vector<uint8_t>(data, data + size) == *bytes;
    delete[] data;
    return same;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL usage: piccolo_game_finder_test <scratch folder>\n");
        return 1;
    }
    host_log_set_min_level(LogLevel::warning);
    std::string scratch = argv[1];
    std::string games = scratch + "/games";
    std::string cache = scratch + "/cache";
    std::vector<uint8_t> red = game_bytes(1);
    std::vector<uint8_t> blue = game_bytes(2);
    std::vector<uint8_t> green = game_bytes(3);
    std::vector<uint8_t> zip = zip_of("Green Version.gb", &green);
    write(games + "/blue.gb", &blue);   // (as big as the red one)
    write(games + "/Game Boy/R/named otherwise.bin", &red);
    write(games + "/Game Boy/zips/Green Version (USA).zip", &zip);
    host_fs_make_directories(cache.c_str());

    GameFinder finder;
    check(!game_finder_busy(&finder), "nothing searched yet: the cache may be cleared");
    std::vector<std::string> none;
    std::vector<std::string> folders = {scratch + "/not there", games};
    NetGuestGame wanted = game_of(&red, "Red Version");
    game_finder_start(&finder, &wanted, &none, &folders, cache.c_str());
    check(finder.state == GameFinderState::searching, "it searches");
    wait_for(&finder);
    check(finder.state == GameFinderState::found && finder.path == games + "/Game Boy/R/named otherwise.bin",
          "a game is found by what it is, whatever its name");
    check(!game_finder_busy(&finder), "a search that ended isn't busy");

    // Its worker may be writing in the cache from the start to `done`, and not
    // after, even while nobody takes the answer.
    finder.state = GameFinderState::searching;
    finder.done = false;
    check(game_finder_busy(&finder), "a search going on is busy");
    finder.done = true;
    check(!game_finder_busy(&finder), "...and one that ended with its answer still to be taken isn't");
    finder.state = GameFinderState::found;

    wanted = game_of(&green, "Green Version");
    game_finder_start(&finder, &wanted, &none, &folders, cache.c_str());
    wait_for(&finder);
    check(finder.state == GameFinderState::found && holds(&finder.path, &green), "one in a zip is found, and taken out");

    std::vector<std::string> files = {"", games + "/blue.gb"};
    std::vector<std::string> nowhere;
    wanted = game_of(&blue, "Blue Version");
    game_finder_start(&finder, &wanted, &files, &nowhere, cache.c_str());
    wait_for(&finder);
    check(finder.state == GameFinderState::found && finder.path == files[1], "the files the app names are looked at first");

    std::vector<uint8_t> yellow = game_bytes(4);
    wanted = game_of(&yellow, "Yellow Version");
    folders.push_back(games);   // (twice: looked in once)
    game_finder_start(&finder, &wanted, &files, &folders, cache.c_str());
    wait_for(&finder);
    check(finder.state == GameFinderState::missing, "one that isn't here is missing");
    std::string path;
    check(!game_finder_check(files[1].c_str(), &wanted, cache.c_str(), &path), "another file isn't it");
    write(games + "/yellow.gb", &yellow);
    check(game_finder_check((games + "/yellow.gb").c_str(), &wanted, cache.c_str(), &path), "picked by hand");
    game_finder_set_found(&finder, &wanted, path.c_str());
    check(finder.state == GameFinderState::found && finder.path == games + "/yellow.gb", "...it is the one");
    host_fs_remove_file((games + "/yellow.gb").c_str());

    game_finder_start(&finder, &wanted, &none, &folders, cache.c_str());
    game_finder_stop(&finder);
    check(finder.state == GameFinderState::idle && finder.path.empty(), "a search is stopped");
    NetGuestGame no_game;
    game_finder_start(&finder, &no_game, &none, &folders, cache.c_str());
    check(finder.state == GameFinderState::found && finder.path.empty(), "a core that runs without a game needs none");
    game_finder_stop(&finder);
    return test_result("game finder");
}

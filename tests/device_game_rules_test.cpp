// Checks the rules of games that live on another device, without one:
// device_address.h (their address), game_file_list.h (the files a disc's sheet
// and a playlist name) and device_saves.h (what is a save, and that two
// different games of one name don't share theirs).
//
// Usage: piccolo_device_game_rules_test <scratch folder>
// Exit code 0 = all checks passed. Each failure is printed.

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "device_address.h"
#include "device_saves.h"
#include "game_file_list.h"
#include "host_fs.h"
#include "test_check.h"

static void test_address()
{
    uint8_t key[NET_KEY_SIZE];
    for (size_t i = 0; i < NET_KEY_SIZE; i++)
    {
        key[i] = static_cast<uint8_t>(i * 7);
    }
    std::string address = device_address_make(key, "ROMS/gba/Game #1.gba");
    uint8_t back[NET_KEY_SIZE] = {};
    std::string path;
    check(device_address_is(address.c_str()) && device_address_split(address.c_str(), back, &path) &&
              std::memcmp(key, back, NET_KEY_SIZE) == 0 && path == "ROMS/gba/Game #1.gba",
          "address: there and back");
    check(address.compare(0, device_address_prefix(key).size(), device_address_prefix(key)) == 0,
          "address: starts with its device's");
    check(!device_address_is("/roms/gba/Game.gba") && !device_address_is("") && !device_address_is(nullptr),
          "address: a local path isn't one");
    check(std::strcmp(device_address_log_path(address.c_str()), "/ROMS/gba/Game #1.gba") == 0 &&
              std::strcmp(device_address_log_path("/roms/x.gba"), "/roms/x.gba") == 0 &&
              std::strchr(device_address_log_path(device_address_prefix(key).substr(0, 20).c_str()), ':') == nullptr,
          "the log never has a device's key");
    check(!device_address_split("device:12/ROMS/x.gba", back, &path) &&
              !device_address_split(device_address_prefix(key).c_str(), back, &path),
          "address: a short key or no path isn't a whole one");
}

static std::string needed(const char* name, const char* text)
{
    std::vector<std::string> names;
    game_file_list_needed(name, text, std::strlen(text), &names);
    std::string all;
    for (size_t i = 0; i < names.size(); i++)
    {
        all += (i > 0 ? "|" : "") + names[i];
    }
    return all;
}

static std::string companions(const char* name, const std::vector<std::string>* beside)
{
    std::vector<std::string> names;
    game_file_list_companions(name, beside, &names);
    std::string all;
    for (size_t i = 0; i < names.size(); i++)
    {
        all += (i > 0 ? "|" : "") + names[i];
    }
    return all;
}

static void test_lists()
{
    check(needed("Game.cue", "REM FILE \"no.bin\" BINARY\r\nFILE \"Game (Track 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n"
                             "  INDEX 01 00:00:00\r\nfile Game 2.bin BINARY\r\nFILE \"Game (Track 1).bin\" BINARY") ==
              "Game (Track 1).bin|Game 2.bin",
          "cue: each file once, with or without quotes");
    check(needed("Game.GDI", "3\n1 0 4 2352 track01.bin 0\n2 756 0 2352 \"Game (Track 2).raw\" 0\n3 45000 4 2352 track03.bin 0\n") ==
              "track01.bin|Game (Track 2).raw|track03.bin",
          "gdi: the tracks");
    check(needed("Game.m3u", "\xEF\xBB\xBF" "disc 1\\Game.cue\r\n#SAVEDISK:\n\n ./Game 2.chd|Disc 2 \n") ==
              "disc 1/Game.cue|Game 2.chd",
          "m3u: folders, comments, labels");
    check(needed("sub/Game.ccd", "") == "Game.img" && needed("Game.mds", "") == "Game.mdf", "ccd and mds: by name");
    check(needed("Game.gba", "FILE \"x\" BINARY").empty() && !game_file_list_has_text("Game.gba") &&
              game_file_list_has_text("Game.M3U"),
          "a cartridge needs nothing else");
    std::vector<std::string> beside = {"Game.sfc", "game.msu", "Game-1.pcm", "Game-12.pcm", "Game-x.pcm", "Game 2-1.pcm",
                                       "Game.sbi", "Game.sub", "Game.srm"};
    check(companions("Game.sfc", &beside) == "game.msu|Game-1.pcm|Game-12.pcm", "MSU-1: its tracks and no other game's");
    check(companions("Game.cue", &beside) == "Game.sbi" && companions("Game.ccd", &beside) == "Game.sbi|Game.sub" &&
              companions("Game.gba", &beside).empty(),
          "what goes with a disc when it's there");
    check(game_file_list_inside("disc 1/Game.bin") && !game_file_list_inside("../Game.bin") &&
              !game_file_list_inside("/etc/passwd") && !game_file_list_inside("a/../../b") &&
              !game_file_list_inside("C:/Game.bin") && !game_file_list_inside(""),
          "a list can't ask for files outside the game's folder");
}

static void test_is_save()
{
    std::string end;
    check(device_saves_is_save("Game.srm", "Game", &end) && end == ".srm", "save: .srm");
    check(device_saves_is_save("game.0.mcr", "Game", &end) && end == ".0.mcr", "save: a memory card, other capitals");
    check(device_saves_is_save("Game v1.1.rtc", "Game v1.1", nullptr), "save: a name with a dot");
    const char* others[9] = {"Game", "Game.", "Game 2.srm", "Game.v2.srm", "Game.state", "Game.state1", "Game.state1.png",
                             "Game.srm.tmp", "Gam.srm"};
    for (size_t i = 0; i < 9; i++)
    {
        check(!device_saves_is_save(others[i], "Game", nullptr), others[i]);
    }
    std::vector<std::string> places;
    device_saves_places("mGBA", "mGBA", "gba", "Game", &places);
    check(places.size() == 4 && places[0] == "mGBA" && places[1] == "gba" && places[2].empty() && places[3] == "mGBA/Game",
          "save: each place once, this device's own first");
}

static DeviceSavesGame saves_game(const char* address, const char* name, const char* content, const char* device)
{
    DeviceSavesGame game;
    game.core = "Gambatte";
    game.address = address;
    game.name = name;
    game.content = content;
    game.device_name = device;
    return game;
}

static std::string folder_of(const std::string& path, const DeviceSavesGame& game)
{
    std::string folder;
    return device_saves_folder(path.c_str(), &game, &folder) ? folder : std::string("(failed)");
}

static void test_folders(const std::string* scratch)
{
    std::string path = *scratch + "/device_saves.cfg";
    DeviceSavesGame first = saves_game("device:aa/ROMS/gb/Tetris.gb", "Tetris", "1111", "Living room");
    DeviceSavesGame same = saves_game("device:bb/games/Tetris.gb", "Tetris", "1111", "Steam Deck");
    DeviceSavesGame other = saves_game("device:cc/ROMS/Tetris.gb", "tetris", "2222", "NAS: big?");
    DeviceSavesGame other_again = saves_game("device:cc/ROMS/hacks/Tetris.gb", "Tetris", "3333", "NAS: big?");
    check(folder_of(path, first).empty(), "folder: the first of a name has the ordinary place");
    check(folder_of(path, same).empty(), "folder: the same game on another device shares it");
    std::string own = folder_of(path, other);
    check(own == "NAS_ big_", "folder: another game of that name has its device's");
    check(folder_of(path, other_again) == "NAS_ big_ 2", "folder: and a second one there, another");
    other.content = "4444";   // its file changed there
    check(folder_of(path, other) == own, "folder: it stays the same when the file changes");
    first.content = "5555";
    check(folder_of(path, first).empty(), "folder: also the ordinary one");
    DeviceSavesGame other_core = other;
    other_core.core = "SameBoy";
    check(folder_of(path, other_core) == own, "folder: another core keeps the game's folder");
    DeviceSavesGame moved = saves_game("device:ee/x/Tetris.gb", "Tetris", "4444", "Phone");
    moved.core = "mGBA";
    check(folder_of(path, moved) == own, "folder: the same game elsewhere too, by its content");
    DeviceSavesGame new_core = saves_game("device:ee/y/Tetris.gb", "Tetris", "7777", "Phone");
    new_core.core = "VBA-M";
    check(folder_of(path, new_core) == "Phone", "folder: a different game has its own with any core");
    DeviceSavesGame nameless = saves_game("device:dd/x/Tetris.gb", "Tetris", "6666", " .. ");
    check(folder_of(path, nameless) == "Device", "folder: a name that can't be a folder's");

    // A name with a space first is written without it, and is still its own.
    DeviceSavesGame spaced = saves_game("device:aa/ROMS/ Golf.gb", " Golf", "1", "Living room");
    DeviceSavesGame spaced_other = saves_game("device:cc/ROMS/ Golf.gb", " Golf", "2", "NAS");
    check(folder_of(path, spaced).empty() && folder_of(path, spaced_other) == "NAS" && folder_of(path, spaced_other) == "NAS",
          "folder: a name that starts with a space");

    // Records of before, made for each core alone: each stays as it is, and a
    // game never gets the folder another one has with that core.
    std::string old_path = *scratch + "/old_saves.cfg";
    const char* old_records = "[A/device:aa/Tetris.gb]\ncore = A\nname = Tetris\ncontent = 1\nfolder = \n\n"
                              "[A/device:bb/Tetris.gb]\ncore = A\nname = Tetris\ncontent = 2\nfolder = PC\n\n"
                              "[B/device:bb/Tetris.gb]\ncore = B\nname = Tetris\ncontent = 2\nfolder = \n";
    host_fs_write_file(old_path.c_str(), old_records, std::strlen(old_records));
    DeviceSavesGame old_game = saves_game("device:bb/Tetris.gb", "Tetris", "2", "PC");
    old_game.core = "A";
    check(folder_of(old_path, old_game) == "PC", "old records: kept with one core");
    old_game.core = "B";
    check(folder_of(old_path, old_game).empty(), "old records: and with the other");
    old_game.address = "device:aa/Tetris.gb";
    old_game.content = "1";
    old_game.device_name = "Phone";
    check(folder_of(old_path, old_game) == "Phone", "old records: the folder another game has with that core isn't taken");

    // A record that is there but can't be read (a folder in its place): no
    // folder is guessed, and it isn't replaced.
    std::string blocked = *scratch + "/blocked.cfg";
    host_fs_make_directories(blocked.c_str());
    check(folder_of(blocked, other) == "(failed)" && host_fs_is_directory(blocked.c_str()),
          "folder: an unreadable record stops the start and stays");

    std::string saves = *scratch + "/saves";
    check(!device_saves_has_any(saves.c_str(), "Tetris"), "has any: no folder, no save");
    host_fs_write_file((saves + "/Tetris 2.srm").c_str(), "x", 1);
    check(!device_saves_has_any(saves.c_str(), "Tetris"), "has any: another game's");
    host_fs_write_file((saves + "/Tetris.rtc").c_str(), "x", 1);
    check(device_saves_has_any(saves.c_str(), "Tetris"), "has any: any file of its name");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL no scratch folder given\n");
        return 1;
    }
    std::string scratch = std::string(argv[1]) + "/run-" +
                          std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    host_fs_make_directories(scratch.c_str());
    test_address();
    test_lists();
    test_is_save();
    test_folders(&scratch);
    return test_result("device game rules");
}

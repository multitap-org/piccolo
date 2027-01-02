// A game's four saves (save_files.h): where each goes, which was used last and
// where it came from, a newer save found elsewhere and when it isn't offered,
// and where a copy goes: over the same save further back, else to an empty one.
//
// Usage: piccolo_save_files_test <scratch folder>

#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "host_fs.h"
#include "save_files.h"
#include "test_check.h"

struct World
{
    std::string saves;
    std::string states;
    std::string record;
};

static void put(const std::string& path, const char* text, uint64_t date)
{
    check(host_fs_write_file(path.c_str(), text, std::char_traits<char>::length(text)) && host_fs_set_mtime(path.c_str(), date),
          "a file of the test is written");
}

static std::string read_text(const std::string& path)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_exists(path.c_str()) || !host_fs_read_file(path.c_str(), &data, &size))
    {
        return "(none)";
    }
    std::string text(reinterpret_cast<const char*>(data), size);
    delete[] data;
    return text;
}

static void clear(const World* world)
{
    std::error_code error;
    std::filesystem::remove_all(world->saves, error);
    std::filesystem::remove_all(world->states, error);
    host_fs_make_directories(world->saves.c_str());
    if (host_fs_exists(world->record.c_str()))
    {
        host_fs_remove_file(world->record.c_str());
    }
}

static SaveGame ruby(const World* world, const char* core)
{
    SaveGame game;
    game.directory = world->saves;
    game.folder = core;
    game.core = core;
    game.name = "Ruby";
    return game;
}

static void test_folders(const World* world)
{
    SaveGame game = ruby(world, "mgba_link");
    check(save_files_folder(&game, 1) == "mgba_link" && save_files_folder(&game, 3) == "mgba_link/console 3", "each save's folder");
    check(save_files_own_folder(1).empty() && save_files_own_folder(2) == "console 2", "and its part after save 1's");
}

static void test_four(const World* world)
{
    clear(world);
    SaveGame game = ruby(world, "mgba_link");
    const char* record = world->record.c_str();
    SaveFile files[SAVE_FILES_COUNT];
    save_files_read(record, &game, files);
    check(!files[0].used && !files[3].used && save_files_last(record, &game) == 1, "a new game: save 1, all empty");
    check(save_files_start(record, &game, 1) && !host_fs_exists(record), "save 1, as always: nothing to remember");

    put(world->saves + "/mgba_link/Ruby.srm", "MINE", 1000);
    put(world->saves + "/mgba_link/Ruby.rtc", "CLOCK", 9000);
    put(world->saves + "/mgba_link/Ruby 2.srm", "ANOTHER GAME", 9000);
    put(world->saves + "/mgba_link/Ruby.state1", "A STATE", 9000);
    put(world->saves + "/mgba_link/console 2/Ruby.srm", "THEIRS", 2000);
    save_files_read(record, &game, files);
    check(files[0].used && files[0].modified == 1000 && files[0].origin == SaveOrigin::here, "save 1: its date isn't the clock's");
    check(files[1].used && files[1].origin == SaveOrigin::console && files[1].console == 2, "save 2: a console's");

    save_files_start_console(record, &game, 2, 3);
    save_files_read(record, &game, files);
    check(files[1].console == 2, "a console on a used save: still who started it");
    save_files_start_console(record, &game, 3, 2);
    put(world->saves + "/mgba_link/console 3/Ruby.srm", "NEW", 3000);
    save_files_read(record, &game, files);
    check(files[2].origin == SaveOrigin::console && files[2].console == 2, "console 2 started save 3");

    save_files_new(record, &game, 4);
    check(!save_files_start(record, &game, 4), "NEW: no AUTO state is loaded");
    check(save_files_last(record, &game) == 4 && save_files_start(record, &game, 4), "the next time it is");
    save_files_read(record, &game, files);
    check(files[3].origin == SaveOrigin::here && !files[3].used, "save 4 was started here");
    save_files_from_device(record, &game, 1, "SHIELD");
    save_files_read(record, &game, files);
    check(files[0].origin == SaveOrigin::device && files[0].from == "SHIELD", "save 1 came from a device");

    game.states = world->states + "/mgba_link";
    put(world->states + "/mgba_link/console 4/Ruby.state.auto", "AUTO", 4000);
    save_files_read(record, &game, files);
    check(!files[3].used && files[3].resumes && files[3].modified == 4000, "played without saving: its AUTO state");
}

static void test_newer(const World* world)
{
    clear(world);
    const char* record = world->record.c_str();
    SaveGame beetle = ruby(world, "beetle_psx");
    SaveGame pcsx = ruby(world, "pcsx_rearmed");
    SaveSource newer;
    check(!save_files_newer(record, &beetle, &newer), "no save anywhere");

    // First here, then on the other core: copied, not asked again.
    put(world->saves + "/pcsx_rearmed/Ruby.srm", "DISC ONE", 1000);
    put(world->saves + "/pcsx_rearmed/Ruby.1.mcr", "CARD TWO", 1000);
    check(save_files_newer(record, &beetle, &newer) && newer.folder == "pcsx_rearmed" && newer.owner == "pcsx_rearmed",
          "a game with no save here: the other core's");
    bool updates = true;
    uint32_t place = save_files_place_for(record, &beetle, &newer, &updates);
    check(place == 1 && !updates, "it goes to save 1, empty");
    check(save_files_copy(record, &beetle, &newer, place), "copied");
    check(read_text(world->saves + "/beetle_psx/Ruby.srm") == "DISC ONE" &&
              !host_fs_exists((world->saves + "/beetle_psx/Ruby.1.mcr").c_str()),
          "only the .srm goes from one core to another");
    SaveFile files[SAVE_FILES_COUNT];
    save_files_read(record, &beetle, files);
    check(files[0].origin == SaveOrigin::copy && files[0].from == "pcsx_rearmed" && files[0].modified == 1000,
          "copied from there, with its date");
    check(!save_files_start(record, &beetle, 1), "and no AUTO state from before is loaded");
    check(!save_files_newer(record, &beetle, &newer), "the same save: nothing to ask");

    // Played here, back to the first core: brought up to date, over the same save.
    put(world->saves + "/beetle_psx/Ruby.srm", "DISC TWO", 2000);
    check(save_files_newer(record, &pcsx, &newer) && newer.folder == "beetle_psx", "back: the newer one is offered");
    place = save_files_place_for(record, &pcsx, &newer, &updates);
    check(place == 1 && updates, "over the save it was copied from, not played since");
    check(save_files_copy(record, &pcsx, &newer, place) && read_text(world->saves + "/pcsx_rearmed/Ruby.srm") == "DISC TWO" &&
              !host_fs_exists((world->saves + "/pcsx_rearmed/Ruby.1.mcr").c_str()),
          "its card 2 was the older save's: it goes");
    put(world->saves + "/pcsx_rearmed/Ruby.srm", "DISC THREE", 3000);
    check(save_files_newer(record, &beetle, &newer) && save_files_place_for(record, &beetle, &newer, &updates) == 1 && updates,
          "and here again");

    // Played on both sides: a save of its own.
    put(world->saves + "/beetle_psx/Ruby.srm", "MY OWN WAY", 2500);
    check(save_files_newer(record, &beetle, &newer) && save_files_place_for(record, &beetle, &newer, &updates) == 2 && !updates,
          "played on both: nothing is written over");

    // No: not asked again until it changes.
    save_files_decline(record, &beetle, &newer);
    check(!save_files_newer(record, &beetle, &newer), "declined");
    put(world->saves + "/pcsx_rearmed/Ruby.srm", "DISC FOUR", 4000);
    check(save_files_newer(record, &beetle, &newer), "it changed: asked again");

    // An older one isn't offered, nor is a console's.
    put(world->saves + "/beetle_psx/Ruby.srm", "THE NEWEST", 5000);
    check(!save_files_newer(record, &beetle, &newer), "the one here is newer");
    put(world->saves + "/pcsx_rearmed/console 2/Ruby.srm", "A FRIEND'S", 6000);
    check(!save_files_newer(record, &beetle, &newer), "what a console played isn't offered");
    save_files_start(record, &pcsx, 2);
    check(save_files_newer(record, &beetle, &newer) && newer.number == 2, "unless it is the save in use there");
}

static void test_places(const World* world)
{
    clear(world);
    const char* record = world->record.c_str();
    SaveGame game = ruby(world, "mgba_link");
    put(world->saves + "/mgba/Ruby.srm", "TWIN", 4000);
    put(world->saves + "/mgba/Ruby.rtc", "CLOCK", 4000);
    put(world->saves + "/mgba_link/Ruby/Ruby.srm", "BY GAME", 3000);
    put(world->saves + "/Ruby.srm", "ALL TOGETHER", 2000);
    put(world->saves + "/console 2/Ruby.srm", "AN OLD CONSOLE'S", 1000);
    put(world->saves + "/mgba_link/NAS/Ruby.srm", "ANOTHER GAME WITH ITS NAME", 9000);
    std::vector<SaveSource> sources;
    save_files_sources(&game, &sources);
    check(sources.size() == 4 && sources[0].folder == "mgba" && sources[1].folder == "mgba_link/Ruby" && sources[2].folder.empty() &&
              sources[3].folder == "console 2" && sources[3].number == 2,
          "every place, the newest first; never the other game's");
    bool updates = false;
    check(save_files_place_for(record, &game, &sources[0], &updates) == 1 && save_files_copy(record, &game, &sources[0], 1) &&
              read_text(world->saves + "/mgba_link/Ruby.rtc") == "CLOCK",
          "a core and its twin: the clock too");

    for (uint32_t number = 2; number <= SAVE_FILES_COUNT; number++)
    {
        put(world->saves + "/" + save_files_folder(&game, number) + "/Ruby.srm", "USED", 100 * number);
    }
    check(save_files_place_for(record, &game, &sources[1], &updates) == 0, "all four used: the player says which one goes");
    check(save_files_copy(record, &game, &sources[1], 3) && read_text(world->saves + "/mgba_link/console 3/Ruby.srm") == "BY GAME",
          "over the one chosen");

    game.alone = true;
    game.folder = "mgba_link/NAS";
    SaveSource newer;
    save_files_sources(&game, &sources);
    check(sources.size() == 1 && !save_files_newer(record, &game, &newer), "a game with another's name: only its own");
}

static void test_unreadable_record(const World* world)
{
    clear(world);
    SaveGame game = ruby(world, "mgba");
    host_fs_make_directories(world->record.c_str());   // (a folder in its place: it can't be read)
    SaveFile files[SAVE_FILES_COUNT];
    save_files_read(world->record.c_str(), &game, files);
    check(save_files_last(world->record.c_str(), &game) == 1 && save_files_start(world->record.c_str(), &game, 2),
          "a record that can't be read: save 1, and the game starts");
    std::error_code error;
    std::filesystem::remove_all(world->record, error);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL usage: piccolo_save_files_test <scratch folder>\n");
        return 1;
    }
    World world;
    world.saves = std::string(argv[1]) + "/saves";
    world.states = std::string(argv[1]) + "/states";
    world.record = std::string(argv[1]) + "/save_files.cfg";
    test_folders(&world);
    test_four(&world);
    test_newer(&world);
    test_places(&world);
    test_unreadable_record(&world);
    return test_result("save files");
}

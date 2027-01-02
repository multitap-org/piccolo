// LOAD GAME with the core asked after: the cores for a file, an archive's files, the standalone cores
// (START CORE's), which cores LOAD GAME offers.

#include <cstdio>
#include <cstring>
#include <memory>
#include <utility>

#include "load_game_rules.h"
#include "test_check.h"

static void add(CoreCatalog* catalog, const char* name, const char* extensions, bool usable, bool alone)
{
    LibretroCoreInfo* info = &catalog->entries[catalog->count].info;
    *info = LibretroCoreInfo{};
    info->usable = usable;
    info->supports_no_game = alone;
    std::snprintf(info->name, sizeof(info->name), "%s", name);
    std::snprintf(info->extensions, sizeof(info->extensions), "%s", extensions);
    catalog->count++;
}

static ArchiveEntry entry(const char* name)
{
    ArchiveEntry made;
    made.name = name;
    return made;
}

static float letters(const void*, const char* text)
{
    return static_cast<float>(std::strlen(text));
}

static bool path_end_is(const char* path, float room, const char* expected)
{
    char shown[128] = {};
    load_game_path_end(path, room, letters, nullptr, shown, sizeof(shown));
    return std::strcmp(shown, expected) == 0;
}

int main()
{
    static CoreCatalog catalog;
    catalog.count = 0;
    add(&catalog, "Gambatte", "gb|gbc", true, false);
    add(&catalog, "SameBoy", "gb|gbc", true, false);
    add(&catalog, "Snes9x", "sfc|smc", true, false);
    add(&catalog, "Broken", "nes", false, true);
    add(&catalog, "Piccobots", "bots", true, true);

    std::vector<int32_t> cores;
    load_game_cores_for(&catalog, "2048.gb", &cores);
    check(cores.size() == 2 && cores[0] == 0 && cores[1] == 1, "two cores for a .gb");
    // The catalog read again while the question is up, in another order.
    std::snprintf(catalog.entries[0].file_name, sizeof(catalog.entries[0].file_name), "gambatte_libretro.so");
    std::snprintf(catalog.entries[1].file_name, sizeof(catalog.entries[1].file_name), "sameboy_libretro.so");
    std::snprintf(catalog.directory, sizeof(catalog.directory), "/cores");
    std::vector<LoadGameCore> choices;
    load_game_core_choices(&catalog, &cores, "/cores/sameboy_libretro.so", &choices);
    std::swap(catalog.entries[0], catalog.entries[2]);
    check(choices.size() == 2 && choices[0].name == "SameBoy" && choices[0].path == "/cores/sameboy_libretro.so" &&
              choices[1].name == "Gambatte" && choices[1].path == "/cores/gambatte_libretro.so",
          "the choices: the last core first, and each stays itself");
    std::swap(catalog.entries[0], catalog.entries[2]);
    load_game_cores_for(&catalog, "game.sfc", &cores);
    check(cores.size() == 1 && cores[0] == 2, "one core: it starts at once");
    check(load_game_opens(&catalog, "GAME.SFC"), "any case");
    check(!load_game_opens(&catalog, "game.nes"), "a core that can't be used opens nothing");
    load_game_cores_for(&catalog, "notes.txt", &cores);
    check(cores.size() == 4, "a file nothing opens (SHOW ALL FILES): every usable core");
    load_game_standalone(&catalog, &cores);
    check(cores.size() == 1 && cores[0] == 4, "the standalone cores, usable ones");

    std::vector<ArchiveEntry> entries;
    std::string single;
    entries.push_back(entry("readme.txt"));
    entries.push_back(entry("dir/libbet.gb"));
    entries.push_back(entry("__MACOSX/._libbet.gb"));
    check(load_game_archive_files(&catalog, &entries, &single) == 1 && single == "dir/libbet.gb", "one game in an archive");
    entries.push_back(entry("other.sfc"));
    check(load_game_archive_files(&catalog, &entries, &single) == 2 && single.empty(), "two: opened as a folder");
    load_game_archive_cores(&catalog, "compo.zip", &cores);
    check(cores.empty(), "no core takes archives: LOAD opens it as a folder");
    add(&catalog, "FinalBurn Neo", "zip|7z", true, false);
    load_game_archive_cores(&catalog, "compo.zip", &cores);
    check(cores.size() == 1 && cores[0] == 5, "the cores that take archives");

    // A standalone core (no game, no extensions: it would accept any file)
    // isn't LOAD GAME's; one that does both (Piccobots, DOSBox) is.
    add(&catalog, "2048", "", true, true);
    check(!load_game_loads_games(&catalog.entries[6].info), "a standalone core loads no games");
    check(load_game_loads_games(&catalog.entries[4].info), "a core that also starts alone loads games");
    check(!load_game_opens(&catalog, "notes.txt"), "a standalone core doesn't open every file");
    load_game_cores_for(&catalog, "notes.txt", &cores);
    check(cores.size() == 5 && cores[3] == 4 && cores[4] == 5, "SHOW ALL FILES: every core that loads games, no standalone one");
    load_game_standalone(&catalog, &cores);
    check(cores.size() == 2 && cores[0] == 4 && cores[1] == 6, "STANDALONE CORES: both kinds");

    check(path_end_is("/roms/snes", 10.0f, "/roms/snes"), "a path that fits: whole");
    check(path_end_is("/storage/piccolo/games", 12.0f, "...olo/games"), "a long one loses its start");
    check(path_end_is("/a\xC3\xB1" "bcd", 6.0f, "...bcd"), "never half a letter");
    return test_result("load game rules");
}

// LOAD GAME with the core asked after: the cores for a file, an archive's files, the standalone cores
// (START CORE's), which cores LOAD GAME offers.

#include <cstdio>
#include <cstring>
#include <memory>

#include "load_game_rules.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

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

    check(load_game_path_end("/roms/snes", 10.0f, letters, nullptr) == "/roms/snes", "a path that fits: whole");
    check(load_game_path_end("/storage/piccolo/games", 12.0f, letters, nullptr) == "...olo/games", "a long one loses its start");
    check(load_game_path_end("/a\xC3\xB1" "bcd", 6.0f, letters, nullptr) == "...bcd", "never half a letter");
    if (g_failures == 0)
    {
        std::printf("load game rules: all checks passed\n");
    }
    return g_failures;
}

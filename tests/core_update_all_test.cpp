// Checks CORE MANAGER's UPDATE ALL (core_update_all.h) with no window and no
// network: which cores are listed (the SHOW switches), which one is next (an
// outdated listed one; not the running core; only free ones when the updater
// is free_only), and the job's steps: it stays while the downloader is busy,
// stops on an error and when none is left. Also CAN'T BE USED: which of the
// catalog's files are listed, and that each carries the catalog's reason,
// from a real scan of a scratch folder (a file that isn't a core, and one a
// left peek marker says crashed the app).
//
// The updater is set up by hand (an index, an installed.cfg and files in a
// scratch cores folder); it is never initialized, so core_updater_install
// refuses (it sets the error message) instead of downloading: the test
// cannot see a real install start. That is the downloader's own test
// (frontend_core_updater_test).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "core_update_all.h"
#include "host_fs.h"
#include "settings_file.h"
#include "test_check.h"

static void add_core(CoreUpdater* updater, const char* file, bool free, CoreType type, bool installed, bool outdated)
{
    CoreIndexEntry entry;
    entry.name = file;
    entry.file = file;
    entry.commit = "new";
    entry.library_sha256 = "sha";
    entry.free = free;
    entry.type = type;
    updater->index.entries.push_back(entry);
    if (!installed)
    {
        return;
    }
    std::string path = updater->cores_dir + "/" + file;
    host_fs_write_file(path.c_str(), "x", 1);
    std::string text = std::string("[") + file + "]\ncommit = " + (outdated ? "old" : "new") + "\nsha256 = sha\n";
    SettingsFile parsed;
    settings_file_parse(&parsed, text.c_str(), text.size(), "test");
    for (size_t i = 0; i < parsed.sections.size(); i++)
    {
        updater->installed.sections.push_back(parsed.sections[i]);
    }
}

// CAN'T BE USED from a catalog made by hand: only the unusable files, in the
// catalog's order, the reason pointing at the entry's; `max` is kept.
static void test_unusable_listing()
{
    CoreCatalog* catalog = new CoreCatalog{};
    const char* files[4] = {"a_libretro.so", "b_libretro.so", "c_libretro.so", "d_libretro.so"};
    const bool usable[4] = {true, false, true, false};
    for (int32_t i = 0; i < 4; i++)
    {
        CoreCatalogEntry* entry = &catalog->entries[i];
        std::snprintf(entry->file_name, sizeof(entry->file_name), "%s", files[i]);
        entry->info.usable = usable[i];
    }
    std::snprintf(catalog->entries[1].info.error, sizeof(catalog->entries[1].info.error), "%s", "a reason");
    catalog->entries[1].info.error_code = LibretroCoreError::missing_symbol;
    catalog->count = 4;

    CoreUnusable unusable[CORE_CATALOG_MAX];
    int32_t count = core_update_all_unusable(catalog, unusable, CORE_CATALOG_MAX);
    check(count == 2, "only the unusable files are listed");
    check(count == 2 && std::strcmp(unusable[0].file_name, "b_libretro.so") == 0 &&
              std::strcmp(unusable[1].file_name, "d_libretro.so") == 0,
          "in the catalog's order");
    check(count == 2 && std::strcmp(unusable[0].reason, "a reason") == 0, "the reason is the catalog's");
    check(count == 2 && unusable[1].reason[0] == '\0', "no reason given: empty (the window says its own)");
    check(count == 2 && unusable[0].code == LibretroCoreError::missing_symbol, "the code is the catalog's");
    check(count == 2 && unusable[1].code == LibretroCoreError::none, "no code given: none");
    check(core_update_all_unusable(catalog, unusable, 1) == 1, "at most max");
    catalog->count = 0;
    check(core_update_all_unusable(catalog, unusable, CORE_CATALOG_MAX) == 0, "an empty catalog lists none");
    delete catalog;
}

// CAN'T BE USED from a real scan: a file that isn't a library, and one whose
// peek "crashed the app" (the marker the catalog leaves, written by hand).
// Both listed, each with the reason the host or the catalog gave.
static void test_unusable_scan(const std::string* scratch)
{
    std::string cores = *scratch + "/catalog_cores";
    std::string cache = *scratch + "/catalog_cache.cfg";
    host_fs_make_directories(cores.c_str());
    host_fs_remove_file(cache.c_str());
    std::string broken = cores + "/broken_libretro.so";
    std::string crashed = cores + "/crashed_libretro.so";
    check(host_fs_write_file(broken.c_str(), "not a library", 13), "write the broken core");
    check(host_fs_write_file(crashed.c_str(), "not a library either", 20), "write the crashed core");

    SDL_PathInfo info = {};
    check(SDL_GetPathInfo(crashed.c_str(), &info), "file info of the crashed core");
    char marker[512] = {};
    std::snprintf(marker, sizeof(marker), "[crashed_libretro.so]\nsize=%llu\nmtime=%lld\n",
                  static_cast<unsigned long long>(info.size), static_cast<long long>(info.modify_time));
    std::string marker_path = cache + ".peeking";
    check(host_fs_write_file(marker_path.c_str(), marker, std::strlen(marker)), "write the peek marker");

    CoreCatalog* catalog = new CoreCatalog{};
    core_catalog_init(catalog, cores.c_str(), cache.c_str());
    core_catalog_scan(catalog, nullptr);
    CoreUnusable unusable[CORE_CATALOG_MAX];
    int32_t count = core_update_all_unusable(catalog, unusable, CORE_CATALOG_MAX);
    check(count == 2, "both files can't be used");
    if (count == 2)
    {
        check(std::strcmp(unusable[0].file_name, "broken_libretro.so") == 0, "the broken file is first (by name)");
        check(unusable[0].reason[0] != '\0', "the broken file says why");
        check(std::strcmp(unusable[1].file_name, "crashed_libretro.so") == 0, "the crashed file is second");
        check(unusable[1].reason[0] != '\0', "the crashed file says why");
        check(std::strcmp(unusable[0].reason, unusable[1].reason) != 0, "each with its own reason");
        check(unusable[0].code == LibretroCoreError::cant_load, "the broken file: can't be loaded");
        check(unusable[1].code == LibretroCoreError::crashed, "the crashed file: crashed");
    }
    delete catalog;
}

// Each reason in piccolo's words (strings.txt has every key host-libretro
// names); none and unknown leave it to the catalog's text.
static void test_unusable_texts()
{
    struct Expected
    {
        LibretroCoreError code;
        Str               text;
    };
    const Expected expected[] = {
        {LibretroCoreError::path_too_long, Str::core_error_path_too_long},
        {LibretroCoreError::already_loaded, Str::core_error_already_loaded},
        {LibretroCoreError::cant_load, Str::core_error_cant_load},
        {LibretroCoreError::missing_symbol, Str::core_error_missing_symbol},
        {LibretroCoreError::api_version, Str::core_error_api_version},
        {LibretroCoreError::crashed, Str::core_error_crashed},
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
    {
        Str text = Str::count;
        check(core_unusable_text(expected[i].code, &text) && text == expected[i].text,
              libretro_core_error_key(expected[i].code));
        // The English stays the library's (the log's words, piccoletto's).
        check(std::strcmp(piccolo_strings_table()[static_cast<size_t>(expected[i].text)].english,
                          libretro_core_error_english(expected[i].code)) == 0,
              "the English is host-libretro's");
    }
    Str text = Str::count;
    check(!core_unusable_text(LibretroCoreError::none, &text), "none: no words");
    check(!core_unusable_text(LibretroCoreError::unknown, &text), "unknown: the catalog's text");
    check(std::strcmp(piccolo_strings_table()[static_cast<size_t>(Str::core_error_unknown)].english,
                      libretro_core_error_english(LibretroCoreError::unknown)) == 0,
          "NOT A USABLE CORE is host-libretro's too");
}

// SYSTEM's list: each system once, by name, of the listed cores only.
static void test_systems()
{
    CoreUpdater updater;
    CoreIndexEntry one;
    one.file = "one_libretro.so";
    one.free = true;
    one.systems = "Game Boy|Game Boy Color";
    updater.index.entries.push_back(one);
    one.file = "two_libretro.so";
    one.systems = "Game Boy Advance|Game Boy";
    updater.index.entries.push_back(one);
    one.file = "old_libretro.so";
    one.type = CoreType::legacy;
    one.systems = "NES";
    updater.index.entries.push_back(one);
    CoresShow show;
    std::vector<std::string> systems;
    core_update_all_systems(&show, &updater, &systems);
    check(systems.size() == 3 && systems[0] == "Game Boy" && systems[1] == "Game Boy Advance" && systems[2] == "Game Boy Color",
          "systems: each once, by name, without a hidden core's");
    show.legacy = true;
    core_update_all_systems(&show, &updater, &systems);
    check(systems.size() == 4 && systems[3] == "NES", "systems: the hidden core's once it is listed");
    const CoreIndexEntry* first = &updater.index.entries[0];
    check(core_update_all_has_system(first, "Game Boy") && core_update_all_has_system(first, "Game Boy Color"), "a core has both its systems");
    check(!core_update_all_has_system(first, "Game Boy Advance") && !core_update_all_has_system(first, "Game"), "...and no part of a name");
    check(core_update_all_has_system(first, ""), "ALL SYSTEMS: every core");
}

int main(int argc, char** argv)
{
    std::string scratch = argc > 1 ? argv[1] : "core_update_all_test";
    host_fs_make_directories(scratch.c_str());
    // CAN'T BE USED doesn't need the downloader.
    test_unusable_listing();
    test_unusable_texts();
    test_unusable_scan(&scratch);
    if (!core_updater_available())
    {
        if (g_test_failures == 0)
        {
            std::printf("core update all: all checks passed (no downloader in this build: the rest skipped)\n");
        }
        return g_test_failures == 0 ? 0 : 1;
    }

    CoreUpdater updater;
    updater.cores_dir = scratch;
    // 0 outdated and free; 1 up to date; 2 outdated, non-free; 3 not installed, free; 4 not installed, legacy;
    // 5 outdated and free (the running one); 6 not installed, non-free; 7 outdated and free, experimental
    add_core(&updater, "a_libretro.so", true, CoreType::main, true, true);
    add_core(&updater, "b_libretro.so", true, CoreType::main, true, false);
    add_core(&updater, "c_libretro.so", false, CoreType::main, true, true);
    add_core(&updater, "d_libretro.so", true, CoreType::main, false, false);
    add_core(&updater, "e_libretro.so", true, CoreType::legacy, false, false);
    add_core(&updater, "f_libretro.so", true, CoreType::main, true, true);
    add_core(&updater, "g_libretro.so", false, CoreType::main, false, false);
    add_core(&updater, "h_libretro.so", true, CoreType::experimental, true, true);

    CoresShow none;
    CoresShow all;
    all.non_free = true;
    all.legacy = true;
    all.experimental = true;

    check(core_update_all_listed(&none, &updater, 0), "an installed core is listed");
    check(core_update_all_listed(&none, &updater, 2), "an installed non-free core is always listed");
    check(core_update_all_listed(&none, &updater, 7), "an installed experimental core is always listed");
    check(core_update_all_listed(&none, &updater, 3), "a free main core that is not installed is listed");
    check(!core_update_all_listed(&none, &updater, 4), "a legacy core is hidden without its switch");
    check(!core_update_all_listed(&none, &updater, 6), "a non-free core is hidden without its switch");
    check(core_update_all_listed(&all, &updater, 4), "a legacy core shows with its switch");
    check(core_update_all_listed(&all, &updater, 6), "a non-free core shows with its switch");
    CoresShow legacy_only;
    legacy_only.legacy = true;
    check(core_update_all_listed(&legacy_only, &updater, 4) && !core_update_all_listed(&legacy_only, &updater, 6),
          "the switches are independent");

    check(core_updater_status(&updater, 0) == CoreStatus::update, "the test's outdated core reads as an update");
    check(core_update_all_next(&none, &updater, "") == 0, "the first outdated listed core is next");
    check(core_update_all_next(&none, &updater, "a_libretro.so") == 2, "the running core is skipped");
    updater.free_only = true;
    check(core_update_all_next(&none, &updater, "a_libretro.so") == 5, "non-free cores are skipped when free_only");
    check(core_update_all_next(&none, &updater, "a_libretro.so") != 2, "...even if they are listed");
    updater.free_only = false;
    check(core_update_all_next(&none, &updater, "") == 0, "no running core");

    CoreUpdater small;
    small.cores_dir = scratch;
    add_core(&small, "a_libretro.so", true, CoreType::main, true, true);
    add_core(&small, "b_libretro.so", true, CoreType::main, true, false);
    check(core_update_all_next(&none, &small, "a_libretro.so") == -1, "nothing left: -1");

    // The job.
    test_systems();
    CoreUpdateAll job;
    check(!job.active, "a job starts stopped");
    small.message_is_error = true;
    core_update_all_start(&job, &small);
    check(job.active && !small.message_is_error, "start makes it active and forgets the last error");

    small.state = CoreUpdaterState::installing;
    core_update_all_step(&job, &small, &none, "");
    check(job.active, "a busy downloader leaves the job as it is");
    small.state = CoreUpdaterState::idle;

    core_update_all_step(&job, &small, &none, "");   // the next core is a: the install is refused (not initialized)
    check(small.message_is_error, "the install of the next core was asked (and refused here)");
    check(job.active, "the job goes on until it sees the error");
    core_update_all_step(&job, &small, &none, "");
    check(!job.active, "an error stops the job");

    core_update_all_start(&job, &small);
    core_update_all_step(&job, &small, &none, "a_libretro.so");
    check(!job.active, "nothing left stops the job");
    check(!small.message_is_error, "...without an error");

    core_update_all_start(&job, &small);
    core_update_all_stop(&job);
    small.state = CoreUpdaterState::idle;
    core_update_all_step(&job, &small, &none, "");
    check(!job.active && !small.message_is_error, "a stopped job installs nothing");

    return test_result("core update all");
}

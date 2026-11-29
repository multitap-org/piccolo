// Checks TOOLS > CORES' UPDATE ALL (core_update_all.h) with no window and no
// network: which cores are listed (the SHOW switches), which one is next (an
// outdated listed one; not the running core; only free ones when the updater
// is free_only), and the job's steps: it stays while the downloader is busy,
// stops on an error and when none is left.
//
// The updater is set up by hand (an index, an installed.cfg and files in a
// scratch cores folder); it is never initialized, so core_updater_install
// refuses (it sets the error message) instead of downloading: the test
// cannot see a real install start. That is the downloader's own test
// (frontend_core_updater_test).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <string>

#include "core_update_all.h"
#include "host_fs.h"
#include "settings_file.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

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

int main(int argc, char** argv)
{
    if (!core_updater_available())
    {
        std::printf("core update all: all checks passed (no downloader in this build: skipped)\n");
        return 0;
    }
    std::string scratch = argc > 1 ? argv[1] : "core_update_all_test";
    host_fs_make_directories(scratch.c_str());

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

    if (g_failures == 0)
    {
        std::printf("core update all: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

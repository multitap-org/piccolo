// What the window of a game on its way from another device says
// (device_game_window.h), no GUI: the copy's line, and each reason it can't
// start with the answers it offers.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <string>

#include "device_game_window.h"
#include "piccolo_text.h"
#include "test_check.h"

static DeviceGameWindowState state_of(const DeviceGameStatus* status, bool link_busy)
{
    DeviceGameWindowFacts facts;
    facts.status = status;
    facts.game = "Metroid Fusion";
    facts.device = "Living room";
    facts.link_busy = link_busy;
    facts.rate_kbps = 95000;
    facts.free_bytes = 12ull * 1024 * 1024;
    DeviceGameWindowState state;
    static Localization english;
    localization_init(&english, piccolo_strings_table(), text_id(Str::count));
    device_game_window_state(&state, &facts, &english);
    return state;
}

static DeviceGameStatus failed(DeviceGameFailure failure)
{
    DeviceGameStatus status;
    status.step = DeviceGameStep::failed;
    status.failure = failure;
    status.total = 32ull * 1024 * 1024;
    return status;
}

static void test_copying()
{
    DeviceGameStatus status;
    status.step = DeviceGameStep::copying;
    status.copied = 5ull * 1024 * 1024;
    status.total = 10ull * 1024 * 1024;
    status.file_number = 1;
    status.file_count = 1;
    DeviceGameWindowState one = state_of(&status, false);
    check(one.bar && one.progress == 0.5f && one.under == "5.0 MB OF 10.0 MB · 95.0 MBIT/S", "copying: one file");
    check(!one.again && !one.without_save && !one.only_ok, "copying: CANCEL alone");
    status.file_number = 4;
    status.file_count = 7;
    DeviceGameWindowState several = state_of(&status, false);
    check(several.under == "FILE 4 OF 7 · 5.0 MB OF 10.0 MB · 95.0 MBIT/S", "copying: several files");
    status.total = 0;
    check(state_of(&status, false).progress == 0.0f, "copying: nothing counted yet");
}

static void test_failures()
{
    DeviceGameStatus away = failed(DeviceGameFailure::away);
    DeviceGameWindowState not_connected = state_of(&away, false);
    DeviceGameWindowState busy = state_of(&away, true);
    check(not_connected.again && not_connected.lines.size() == 1 &&
              not_connected.lines[0].find("Living room") < not_connected.lines[0].find("Metroid Fusion"),
          "away: the device, then the game, and TRY AGAIN");
    check(busy.again && busy.lines[0].find("Living room") == std::string::npos, "FILE MANAGER copies: not the device's fault");

    DeviceGameStatus save = failed(DeviceGameFailure::save_failed);
    DeviceGameWindowState without = state_of(&save, false);
    check(without.again && without.without_save && !without.only_ok && without.lines.size() == 2, "the save: three answers");

    DeviceGameStatus missing = failed(DeviceGameFailure::files_missing);
    missing.names.push_back("Track 2.bin");
    DeviceGameWindowState files = state_of(&missing, false);
    check(files.only_ok && !files.again && files.files.size() == 1 && files.files[0] == "Track 2.bin", "missing files: listed, OK");

    DeviceGameStatus space = failed(DeviceGameFailure::no_space);
    DeviceGameWindowState full = state_of(&space, false);
    check(full.only_ok && full.lines[0].find("32.0 MB") != std::string::npos && full.lines[0].find("12.0 MB") != std::string::npos,
          "no space: what it needs and what's free");

    const DeviceGameFailure every[] = {DeviceGameFailure::away,          DeviceGameFailure::not_allowed, DeviceGameFailure::not_found,
                                       DeviceGameFailure::files_missing, DeviceGameFailure::files_outside, DeviceGameFailure::no_space,
                                       DeviceGameFailure::copy_failed,   DeviceGameFailure::cache_failed,  DeviceGameFailure::save_failed,
                                       DeviceGameFailure::save_unknown,  DeviceGameFailure::record_failed};
    for (size_t i = 0; i < sizeof(every) / sizeof(every[0]); i++)
    {
        DeviceGameStatus status = failed(every[i]);
        DeviceGameWindowState state = state_of(&status, false);
        check(!state.lines.empty() && state.again != state.only_ok && !state.bar, "every failure says why, with TRY AGAIN or OK");
    }
}

int main()
{
    test_copying();
    test_failures();
    return test_result("device game window: all checks passed");
}

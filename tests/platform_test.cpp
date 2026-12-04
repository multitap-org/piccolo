// Checks platform.h's functions with no window: the local time conversion, and
// what counts as a console.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <ctime>

#include "platform.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static bool console(bool tv, bool gamepad, const char* maker, const char* model)
{
    PlatformDevice device;
    device.tv = tv;
    device.built_in_gamepad = gamepad;
    std::snprintf(device.maker, sizeof(device.maker), "%s", maker);
    std::snprintf(device.model, sizeof(device.model), "%s", model);
    return platform_is_console(&device);
}

static void test_console()
{
    check(!console(false, false, "", ""), "a desktop isn't a console");
    check(!console(false, false, "Google", "Pixel 8"), "a phone isn't");
    check(console(true, false, "Sony", "BRAVIA"), "a TV is");
    check(console(false, true, "Retroid", "Pocket 5"), "a built-in gamepad is");
    check(console(false, false, "NVIDIA", "SHIELD Portable"), "the SHIELD Portable by name");
    check(console(false, false, "nvidia", "shield portable"), "in any case");
    check(!console(false, false, "NVIDIA", "SHIELD Tablet"), "not another SHIELD");
    check(!console(false, false, "NVIDIA", "SHIELD Portable 2"), "not a longer name");
    check(!console(false, false, "Other", "SHIELD Portable"), "not another maker's");
}

int main()
{
    test_console();
    // Noon UTC on 2024-06-15 is the 14th, 15th or 16th somewhere, and noon
    // within a day of it everywhere.
    std::tm local = {};
    check(platform_local_time(static_cast<std::time_t>(1718452800), &local), "a time converts");
    check(local.tm_year == 124 && local.tm_mon == 5, "June 2024");
    check(local.tm_mday >= 14 && local.tm_mday <= 16, "the day is within one of the UTC day");

    std::tm epoch = {};
    check(platform_local_time(0, &epoch), "the epoch converts");
    check(epoch.tm_year == 69 || epoch.tm_year == 70, "1969 or 1970");

    if (g_failures == 0)
    {
        std::printf("platform_test: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

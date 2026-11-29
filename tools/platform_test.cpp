// Checks platform.h's functions with no window: the local time conversion.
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

int main()
{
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

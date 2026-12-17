// Checks the pacing of a loop with no game frame (src/app/idle_pace.h): the
// display's rate or 60, no sleep where the present already waited for vsync,
// a cap where it didn't.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "idle_pace.h"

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
    constexpr uint64_t MS = 1000000;
    constexpr uint64_t START = 5000 * MS;

    // An unknown (or unbelievable) refresh paces at 60.
    check(idle_pace_hz(0.0) == 60.0, "an unknown refresh is 60 Hz");
    check(idle_pace_hz(10000.0) == 60.0, "an unbelievable refresh is 60 Hz");
    check(idle_pace_hz(144.0) == 144.0, "a known refresh is kept");
    check(idle_pace_period_ns(0.0) == idle_pace_period_ns(60.0), "no game + unknown Hz paces as 60 Hz");

    // The first idle loop has nothing to measure from.
    check(idle_pace_sleep_ns(0, START, 60.0) == 0, "the first idle loop doesn't sleep");

    // FIFO that waits: a whole refresh went by in the present, no sleep.
    check(idle_pace_sleep_ns(START, START + 1000 * MS / 60, 60.0) == 0, "a present that waited for vsync: no sleep");
    check(idle_pace_sleep_ns(START, START + 1000 * MS / 144, 144.0) == 0, "the same at 144 Hz");

    // MAILBOX / IMMEDIATE with no game: the loop took half a millisecond, so it
    // sleeps the rest of the period; at most about 1.1 loops per refresh.
    uint64_t sleep = idle_pace_sleep_ns(START, START + MS / 2, 60.0);
    check(sleep > 14 * MS && sleep < 15 * MS, "a present that didn't wait is capped near the refresh");
    uint64_t loop = MS / 2 + sleep;
    check(1000.0 * MS / static_cast<double>(loop) < 60.0 * 1.12, "no more than about 1.1 loops per refresh");
    check(idle_pace_sleep_ns(START, START + MS / 2, 0.0) == sleep, "unknown Hz caps like 60 Hz");

    if (g_failures == 0)
    {
        std::printf("idle pace: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

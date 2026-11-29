// Checks the speed test's summary (speed_summary.h) with no window and no
// network: a first result, a better clean one replacing it, a lossy one not
// counting as the best, a lower step starting a new test, the two directions
// apart and the results kept per device key.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <vector>

#include "speed_summary.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static NetSpeedResult step(NetSpeedDirection direction, uint32_t asked, uint32_t got, uint16_t loss)
{
    NetSpeedResult result;
    result.direction = direction;
    result.asked_kbps = asked;
    result.got_kbps = got;
    result.loss_per_mille = loss;
    return result;
}

static void make_key(uint8_t* key, uint8_t value)
{
    std::memset(key, value, NET_KEY_SIZE);
}

int main()
{
    uint8_t key_a[NET_KEY_SIZE];
    uint8_t key_b[NET_KEY_SIZE];
    make_key(key_a, 1);
    make_key(key_b, 2);
    std::vector<NetSpeedSummary> results;

    check(speed_summary_find(&results, key_a) == nullptr, "nothing before the first result");
    check(speed_summary_find(nullptr, key_a) == nullptr, "no list, no entry");

    NetSpeedResult first = step(NetSpeedDirection::down, 1000, 950, 0);
    speed_summary_add(&results, key_a, &first);
    const NetSpeedSummary* summary = speed_summary_find(&results, key_a);
    check(summary != nullptr && results.size() == 1, "the first result makes the entry");
    check(summary != nullptr && summary->down_kbps == 950 && summary->down_tested, "the first clean rate is the best");
    check(summary != nullptr && summary->up_kbps == 0 && !summary->up_tested, "the other direction is untouched");

    NetSpeedResult better = step(NetSpeedDirection::down, 2000, 1800, NET_SPEED_SUMMARY_MAX_LOSS);
    speed_summary_add(&results, key_a, &better);
    summary = speed_summary_find(&results, key_a);
    check(summary->down_kbps == 1800, "a better clean one (at the loss limit) replaces it");
    check(summary->down_last_asked == 2000, "the last asked follows the step");

    NetSpeedResult lossy = step(NetSpeedDirection::down, 4000, 3900, static_cast<uint16_t>(NET_SPEED_SUMMARY_MAX_LOSS + 1));
    speed_summary_add(&results, key_a, &lossy);
    summary = speed_summary_find(&results, key_a);
    check(summary->down_kbps == 1800, "a lossy one above the limit does not count");

    NetSpeedResult worse = step(NetSpeedDirection::down, 5000, 100, 0);
    speed_summary_add(&results, key_a, &worse);
    check(speed_summary_find(&results, key_a)->down_kbps == 1800, "a clean one below the best does not replace it");

    NetSpeedResult up = step(NetSpeedDirection::up, 500, 400, 0);
    speed_summary_add(&results, key_a, &up);
    summary = speed_summary_find(&results, key_a);
    check(summary->up_kbps == 400 && summary->up_tested && summary->down_kbps == 1800, "up and down are kept apart");

    NetSpeedResult again = step(NetSpeedDirection::down, 1000, 300, 0);
    speed_summary_add(&results, key_a, &again);
    summary = speed_summary_find(&results, key_a);
    check(summary->down_kbps == 300, "a lower step starts a new test (the old best is gone)");
    check(summary->up_kbps == 400, "the new down test leaves up alone");

    NetSpeedResult same = step(NetSpeedDirection::down, 1000, 200, 0);
    speed_summary_add(&results, key_a, &same);
    check(speed_summary_find(&results, key_a)->down_kbps == 200, "the same step again also starts a new test");

    NetSpeedResult all_lossy = step(NetSpeedDirection::up, 100, 90, 500);
    speed_summary_add(&results, key_a, &all_lossy);
    summary = speed_summary_find(&results, key_a);
    check(summary->up_kbps == 0 && summary->up_tested, "a new test with only lossy steps ends with none clean, but tested");

    NetSpeedResult other = step(NetSpeedDirection::down, 1000, 700, 0);
    speed_summary_add(&results, key_b, &other);
    check(results.size() == 2, "another device makes another entry");
    check(speed_summary_find(&results, key_b)->down_kbps == 700, "its own result");
    check(speed_summary_find(&results, key_a)->down_kbps == 200, "the first device is unchanged");

    if (g_failures == 0)
    {
        std::printf("speed summary: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

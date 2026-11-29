// Checks the rewind's setup (rewind_setup.h) with no window, no core and no
// game: the settings' values becoming CoreRewindSettings (each mode, LENGTH
// and the snapshot frequency as seconds and snapshots kept, a zero
// frequency, MEMORY AUTO's default on this platform, the quarter-of-memory
// cap through the RAM figure given as a parameter), a REWIND KNOWN of `off`
// becoming automatic, the same read from a Settings table, and AUTO's
// verdict handed over once.
//
// Left out: a core running (rewind_setup_start with a session that runs
// would start recording: the history's own test, frontend_core_rewind_test,
// covers that), and the real device's memory (the start reads SDL's figure;
// the test only checks the cap it gives holds).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "core_session.h"
#include "platform.h"
#include "rewind_setup.h"
#include "settings.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

constexpr uint64_t MEGABYTE = static_cast<uint64_t>(1) << 20;

// The default MEMORY AUTO gives on the platform this test runs on (platform.h's
// figure; the test also checks it is a sane one: the caps below depend on it).
static uint64_t default_megabytes()
{
    check(PICCOLO_REWIND_AUTO_MEMORY_MEGABYTES >= 32 && PICCOLO_REWIND_AUTO_MEMORY_MEGABYTES <= 256,
          "the platform's AUTO memory is between 32 and 256 MiB");
    return PICCOLO_REWIND_AUTO_MEMORY_MEGABYTES;
}

static void test_modes()
{
    check(rewind_setup_mode_from(nullptr) == RewindMode::automatic, "no value: automatic");
    check(rewind_setup_mode_from("off") == RewindMode::off, "off");
    check(rewind_setup_mode_from("scrub") == RewindMode::scrub, "scrub");
    check(rewind_setup_mode_from("snapshots") == RewindMode::snapshots, "snapshots");
    check(rewind_setup_mode_from("automatic") == RewindMode::automatic, "automatic");
    check(rewind_setup_mode_from("nonsense") == RewindMode::automatic, "an unknown value: automatic");
    check(rewind_setup_mode_from("") == RewindMode::automatic, "an empty value: automatic");
}

static void test_settings()
{
    CoreRewindSettings config;
    RewindSetupValues values;
    values.mode = "scrub";
    values.known = "snapshots";
    values.length_minutes = 2;
    values.snapshot_frequency = 10;
    values.memory_megabytes = 64;
    rewind_setup_settings(&config, &values, 0);
    check(config.mode == RewindMode::scrub && config.known == RewindMode::snapshots, "the mode and the known one");
    check(config.scrub_seconds == 120, "LENGTH in minutes becomes seconds");
    check(config.snapshot_seconds == 10, "the frequency is kept");
    check(config.snapshots_kept == 12, "snapshots kept: LENGTH / frequency");
    check(config.memory_bytes == 64 * MEGABYTE, "MEMORY in megabytes becomes bytes");

    values.snapshot_frequency = 0;
    rewind_setup_settings(&config, &values, 0);
    check(config.snapshot_seconds == 1 && config.snapshots_kept == 120, "a zero frequency counts as one second");

    values.snapshot_frequency = 300;
    rewind_setup_settings(&config, &values, 0);
    check(config.snapshots_kept == 1, "a frequency longer than LENGTH keeps one");

    values.length_minutes = 0;
    values.snapshot_frequency = 10;
    rewind_setup_settings(&config, &values, 0);
    check(config.scrub_seconds == 0 && config.snapshots_kept == 1, "LENGTH 0: what memory holds (scrub), one kept");

    values.known = "off";
    rewind_setup_settings(&config, &values, 0);
    check(config.known == RewindMode::automatic, "a known mode of off becomes automatic");
    values.known = nullptr;
    rewind_setup_settings(&config, &values, 0);
    check(config.known == RewindMode::automatic, "no known mode: automatic");

    // Each REWIND mode.
    static const char* const names[] = {"off", "automatic", "scrub", "snapshots"};
    static const RewindMode expected[] = {RewindMode::off, RewindMode::automatic, RewindMode::scrub, RewindMode::snapshots};
    for (size_t i = 0; i < 4; i++)
    {
        values.mode = names[i];
        rewind_setup_settings(&config, &values, 0);
        RewindMode want = expected[i];
        if (PICCOLO_REWIND_AUTO_IS_SNAPSHOTS && expected[i] == RewindMode::automatic)
        {
            want = RewindMode::snapshots;   // where AUTO is SNAPSHOTS (the browser)
        }
        check(config.mode == want, names[i]);
    }
}

static void test_memory()
{
    check(rewind_setup_memory_megabytes(0, 0) == default_megabytes(), "AUTO: this platform's default");
    check(rewind_setup_memory_megabytes(0, -1) == default_megabytes(), "an unknown RAM figure sets no cap");
    check(rewind_setup_memory_megabytes(100, 0) == 100, "a set value stays");
    check(rewind_setup_memory_megabytes(1024, 8192) == 1024, "under a quarter of the RAM: kept");
    check(rewind_setup_memory_megabytes(4096, 8192) == 2048, "over a quarter of the RAM: capped");
    check(rewind_setup_memory_megabytes(2048, 8192) == 2048, "exactly a quarter: kept");
    check(rewind_setup_memory_megabytes(0, 400) == 100, "AUTO's default is capped too");
    check(rewind_setup_memory_megabytes(0, 3) == 0, "a tiny device: the cap rounds down");

    CoreRewindSettings config;
    RewindSetupValues values;
    values.memory_megabytes = 4096;
    rewind_setup_settings(&config, &values, 8192);
    check(config.memory_bytes == 2048 * MEGABYTE, "the capped value is in memory_bytes");
}

static const SettingDescriptor DESCRIPTORS[] = {
    {"rewind", SettingType::text, "automatic", true},
    {"rewind_length", SettingType::text, "2", true},
    {"rewind_snapshot_frequency", SettingType::text, "5", true},
    {"rewind_memory", SettingType::text, "0", true},
    {"rewind_known", SettingType::text, "", true},
};
constexpr uint32_t DESCRIPTOR_COUNT = sizeof(DESCRIPTORS) / sizeof(DESCRIPTORS[0]);

static void test_start()
{
    Settings settings;
    check(settings_init(&settings, DESCRIPTORS, DESCRIPTOR_COUNT), "the test table is valid");
    check(settings_set_context(&settings, "core", "game"), "a core and a game run");
    settings_set(&settings, SettingLayer::global, "rewind", "scrub");
    settings_set(&settings, SettingLayer::game, "rewind_known", "snapshots");
    settings_set(&settings, SettingLayer::global, "rewind_length", "3");

    CoreRewind rewind;
    CoreSession session;
    rewind_setup_start(&rewind, &session, &settings);
    check(session.rewind == &rewind, "the session records into the app's history");
    check(rewind.settings.mode == RewindMode::scrub, "the global REWIND mode");
    check(rewind.settings.known == RewindMode::snapshots, "REWIND KNOWN comes from the game's layer");
    check(rewind.settings.scrub_seconds == 180 && rewind.settings.snapshot_seconds == 5, "LENGTH and the frequency");
    check(rewind.settings.snapshots_kept == 36, "snapshots kept");
    check(rewind.settings.memory_bytes > 0 && rewind.settings.memory_bytes <= default_megabytes() * MEGABYTE,
          "MEMORY AUTO: the default or the device's quarter");
    check(rewind.state == CoreRewindState::off, "no core running: nothing started");
}

static void test_verdict()
{
    CoreRewind rewind;
    RewindMode known = RewindMode::off;
    check(!rewind_setup_take_verdict(&rewind, &known) && known == RewindMode::off, "no verdict: nothing handed");
    rewind.verdict = true;
    rewind.state = CoreRewindState::scrub;
    check(rewind_setup_take_verdict(&rewind, &known) && known == RewindMode::scrub, "a scrub verdict");
    check(!rewind.verdict && !rewind_setup_take_verdict(&rewind, &known), "handed once");
    rewind.verdict = true;
    rewind.state = CoreRewindState::snapshots;
    check(rewind_setup_take_verdict(&rewind, &known) && known == RewindMode::snapshots, "a snapshots verdict");
}

int main()
{
    test_modes();
    test_settings();
    test_memory();
    test_start();
    test_verdict();
    if (g_failures == 0)
    {
        std::printf("rewind setup: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

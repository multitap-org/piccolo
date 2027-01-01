// Checks what piccolo.cfg keeps and how it is read back: LATENCY's presets,
// MENU > DEBUG > SNOW, NETPLAY's MODE and ROOM, and where the STATISTICS card sits.
//
// Usage: piccolo_settings_kept_test <scratch directory>
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>

#include "guest_session.h"
#include "host_fs.h"
#include "piccolo_settings.h"
#include "test_check.h"

static bool load(Settings* settings, const std::string& path, const char* text)
{
    *settings = Settings{};
    check(settings_init(settings, piccolo_settings_table(), piccolo_settings_count()), "the table is valid");
    check(host_fs_write_file(path.c_str(), text, std::strlen(text)), "test file written");
    return settings_load(settings, path.c_str());
}

static const char* preset_at(const Settings* settings, SettingLayer layer)
{
    static const Str NAMES[] = {Str::preset_normal, Str::preset_low, Str::preset_lower};
    static const char* const TEXTS[] = {"normal", "low", "lower"};
    Str name = piccolo_settings_latency_preset_name(piccolo_settings_latency_preset(settings, layer));
    for (uint32_t i = 0; i < 3; i++)
    {
        if (NAMES[i] == name)
        {
            return TEXTS[i];
        }
    }
    return "custom";
}

// LATENCY's presets: with nothing set it's NORMAL (RESET ALL said CUSTOM), and each one is itself once applied.
static void test_latency_presets(const std::string& path)
{
    Settings settings;
    check(load(&settings, path, ""), "an empty file loads");
    check(std::strcmp(preset_at(&settings, SettingLayer::global), "normal") == 0, "nothing set: NORMAL");
    for (uint32_t i = 0; i < PICCOLO_LATENCY_PRESET_COUNT; i++)
    {
        check(piccolo_settings_apply_latency_preset(&settings, SettingLayer::global, i), "a preset is applied");
        check(piccolo_settings_latency_preset(&settings, SettingLayer::global) == i, "and it's the one shown");
    }
    check(settings_get_bool(&settings, PICCOLO_LATENCY_FRAME_DELAY_AUTO), "LOWER has AUTO find the delay");
    settings_set_bool(&settings, SettingLayer::global, PICCOLO_LATENCY_WAIT_FOR_PRESENT, false);
    check(std::strcmp(preset_at(&settings, SettingLayer::global), "custom") == 0, "one changed: CUSTOM");
}

// MENU > DEBUG > SNOW has no row in SETTINGS, but it's kept in the file.
static void test_debug_snow(const std::string& path)
{
    Settings settings;
    check(load(&settings, path, ""), "an empty file loads");
    check(settings_get_enum(&settings, PICCOLO_DEBUG_SNOW) == 0, "nothing set: SNOW is AUTO");
    check(settings_set_enum(&settings, SettingLayer::global, PICCOLO_DEBUG_SNOW, 2), "SNOW is set to OFF");
    check(piccolo_settings_save(&settings, path.c_str()), "the settings are saved");

    Settings again;
    check(settings_init(&again, piccolo_settings_table(), piccolo_settings_count()), "the table is valid");
    check(settings_load(&again, path.c_str()), "the saved file loads");
    check(settings_get_enum(&again, PICCOLO_DEBUG_SNOW) == 2, "SNOW is still OFF");
    check(std::strcmp(settings_get(&again, PICCOLO_DEBUG_SNOW, nullptr), "off") == 0, "saved by its key");
}

// So are the options of HOST THIS GAME, each mode by its own name.
static void test_netplay_room(const std::string& path)
{
    const char* names[] = {"stream", "passthrough", "rollback", "link_cable"};
    const GuestSessionMode modes[] = {GuestSessionMode::stream, GuestSessionMode::link, GuestSessionMode::rollback,
                                      GuestSessionMode::link_cable};
    for (uint32_t i = 0; i < 4; i++)
    {
        Settings settings;
        check(load(&settings, path, ""), "an empty file loads");
        check(settings_get_enum(&settings, PICCOLO_GUEST_MODE) == static_cast<uint32_t>(GuestSessionMode::stream) &&
                  !settings_get_bool(&settings, PICCOLO_GUEST_PUBLIC),
              "nothing picked: STREAM, PRIVATE");
        settings_set_enum(&settings, SettingLayer::global, PICCOLO_GUEST_MODE, static_cast<uint32_t>(modes[i]));
        settings_set_bool(&settings, SettingLayer::global, PICCOLO_GUEST_PUBLIC, true);
        check(piccolo_settings_save(&settings, path.c_str()), "the room's options are saved");

        Settings again;
        check(settings_init(&again, piccolo_settings_table(), piccolo_settings_count()) && settings_load(&again, path.c_str()),
              "and load again");
        check(static_cast<GuestSessionMode>(settings_get_enum(&again, PICCOLO_GUEST_MODE)) == modes[i] &&
                  std::strcmp(settings_get(&again, PICCOLO_GUEST_MODE, nullptr), names[i]) == 0 &&
                  settings_get_bool(&again, PICCOLO_GUEST_PUBLIC),
              "the same MODE, by its name, and PUBLIC");
    }
}

// The STATISTICS card: its corner, and where it was dragged, each way up.
static void test_statistics_spot(const std::string& path)
{
    Settings settings;
    check(load(&settings, path, ""), "an empty file loads");
    check(piccolo_settings_statistics_position(&settings) == PICCOLO_STATISTICS_TOP_RIGHT, "nothing set: TOP RIGHT");
    check(load(&settings, path, "statistics_position = bottom_left\n"), "a file with POSITION loads");
    check(piccolo_settings_statistics_position(&settings) == PICCOLO_STATISTICS_BOTTOM_LEFT, "POSITION read");

    // Dragged on an upright screen: CUSTOM there, the corner kept on a wide one.
    float x = 0.0f;
    float y = 0.0f;
    piccolo_settings_statistics_spot(&settings, true, &x, &y);
    check(x < 0.001f && y > 0.999f, "BOTTOM LEFT's place");
    piccolo_settings_set_statistics_spot(&settings, true, 0.25f, 0.5f);
    check(piccolo_settings_statistics_position(&settings) == PICCOLO_STATISTICS_CUSTOM, "dragged: CUSTOM");
    piccolo_settings_statistics_spot(&settings, true, &x, &y);
    check(x > 0.249f && x < 0.251f && y > 0.499f && y < 0.501f, "where it was left");
    piccolo_settings_statistics_spot(&settings, false, &x, &y);
    check(x < 0.001f && y > 0.999f, "the other way up: the corner it had");
    piccolo_settings_set_statistics_spot(&settings, false, 1.0f, 0.0f);
    piccolo_settings_statistics_spot(&settings, true, &x, &y);
    check(x > 0.249f && x < 0.251f && y > 0.499f && y < 0.501f, "each way up keeps its own");
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL usage: piccolo_settings_kept_test <scratch directory>\n");
        return 1;
    }
    std::string scratch = argv[1];
    host_fs_make_directories(scratch.c_str());
    std::string path = scratch + "/piccolo.cfg";

    test_latency_presets(path);
    test_debug_snow(path);
    test_netplay_room(path);
    test_statistics_spot(path);
    return test_result("settings kept");
}

// Checks piccolo_settings_upgrade: display_native_panel (Android's separate
// NATIVE PANEL RESOLUTION row, December 2026) moved into FULLSCREEN TYPE.
// On the desktop the old key just goes (FULLSCREEN TYPE has no NATIVE PANEL
// there); Android's mapping to NATIVE PANEL is built by its CI only.
// show_fps (SHOW FPS, a switch) moved into STATISTICS: on = DETAILED.
// experimental_features (one switch) became a check per experimental feature:
// on turns them all on.
// Also that MENU > DEBUG > SNOW and NETPLAY's MODE and ROOM are kept in the file.
//
// Usage: piccolo_settings_upgrade_test <scratch directory>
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

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL usage: piccolo_settings_upgrade_test <scratch directory>\n");
        return 1;
    }
    std::string scratch = argv[1];
    host_fs_make_directories(scratch.c_str());
    std::string path = scratch + "/piccolo.cfg";

    test_latency_presets(path);
    test_debug_snow(path);
    test_netplay_room(path);

    Settings settings;
    check(load(&settings, path, "display_native_panel = true\n"), "a file with the old key loads");
    settings.dirty = false;
    piccolo_settings_upgrade(&settings);
    check(settings_get_layer(&settings, SettingLayer::global, "display_native_panel") == nullptr, "the old key is gone");
    check(settings.dirty, "the move marks the file to be saved");
    check(settings_get_enum(&settings, PICCOLO_DISPLAY_FULLSCREEN_TYPE) == PICCOLO_FULLSCREEN_BORDERLESS,
          "desktop: FULLSCREEN TYPE stays BORDERLESS");

    check(load(&settings, path, "display_fullscreen_type = exclusive\n"), "a file without it loads");
    settings.dirty = false;
    piccolo_settings_upgrade(&settings);
    check(!settings.dirty, "nothing to move: not marked to be saved");
    check(settings_get_enum(&settings, PICCOLO_DISPLAY_FULLSCREEN_TYPE) == PICCOLO_FULLSCREEN_EXCLUSIVE,
          "nothing to move: FULLSCREEN TYPE kept");

    check(load(&settings, path, "show_fps = true\n"), "a file with SHOW FPS on loads");
    settings.dirty = false;
    piccolo_settings_upgrade(&settings);
    check(settings_get_layer(&settings, SettingLayer::global, "show_fps") == nullptr, "show_fps is gone");
    check(settings.dirty, "the move marks the file to be saved");
    check(piccolo_settings_statistics(&settings) == PICCOLO_STATISTICS_DETAILED, "SHOW FPS on: STATISTICS DETAILED");
    check(piccolo_settings_statistics_position(&settings) == PICCOLO_STATISTICS_TOP_RIGHT, "in the corner it had");

    check(load(&settings, path, "show_fps = false\nstatistics_position = bottom_left\n"), "a file with SHOW FPS off loads");
    piccolo_settings_upgrade(&settings);
    check(settings_get_layer(&settings, SettingLayer::global, "show_fps") == nullptr, "show_fps off is gone too");
    check(piccolo_settings_statistics(&settings) == PICCOLO_STATISTICS_OFF, "SHOW FPS off: STATISTICS OFF");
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

    check(load(&settings, path, "experimental_features = true\n"), "a file with EXPERIMENTAL FEATURES on loads");
    settings.dirty = false;
    piccolo_settings_upgrade(&settings);
    check(settings_get_layer(&settings, SettingLayer::global, "experimental_features") == nullptr,
          "experimental_features is gone");
    check(settings.dirty, "its move marks the file to be saved");
    check(settings_get_bool(&settings, PICCOLO_EXPERIMENTAL_LINK_CABLE) &&
              settings_get_bool(&settings, PICCOLO_EXPERIMENTAL_RUN_AHEAD),
          "EXPERIMENTAL FEATURES on: every check on");

    check(load(&settings, path, "experimental_features = false\n"), "a file with EXPERIMENTAL FEATURES off loads");
    piccolo_settings_upgrade(&settings);
    check(settings_get_layer(&settings, SettingLayer::global, "experimental_features") == nullptr,
          "experimental_features off is gone too");
    check(!settings_get_bool(&settings, PICCOLO_EXPERIMENTAL_LINK_CABLE) &&
              !settings_get_bool(&settings, PICCOLO_EXPERIMENTAL_RUN_AHEAD),
          "EXPERIMENTAL FEATURES off: every check off");

    return test_result("settings upgrade");
}

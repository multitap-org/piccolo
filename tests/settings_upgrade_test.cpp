// Checks piccolo_settings_upgrade: display_native_panel (Android's separate
// NATIVE PANEL RESOLUTION row, December 2026) moved into FULLSCREEN TYPE.
// On the desktop the old key just goes (FULLSCREEN TYPE has no NATIVE PANEL
// there); Android's mapping to NATIVE PANEL is built by its CI only.
//
// Usage: piccolo_settings_upgrade_test <scratch directory>
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>

#include "host_fs.h"
#include "piccolo_settings.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static bool load(Settings* settings, const std::string& path, const char* text)
{
    *settings = Settings{};
    check(settings_init(settings, piccolo_settings_table(), piccolo_settings_count()), "the table is valid");
    check(host_fs_write_file(path.c_str(), text, std::strlen(text)), "test file written");
    return settings_load(settings, path.c_str());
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

    if (g_failures == 0)
    {
        std::printf("settings upgrade: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

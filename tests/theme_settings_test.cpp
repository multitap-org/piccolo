// Checks how piccolo.cfg keeps the interface theme (Andrés, 2026-11-26: the
// theme, not its colors): ui_theme names it, the colors are filled from it
// at start and never saved; a piccolo.cfg from before, which kept the
// colors, names the theme they match (BLUE and PURPLE from before buttons
// got a face of their own too) or becomes a custom theme file.
//
// Also: the themes that ship in themes/ give buttons and windows a face of
// their own (not the color of what they sit on).
//
// Usage: piccolo_theme_settings_test <scratch directory> <shipped themes directory>
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>

#include "host_fs.h"
#include "piccolo_settings.h"
#include "platform.h"
#include "retro_ui_theme.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void fresh(Settings* settings)
{
    *settings = Settings{};
    check(settings_init(settings, piccolo_settings_table(), piccolo_settings_count()), "the table is valid");
}

// `theme` as BLUE and PURPLE were before (buttons the background's color).
static RetroUiPalette old_theme(RetroUiTheme theme)
{
    RetroUiPalette before = *retro_ui_theme_palette(theme);
    before.button_face = before.background;
    before.button_bottom = before.background;
    before.button_light = before.background;
    before.button_dark = before.background;
    return before;
}

static std::string theme_of(const Settings* settings)
{
    return settings_get_text(settings, PICCOLO_UI_THEME);
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf("usage: %s <scratch directory> <shipped themes directory>\n", argv[0]);
        return 2;
    }
    std::string scratch = argv[1];
    std::string themes_dir = scratch + "/themes";
    std::string saved_file = themes_dir + "/saved-theme-custom.cfg";
    std::string cfg = scratch + "/piccolo.cfg";
    host_fs_make_directories(scratch.c_str());
    host_fs_remove_file(saved_file.c_str());   // a run before this one left it
    std::vector<PiccoloThemeFile> themes;
    Settings settings;

    // Nothing saved: BLUE.
    fresh(&settings);
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(theme_of(&settings) == "blue", "nothing saved: blue");
    check(piccolo_settings_ui_theme(&settings) == RetroUiTheme::blue, "... with BLUE's colors");

    // A built-in theme by name.
    fresh(&settings);
    settings_set(&settings, SettingLayer::global, PICCOLO_UI_THEME, "zsnes");
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(piccolo_settings_ui_theme(&settings) == RetroUiTheme::zsnes, "ui_theme zsnes: ZSNES's colors");

    // A theme file that is gone: BLUE.
    fresh(&settings);
    settings_set(&settings, SettingLayer::global, PICCOLO_UI_THEME, "file:gone.cfg");
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(piccolo_settings_ui_theme(&settings) == RetroUiTheme::blue, "a theme file gone: BLUE");

    // A piccolo.cfg from before that kept BLUE's old colors: blue, today's.
    fresh(&settings);
    RetroUiPalette before = old_theme(RetroUiTheme::blue);
    piccolo_settings_apply_ui_palette(&settings, &before);
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(theme_of(&settings) == "blue", "the old BLUE's colors: blue");
    check(piccolo_settings_ui_theme(&settings) == RetroUiTheme::blue, "... with today's colors");

    // ... PURPLE's old colors.
    fresh(&settings);
    before = old_theme(RetroUiTheme::purple);
    piccolo_settings_apply_ui_palette(&settings, &before);
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(theme_of(&settings) == "purple", "the old PURPLE's colors: purple");

    // ... colors of its own: saved as a custom theme, which is the theme now.
    fresh(&settings);
    RetroUiPalette own = *retro_ui_theme_palette(RetroUiTheme::blue);
    own.highlight = 0xFFFF0000u;
    piccolo_settings_apply_ui_palette(&settings, &own);
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(host_fs_exists(saved_file.c_str()), "colors of its own: saved as a theme file");
    check(theme_of(&settings) == "file:saved-theme-custom.cfg", "... named by ui_theme");
    check(piccolo_settings_ui_palette_is(&settings, &own), "... with those colors");

    // Saving: ui_theme, not the colors.
    check(piccolo_settings_save(&settings, cfg.c_str()), "piccolo.cfg is written");
    check(!settings.dirty, "... and the settings are clean");
    Settings loaded;
    fresh(&loaded);
    check(settings_load(&loaded, cfg.c_str()), "piccolo.cfg is read back");
    check(theme_of(&loaded) == "file:saved-theme-custom.cfg", "ui_theme is kept");
    check(settings_get_layer(&loaded, SettingLayer::global, PICCOLO_UI_COLOR_HIGHLIGHT) == nullptr &&
              settings_get_layer(&loaded, SettingLayer::global, PICCOLO_UI_BACKGROUND_TRANSPARENCY) == nullptr,
          "no color or level is kept");
    bool any_kept = false;
    for (uint32_t i = 0; i < retro_ui_palette_color_count(); i++)
    {
        any_kept = any_kept || settings_get_layer(&loaded, SettingLayer::global, retro_ui_palette_color_key(i)) != nullptr;
    }
    for (uint32_t i = 0; i < retro_ui_palette_flag_count(); i++)
    {
        any_kept = any_kept || settings_get_layer(&loaded, SettingLayer::global, retro_ui_palette_flag_key(i)) != nullptr;
    }
    for (uint32_t i = 0; i < retro_ui_palette_level_count(); i++)
    {
        any_kept = any_kept || settings_get_layer(&loaded, SettingLayer::global, retro_ui_palette_level_key(i)) != nullptr;
    }
    check(!any_kept, "no color, switch or level of the palette is kept");
    check(piccolo_settings_check_ui_keys(&loaded), "every key of the palette is in the table");
    piccolo_settings_start_ui_theme(&loaded, &themes, themes_dir.c_str());
    check(piccolo_settings_ui_palette_is(&loaded, &own), "the next start has the theme's colors");

    // A color changed by hand is not saved: the next start has the theme's.
    settings_set_color(&loaded, SettingLayer::global, PICCOLO_UI_COLOR_HIGHLIGHT, 0xFF00FF00u);
    check(piccolo_settings_save(&loaded, cfg.c_str()), "saved again");
    fresh(&settings);
    settings_load(&settings, cfg.c_str());
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(piccolo_settings_ui_palette_is(&settings, &own), "an unsaved change is gone at the next start");

    // The shipped theme files.
    std::vector<PiccoloThemeFile> shipped;
    piccolo_themes_load_directory(&shipped, argv[2]);
    check(!shipped.empty(), "themes/ has a theme");
    for (size_t i = 0; i < shipped.size(); i++)
    {
        const RetroUiPalette* p = &shipped[i].palette;
        if ((p->button_face & 0xFFFFFFu) == (p->background & 0xFFFFFFu) ||
            (p->button_face & 0xFFFFFFu) == (p->panel_face & 0xFFFFFFu) ||
            (p->panel_face & 0xFFFFFFu) == (p->background & 0xFFFFFFu) ||
            (p->field_face & 0xFFFFFFu) == (p->panel_face & 0xFFFFFFu) ||
            (p->field_face & 0xFFFFFFu) == (p->background & 0xFFFFFFu))
        {
            std::printf("FAIL %s: an element is the color of what it sits on\n", shipped[i].name.c_str());
            g_failures++;
        }
    }

    // The game folders: "+" only opens CHOOSE FOLDER, so a slot holds a
    // folder only once a non-empty value is set; an empty one is no folder.
    std::vector<std::string> folders;
    fresh(&settings);
    piccolo_settings_game_folders(&settings, &folders);
    check(folders.empty(), "game folders: none set at first");
    check(settings_get_layer(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[0]) == nullptr,
          "game folders: nothing adds a slot on its own");
    settings_set(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[0], "");
    piccolo_settings_game_folders(&settings, &folders);
    check(folders.empty(), "game folders: an empty value is no folder");
    settings_set(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[0], "/games/a");
    piccolo_settings_game_folders(&settings, &folders);
    check(folders.size() == 1 && folders[0] == "/games/a", "game folders: a set value is a folder");

    // A file edited by hand with gaps: the folders move up, in order.
    fresh(&settings);
    settings_set(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[1], "/games/b");
    settings_set(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[4], "/games/c");
    settings_set(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[PICCOLO_GAME_FOLDER_MAX - 1], "/games/d");
    piccolo_settings_compact_game_folders(&settings);
    check(settings.dirty, "game folders with gaps: compacting writes");
    const char* slot0 = settings_get_layer(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[0]);
    const char* slot1 = settings_get_layer(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[1]);
    const char* slot2 = settings_get_layer(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[2]);
    check(slot0 != nullptr && std::strcmp(slot0, "/games/b") == 0 && slot1 != nullptr &&
              std::strcmp(slot1, "/games/c") == 0 && slot2 != nullptr && std::strcmp(slot2, "/games/d") == 0,
          "... the folders are in the first slots, in order");
    check(settings_get_layer(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[3]) == nullptr &&
              settings_get_layer(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[4]) == nullptr &&
              settings_get_layer(&settings, SettingLayer::global, PICCOLO_PATH_GAMES[PICCOLO_GAME_FOLDER_MAX - 1]) == nullptr,
          "... and the slots they left are empty");
    settings.dirty = false;
    piccolo_settings_compact_game_folders(&settings);
    check(!settings.dirty, "an already compact list is not marked dirty");

    // The device name's default: the host name, capitals, " (piccolo)".
    char name[64];
    piccolo_default_name("kitchen", name, sizeof(name));
    check(std::strcmp(name, "KITCHEN (piccolo)") == 0, "default name: host name, capitals, suffix");
    piccolo_default_name("desktop.local", name, sizeof(name));
    check(std::strcmp(name, "DESKTOP (piccolo)") == 0, "default name: only the first label");
    piccolo_default_name("a-very-long-machine-name-indeed-and-then-some-more-and-more-and-more", name, sizeof(name));
    check(std::strlen(name) <= 63 && std::strcmp(name + std::strlen(name) - 10, " (piccolo)") == 0 &&
              std::strncmp(name, "A-VERY-LONG-MACHINE-NAME", 24) == 0,
          "default name: a long host name is cut, the suffix stays");
    char small[16];
    piccolo_default_name("0123456789\xC3\xB1x", small, sizeof(small));   // 5 bytes fit: 2-byte char would end at 11 > 5
    check(std::strcmp(small, "01234 (piccolo)") == 0, "default name: cut at a character boundary");
    piccolo_default_name("0123\xC3\xB1x", small, sizeof(small));   // the character straddles the limit of 5
    check(std::strcmp(small, "0123 (piccolo)") == 0, "default name: a character cut in half is dropped");
    piccolo_default_name("", name, sizeof(name));
    check(name[0] == '\0', "default name: no host name, no name");
    piccolo_default_name(".local", name, sizeof(name));
    check(name[0] == '\0', "default name: nothing before the dot, no name");
    piccolo_default_name("kitchen", small, 10);
    check(small[0] == '\0', "default name: no room, no name");

    // The table's default follows piccolo_settings_set_default_name.
    {
        Settings names;
        check(settings_init(&names, piccolo_settings_table(), piccolo_settings_count()), "names: the table is valid");
        check(std::strcmp(settings_get_text(&names, PICCOLO_NET_NAME), "PICCOLO") == 0, "names: PICCOLO until told otherwise");
        piccolo_settings_set_default_name("");
        check(std::strcmp(settings_get_text(&names, PICCOLO_NET_NAME), "PICCOLO") == 0, "names: an empty name leaves it");
        piccolo_settings_set_default_name("KITCHEN (piccolo)");
        check(std::strcmp(settings_get_text(&names, PICCOLO_NET_NAME), "KITCHEN (piccolo)") == 0,
              "names: the default is the host's");
        check(settings_init(&names, piccolo_settings_table(), piccolo_settings_count()), "names: still valid");
    }

    // The platform's (Linux here): some name, and it fits what was asked.
    char host[64];
    bool found = platform_host_name(host, sizeof(host));
    check(found == (host[0] != '\0') && std::strlen(host) < sizeof(host), "platform: a host name or nothing, within the buffer");
    char tiny[4];
    platform_host_name(tiny, sizeof(tiny));
    check(std::strlen(tiny) <= 3, "platform: a small buffer is ended");

    if (g_failures == 0)
    {
        std::printf("theme settings: all checks passed\n");
        return 0;
    }
    return 1;
}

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
#include "retro_ui_theme.h"
#include "test_check.h"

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

// INPUT > TIMERS (Andrés, 2026-12-02): the holds 1 s by default, the timeout 5 s, each the player's.
static void test_timers()
{
    Settings settings;
    fresh(&settings);
    InputSettings input;
    piccolo_settings_input(&settings, &input);
    check(input.hold_ms == 1000, "timers: HOLD TO BIND 1 s");
    check(input.press_ms == 5000, "timers: INPUT TIMEOUT 5 s");
    check(piccolo_settings_close_ms(&settings) == 1000, "timers: HOLD TO CLOSE WINDOW 1 s");
    settings_set_real(&settings, SettingLayer::global, PICCOLO_INPUT_CLOSE_TIME, 0.3);
    settings_set_real(&settings, SettingLayer::global, PICCOLO_INPUT_HOLD_TIME, 2.0);
    piccolo_settings_input(&settings, &input);
    check(piccolo_settings_close_ms(&settings) == 300 && input.hold_ms == 2000, "timers: each its own");
}

// COLOR and GEOMETRY (Andrés, 2026-12-03): off, what they own is neutral and keeps its values.
static void test_picture_switches()
{
    Settings settings;
    fresh(&settings);
    const SettingLayer global = SettingLayer::global;
    check(settings_get_bool(&settings, PICCOLO_IMAGE_COLOR) && settings_get_bool(&settings, PICCOLO_VIDEO_GEOMETRY),
          "picture switches: on by default");
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        settings_set_real(&settings, global, PICCOLO_PASS0_CONTROLS[i].key, 0.5);
        check(piccolo_pass0_value(&settings, i, false) == 0.5f, "color on: the control's value");
        check(piccolo_pass0_value(&settings, i, true) != 0.5f, "... the original: neutral");
    }
    settings_set(&settings, global, PICCOLO_IMAGE_COLOR_PROFILE, "gba");
    settings_set(&settings, global, PICCOLO_VIDEO_CROP_TOP, "8");
    settings_set(&settings, global, PICCOLO_VIDEO_CROP_LEFT, "4");
    float on[PICTURE_PROFILE_PARAM_COUNT] = {};
    piccolo_color_profile_params(&settings, false, on);
    float original[PICTURE_PROFILE_PARAM_COUNT] = {};
    piccolo_color_profile_params(&settings, true, original);
    check(on[0] != original[0] && original[4] == 1.0f && original[5] == 0.0f, "the original: no profile");
    ViewportInput input = {};
    piccolo_settings_viewport(&settings, &input);
    check(input.crop.top == 8 && input.crop.left == 4, "geometry on: the crop");

    // Off for this game only.
    settings_set_context(&settings, "mgba", "A GAME");
    settings_set(&settings, SettingLayer::game, PICCOLO_IMAGE_COLOR, "false");
    float off[PICTURE_PROFILE_PARAM_COUNT] = {};
    piccolo_color_profile_params(&settings, false, off);
    check(on[0] != off[0] && off[0] == 1.0f && off[4] == 1.0f && off[5] == 0.0f && off[8] == 1.0f && off[12] == 1.0f,
          "color off: no profile");
    Settings defaults;
    fresh(&defaults);
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        check(piccolo_pass0_value(&settings, i, false) == piccolo_pass0_value(&defaults, i, false), "color off: the control is neutral");
        check(settings_get_real(&settings, PICCOLO_PASS0_CONTROLS[i].key) == 0.5, "color off: its value is kept");
    }
    piccolo_settings_viewport(&settings, &input);
    check(input.crop.top == 8, "color off: the crop stays");
    settings_set(&settings, SettingLayer::game, PICCOLO_VIDEO_GEOMETRY, "false");
    piccolo_settings_viewport(&settings, &input);
    check(input.crop.top == 0 && input.crop.left == 0, "geometry off: no crop");
    check(settings_get_int(&settings, PICCOLO_VIDEO_CROP_TOP) == 8, "geometry off: its value is kept");
    settings_set(&settings, SettingLayer::game, PICCOLO_IMAGE_COLOR, "true");
    settings_set(&settings, SettingLayer::game, PICCOLO_VIDEO_GEOMETRY, "true");
    piccolo_settings_viewport(&settings, &input);
    check(piccolo_pass0_value(&settings, 0, false) == 0.5f && input.crop.top == 8, "on again: as before");
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf("usage: %s <scratch directory> <shipped themes directory>\n", argv[0]);
        return 2;
    }
    test_timers();
    test_picture_switches();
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

    // NEXT THEME (the testing aid): each built-in theme in turn, colors and
    // ui_theme, round to the first after the last.
    fresh(&settings);
    piccolo_settings_start_ui_theme(&settings, &themes, themes_dir.c_str());
    check(piccolo_settings_next_ui_theme(&settings) == RetroUiTheme::purple && theme_of(&settings) == "purple" &&
              piccolo_settings_ui_theme(&settings) == RetroUiTheme::purple,
          "next theme: BLUE, then PURPLE with its colors");
    for (uint32_t t = 2; t < static_cast<uint32_t>(RetroUiTheme::count); t++)
    {
        piccolo_settings_next_ui_theme(&settings);
    }
    check(theme_of(&settings) == "spice", "next theme: the last one");
    check(piccolo_settings_next_ui_theme(&settings) == RetroUiTheme::blue && piccolo_settings_ui_theme(&settings) == RetroUiTheme::blue,
          "next theme: after the last, BLUE again");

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
            g_test_failures++;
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

    // CHOOSE FOLDER: into its row or the first empty one, never twice, never over another when full.
    fresh(&settings);
    check(piccolo_settings_set_folder(&settings, PICCOLO_PATH_GAMES[3], "/games/a") &&
              std::strcmp(settings_get_text(&settings, PICCOLO_PATH_GAMES[0]), "/games/a") == 0,
          "a game folder goes into the first empty slot before its row");
    check(!piccolo_settings_put_game_folder(&settings, PICCOLO_GAME_FOLDER_MAX, "/games/a"), "... not twice");
    check(piccolo_settings_set_folder(&settings, PICCOLO_PATH_GAMES[0], "/games/b") &&
              std::strcmp(settings_get_text(&settings, PICCOLO_PATH_GAMES[0]), "/games/b") == 0,
          "... a row with a folder gets the new one");
    for (uint32_t i = 1; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        std::string folder = "/games/" + std::to_string(i);
        check(piccolo_settings_put_game_folder(&settings, PICCOLO_GAME_FOLDER_MAX, folder.c_str()), "... added at the end");
    }
    check(!piccolo_settings_put_game_folder(&settings, PICCOLO_GAME_FOLDER_MAX, "/games/more"), "... no room: refused");
    check(piccolo_settings_set_folder(&settings, PICCOLO_PATH_SCREENSHOTS, "/shots") &&
              std::strcmp(settings_get_text(&settings, PICCOLO_PATH_SCREENSHOTS), "/shots") == 0,
          "another folder setting is set as it is");

    // The table's default follows piccolo_settings_set_default_name.
    {
        Settings names;
        check(settings_init(&names, piccolo_settings_table(), piccolo_settings_count()), "names: the table is valid");
        check(std::strcmp(settings_get_text(&names, PICCOLO_NET_NAME), "PICCOLO") == 0, "names: PICCOLO until told otherwise");
        piccolo_settings_set_default_name("");
        check(std::strcmp(settings_get_text(&names, PICCOLO_NET_NAME), "PICCOLO") == 0, "names: an empty name leaves it");
        piccolo_settings_set_default_name("KITCHEN");
        check(std::strcmp(settings_get_text(&names, PICCOLO_NET_NAME), "KITCHEN") == 0,
              "names: the default is the host's");
        check(settings_init(&names, piccolo_settings_table(), piccolo_settings_count()), "names: still valid");
    }

    return test_result("theme settings");
}

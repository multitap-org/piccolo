// IMAGE SETTINGS: COLOR off greys the knobs and the color rows, GEOMETRY off
// the crop, each as it resolves at the scope being edited; the values stay.

#include <cstdio>
#include <cstring>

#include "image_window.h"
#include "piccolo_settings.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void read(ImageWindowState* state, const Settings* settings, SettingLayer scope)
{
    *state = ImageWindowState{};
    image_window_state(state, settings, nullptr, scope, true, true, nullptr);
}

static bool colors_on(const ImageWindowState* state)
{
    bool on = image_window_setting_on(state, PICCOLO_IMAGE_COLOR_PROFILE);
    check(image_window_setting_on(state, PICCOLO_IMAGE_PROFILE_STRENGTH) == on, "the profile's two together");
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        check(image_window_setting_on(state, PICCOLO_PASS0_CONTROLS[i].key) == on, "every knob and color row together");
    }
    return on;
}

static bool crop_on(const ImageWindowState* state)
{
    bool on = image_window_setting_on(state, PICCOLO_VIDEO_CROP_TOP);
    check(image_window_setting_on(state, PICCOLO_VIDEO_CROP_BOTTOM) == on && image_window_setting_on(state, PICCOLO_VIDEO_CROP_LEFT) == on &&
              image_window_setting_on(state, PICCOLO_VIDEO_CROP_RIGHT) == on,
          "the crop's four together");
    return on;
}

// The mobile GUI: the game's room is at the left, or on an upright phone at the top.
static void test_game_area()
{
    float width = 0.0f;
    float height = 0.0f;
    image_window_game_area(1920.0f, 1000.0f, 4.0f / 3.0f, &width, &height);
    check(width < 1920.0f * 0.6f && width > 1920.0f * 0.4f && height == 1000.0f, "sideways: about half, all its height");
    image_window_game_area(1080.0f, 2340.0f, 4.0f / 3.0f, &width, &height);
    check(width == 1080.0f && height == 810.0f, "upright: all its width, as tall as the game");
    image_window_game_area(1080.0f, 2340.0f, 0.5f, &width, &height);
    check(width == 1080.0f && height < 2340.0f * 0.5f, "upright, a tall game: the list keeps its room");
    image_window_game_area(1080.0f, 2340.0f, 0.0f, &width, &height);
    check(height == 810.0f, "no shape known: 4:3");
}

int main()
{
    test_game_area();
    Settings settings;
    check(settings_init(&settings, piccolo_settings_table(), piccolo_settings_count()), "the table is valid");
    settings_set_context(&settings, "core", "game");
    ImageWindowState state;
    read(&state, &settings, SettingLayer::global);
    check(colors_on(&state) && crop_on(&state), "both on by default: nothing is grey");

    settings_set(&settings, SettingLayer::global, PICCOLO_VIDEO_CROP_TOP, "8");
    settings_set_bool(&settings, SettingLayer::global, PICCOLO_IMAGE_COLOR, false);
    read(&state, &settings, SettingLayer::global);
    check(!state.color && !colors_on(&state) && crop_on(&state), "COLOR off: the colors grey, the crop not");

    settings_set_bool(&settings, SettingLayer::global, PICCOLO_IMAGE_COLOR, true);
    settings_set_bool(&settings, SettingLayer::core, PICCOLO_VIDEO_GEOMETRY, false);
    read(&state, &settings, SettingLayer::global);
    check(colors_on(&state) && crop_on(&state), "GEOMETRY off in the core: not at GLOBAL");
    read(&state, &settings, SettingLayer::core);
    check(colors_on(&state) && !state.geometry && !crop_on(&state), "... the crop grey at CORE");
    check(state.crop[0] == 8.0f, "... and its value kept");
    read(&state, &settings, SettingLayer::game);
    check(!crop_on(&state), "... and at GAME, under it");
    if (g_failures == 0)
    {
        std::printf("image window: all checks passed\n");
    }
    return g_failures;
}

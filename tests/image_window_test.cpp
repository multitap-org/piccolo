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

// Phones have no TV; consoles, the desktop and big tablets do.
static void test_tv()
{
    check(image_window_has_tv(false, false, 720.0f, 1.0f), "desktop: the TV");
    check(!image_window_has_tv(true, false, 1080.0f, 2.625f), "a phone (1080 x 2340, 420 dpi: 411 dp): no TV");
    check(!image_window_has_tv(true, false, 1440.0f, 3.5f), "a big phone (1440 x 3120, 560 dpi: 411 dp): no TV");
    check(image_window_has_tv(true, false, 1752.0f, 2.125f), "a Tab S8+ (2800 x 1752, 340 dpi: 824 dp): the TV");
    check(image_window_has_tv(true, true, 1080.0f, 2.0f), "the X1, a console: the TV, whatever its size");
    check(image_window_has_tv(true, true, 720.0f, 2.0f), "... (and a smaller one)");
    check(image_window_has_tv(true, false, 1200.0f, 2.0f) && !image_window_has_tv(true, false, 1198.0f, 2.0f), "600 dp is the first with it");
    check(!image_window_has_tv(true, false, 420.0f, 0.0f), "no scale known: 1");
}

int main()
{
    test_tv();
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

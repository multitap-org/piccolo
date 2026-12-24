// PICTURE SETTINGS' state, with no GUI (image_window.h).

#include "image_window.h"

#include <cstring>

#include "piccolo_settings.h"

static const char* const CROP_KEYS[] = {PICCOLO_VIDEO_CROP_TOP, PICCOLO_VIDEO_CROP_BOTTOM, PICCOLO_VIDEO_CROP_LEFT,
                                        PICCOLO_VIDEO_CROP_RIGHT};
constexpr int32_t CROP_KEY_COUNT = 4;

// COLOR or GEOMETRY as it resolves there.
static bool on_at_scope(const Settings* settings, SettingLayer scope, const char* key)
{
    const char* value = settings_get_at(settings, scope, key, nullptr);
    return value != nullptr && std::strcmp(value, "true") == 0;
}

void image_window_state(ImageWindowState* state, const Settings* settings, const Localization* strings,
                        SettingLayer scope, bool has_core, bool has_game)
{
    state->settings = settings;
    state->strings = strings;
    state->scope = scope;
    state->has_core = has_core;
    state->has_game = has_game;
    state->color = on_at_scope(settings, scope, PICCOLO_IMAGE_COLOR);
    state->geometry = on_at_scope(settings, scope, PICCOLO_VIDEO_GEOMETRY);
}

bool image_window_setting_on(const ImageWindowState* state, const char* key)
{
    for (int32_t i = 0; i < CROP_KEY_COUNT; i++)
    {
        if (std::strcmp(CROP_KEYS[i], key) == 0)
        {
            return state->geometry;
        }
    }
    return state->color;   // the profile and every picture control
}

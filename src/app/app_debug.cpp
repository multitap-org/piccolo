// The debug window's glue (MENU > DEBUG): what it shows and what it changes.

#include "app_debug.h"

#include "app.h"

#include "piccolo_commit.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "snow_view.h"

#include "app_game.h"
#include "app_second.h"
#include "app_settings.h"
#include "app_statistics.h"

// What the debug window shows (debug_window.h), from the App.
void debug_window_state(const App* app, DebugWindowState* state)
{
    state->version = PICCOLO_VERSION;
    state->commit = PICCOLO_COMMIT;
    state->game_running = game_running(app);
    if (state->game_running)
    {
        app_statistics_card(app, PICCOLO_STATISTICS_TIMING, &state->statistics);
    }
    state->experimental_features = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_FEATURES);
    state->experimental_label = piccolo_text(&app->strings, Str::experimental_features_setting);
    state->experimental_help = piccolo_text(&app->strings, Str::experimental_features_help);
    state->snow = static_cast<DebugSnow>(settings_get_enum(&app->settings, PICCOLO_DEBUG_SNOW));
    state->snow_in_season = app->picture.snow_in_season;
    state->snow_falling = app->picture.snow_was_shown;
    state->snow_params = app->picture.snow.params;
}

// What was pressed in the debug window.
void debug_window_apply(App* app, const DebugWindowAction* action)
{
    if (!action->drawn)
    {
        return;
    }
    if (action->closed)
    {
        app->debug.show_debug_window = false;
    }
    uint32_t snow = static_cast<uint32_t>(action->snow);
    if (snow != settings_get_enum(&app->settings, PICCOLO_DEBUG_SNOW) &&
        settings_set_enum(&app->settings, SettingLayer::global, PICCOLO_DEBUG_SNOW, snow))
    {
        save_settings(app);
    }
    if (action->experimental_features != settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_FEATURES) &&
        settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_EXPERIMENTAL_FEATURES,
                          action->experimental_features))
    {
        save_settings(app);
        app_second_experimental_changed(app);   // off: a second console that runs stops
    }
    snow_view_set_params(&app->picture.snow, &action->snow_params);
    switch (action->press)
    {
    case DebugWindowPress::none:
        break;
    case DebugWindowPress::sleigh_now:
        snow_view_sleigh_now(&app->picture.snow);
        break;
    case DebugWindowPress::snow_restart:
        snow_view_restart(&app->picture.snow);
        break;
    }
}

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

// EXPERIMENTAL FEATURES' checks, in DebugExperimental's order: their settings.
struct ExperimentalCheck
{
    const char* key;
    Str         label;
    Str         help;
};
static const ExperimentalCheck EXPERIMENTAL_CHECKS[DEBUG_EXPERIMENTAL_COUNT] = {
    {PICCOLO_EXPERIMENTAL_LINK_CABLE, Str::experimental_link_cable_setting, Str::experimental_link_cable_help},
    {PICCOLO_EXPERIMENTAL_RUN_AHEAD, Str::experimental_run_ahead_setting, Str::experimental_run_ahead_help},
    {PICCOLO_EXPERIMENTAL_NETPLAY, Str::experimental_netplay_setting, Str::experimental_netplay_help},
};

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
    state->experimental_title = piccolo_text(&app->strings, Str::experimental_features_setting);
    state->experimental_help = piccolo_text(&app->strings, Str::experimental_features_help);
    for (uint32_t i = 0; i < DEBUG_EXPERIMENTAL_COUNT; i++)
    {
        const ExperimentalCheck* check = &EXPERIMENTAL_CHECKS[i];
        state->experimental[i].on = settings_get_bool(&app->settings, check->key);
        state->experimental[i].label = piccolo_text(&app->strings, check->label);
        state->experimental[i].help = piccolo_text(&app->strings, check->help);
    }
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
    bool experimental_changed = false;
    for (uint32_t i = 0; i < DEBUG_EXPERIMENTAL_COUNT; i++)
    {
        const char* key = EXPERIMENTAL_CHECKS[i].key;
        if (action->experimental[i] != settings_get_bool(&app->settings, key) &&
            settings_set_bool(&app->settings, SettingLayer::global, key, action->experimental[i]))
        {
            experimental_changed = true;
        }
    }
    if (experimental_changed)
    {
        save_settings(app);
        app_second_experimental_changed(app);   // LINK CABLE off: a second console that runs stops
        // (INTERNAL RUN-AHEAD CALLBACK takes effect on the next loop's session_update_settings.)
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

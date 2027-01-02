// piccolo behind Android's other apps (app_background.h).

#include "app_background.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <string>

#include <SDL3/SDL.h>

#include "android_activity.h"
#include "audio_output.h"
#include "net_access.h"
#include "net_service.h"
#include "piccolo_text.h"

#include "app_game.h"
#include "app_headless.h"
#include "app_net.h"
#include "app_net_remote.h"
#include "app_rollback.h"
#include "app_states.h"
#include "app_ui_modes.h"

static bool any_device_connected(App* app)
{
    if (!app->net.running)
    {
        return false;
    }
    bool connected = false;
    net_service_lock(&app->net_service);
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        connected = connected || app->net_service.access.peers[peer].state == NetAccessPeerState::authorized;
    }
    net_service_unlock(&app->net_service);
    return connected;
}

static Str notice_text(BackgroundNotice notice)
{
    switch (notice)
    {
        case BackgroundNotice::away:      return Str::background_away;
        case BackgroundNotice::running:   return Str::background_running;
        case BackgroundNotice::connected: return Str::background_connected;
        case BackgroundNotice::paused:
        case BackgroundNotice::none:      break;
    }
    return Str::background_paused;
}

static void take_pause(App* app)
{
    if (app->background.told_button == BackgroundPause::none)
    {
        return;
    }
    AndroidPauseAsked asked = android_activity_pause_asked();
    // (Asked by name: a device may have paused or resumed it meanwhile.)
    if (asked != AndroidPauseAsked::none && (asked == AndroidPauseAsked::pause) != app->ui.user_paused)
    {
        toggle_user_pause(app);
    }
}

void background_read(App* app)
{
    take_pause(app);
    bool small = android_activity_small_window_shown();
    if (app->game.android_small_window && !small && !app->game.android_background && app->remote.headless.on)
    {
        // A device used GO HEADLESS meanwhile: piccolo's window never went away, so nothing else tells it is back.
        app->remote.headless.back_asked = true;
    }
    app->game.android_small_window = small;
}

// The small window's shape while leaving piccolo leaves one (0: it doesn't):
// the picture's as it shows now.
static uint32_t small_window_shape(const App* app)
{
    double aspect = app->picture.shown_aspect;
    if (app->game.android_background || aspect <= 0.0 || headless_game_away(app) || !app_goes_on_behind(app))
    {
        return 0;
    }
    return static_cast<uint32_t>(aspect * 1000.0 + 0.5);
}

void background_follow(App* app)
{
    if (!app->game.android_small_window)   // (in it the shape is its own: kept as it was)
    {
        android_activity_small_window_wanted(small_window_shape(app));
    }
    AppBackground* state = &app->background;
    BackgroundFacts facts;
    facts.background = app->game.android_background;
    facts.game = game_running(app);
    facts.paused = app->session.paused;
    facts.held = (app->ui_derived.pause & ~ui_pause_bit(UiPause::user)) != 0;
    facts.not_ours = app_rollback_host_decides(app, false);
    facts.played = app_played_away(app);
    facts.connected = facts.background && any_device_connected(app);
    facts.listening = app->net.running;
    state->plan = background_plan(&facts);
    if (background_save_due(&state->saves, &facts, &state->plan, SDL_GetTicks()))
    {
        save_game_behind(app);
    }

    BackgroundNotice notice = state->plan.notice;
    if (notice == BackgroundNotice::none)
    {
        if (state->told != BackgroundNotice::none)
        {
            android_activity_let_go();
            state->told = BackgroundNotice::none;
            state->told_button = BackgroundPause::none;
        }
        return;
    }
    const char* title = facts.game && app->game.game_name[0] != '\0' ? app->game.game_name : "piccolo";
    if (notice == state->told && state->plan.button == state->told_button && state->plan.awake == state->told_awake &&
        state->told_title == title)
    {
        return;
    }
    // (Told once even if it fails: it would fail every loop.)
    AndroidNotice shown;
    shown.title = title;
    shown.text = piccolo_text(&app->strings, notice_text(notice));
    shown.show = piccolo_text(&app->strings, Str::headless_show);
    shown.quit = piccolo_text(&app->strings, Str::menu_quit);
    shown.awake = state->plan.awake;
    shown.at_once = facts.game;
    if (state->plan.button != BackgroundPause::none)
    {
        shown.resumes = state->plan.button == BackgroundPause::resume;
        shown.pause = piccolo_text(&app->strings, shown.resumes ? Str::quick_menu_resume : Str::action_pause);
    }
    if (!android_activity_keep_alive(&shown))
    {
        SDL_Log("Background: Android refused the notification's service");
    }
    state->told = notice;
    state->told_button = state->plan.button;
    state->told_awake = state->plan.awake;
    state->told_title = title;
}

bool background_game_unseen(const App* app)
{
    bool small = app->game.android_small_window && !app->game.android_background;
    return (app->remote.headless.on || app->background.plan.runs) && !small;
}

void background_follow_sound(App* app)
{
    bool heard = app->background.plan.runs && !app->session.audio_config.muted;
    audio_output_set_closed(&app->session.audio, app->game.android_background && !heard);
}

void background_wait(const App* app)
{
    if (app->background.plan.sleeps)
    {
        SDL_WaitEvent(nullptr);   // (the event stays in the queue)
    }
}

bool background_next_event(const App* app, SDL_Event* event)
{
    // SDL's own poll waits 100 ms each time while the activity is paused, which
    // would stall a game that goes on. The queue is read without it then, until
    // Android has something to say (piccolo back, or closed).
    if (app->background.plan.runs && android_activity_asleep())
    {
        return SDL_PeepEvents(event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1;
    }
    return SDL_PollEvent(event);
}

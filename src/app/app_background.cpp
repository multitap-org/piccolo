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

void background_follow(App* app)
{
    AppBackground* state = &app->background;
    BackgroundFacts facts;
    facts.background = app->game.android_background;
    facts.game = game_running(app);
    facts.paused = app->session.paused;
    facts.away = headless_game_away(app);
    facts.connected = facts.background && any_device_connected(app);
    facts.listening = app->net.running;
    state->plan = background_plan(&facts);

    BackgroundNotice notice = state->plan.notice;
    if (notice == BackgroundNotice::none)
    {
        if (state->told != BackgroundNotice::none)
        {
            android_activity_let_go();
            state->told = BackgroundNotice::none;
        }
        return;
    }
    const char* title = facts.game && app->game.game_name[0] != '\0' ? app->game.game_name : "piccolo";
    if (notice == state->told && state->plan.runs == state->told_awake && state->told_title == title)
    {
        return;
    }
    // (Told once even if it fails: it would fail every loop.)
    if (!android_activity_keep_alive(title, piccolo_text(&app->strings, notice_text(notice)),
                                     piccolo_text(&app->strings, Str::menu_quit), state->plan.runs))
    {
        SDL_Log("Background: Android refused the notification's service");
    }
    state->told = notice;
    state->told_awake = state->plan.runs;
    state->told_title = title;
}

bool background_game_unseen(const App* app)
{
    return app->remote.headless.on || app->background.plan.runs;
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

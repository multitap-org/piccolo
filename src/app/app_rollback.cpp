// NETPLAY's ROLLBACK mode in the app (app_rollback.h).

#include "app_rollback.h"

#include "app.h"

#include <SDL3/SDL.h>

#include "libretro_netpacket.h"
#include "netplay_link.h"
#include "piccolo_text.h"

#include "app_game.h"

// A state that takes longer than this is told (one on a LAN is over before).
constexpr uint64_t TELL_STATE_MS = 600;
constexpr uint64_t OFFERED_AGAIN_MS = 1000;

static CoreSessionDrive drive_frame(void* user, LibretroHost* host, const LibretroInputState* input)
{
    RollbackPlay* play = static_cast<RollbackPlay*>(user);
    if (play->core != host)
    {
        return CoreSessionDrive::own;
    }
    switch (rollback_play_frame(play, input))
    {
    case RollbackPlayFrame::ran:
        return CoreSessionDrive::ran;
    case RollbackPlayFrame::waited:
        return CoreSessionDrive::waited;
    case RollbackPlayFrame::own:
        break;
    }
    return CoreSessionDrive::own;
}

void app_rollback_startup(App* app)
{
    app->session.driver = drive_frame;
    app->session.driver_user = &app->rollback.play;
}

bool app_rollback_offered(App* app)
{
    AppRollback* rollback = &app->rollback;
    if (!game_running(app) || app->session.host == nullptr)
    {
        return false;
    }
    uint64_t now_ms = SDL_GetTicks();
    bool same_game = rollback->offered_start == app->files.game_starts;
    if (!same_game || (!rollback->offered && now_ms - rollback->offered_ms >= OFFERED_AGAIN_MS))
    {
        rollback->offered = rollback_play_offered(app->session.host);
        rollback->offered_start = app->files.game_starts;
        rollback->offered_ms = now_ms;
    }
    return rollback->offered;
}

bool app_rollback_tied(const App* app)
{
    return rollback_play_tied(&app->rollback.play);
}

bool app_rollback_host_decides(App* app, bool say)
{
    const RollbackPlay* play = &app->rollback.play;
    if (play->is_host || !rollback_play_tied(play))
    {
        return false;
    }
    if (say)
    {
        app->game.refused_ms = SDL_GetTicks();   // the NO sign among the state icons
        set_status(app, piccolo_text(&app->strings, Str::status_rollback_host_only));
    }
    return true;
}

bool app_rollback_reset(App* app)
{
    return rollback_play_reset(&app->rollback.play);
}

const char* app_rollback_end_text(const App* app)
{
    Str text = {};
    switch (app->rollback.play.end)
    {
    case NetRollbackEnd::left:
        return nullptr;
    case NetRollbackEnd::version:
        text = Str::status_rollback_version;
        break;
    case NetRollbackEnd::other_game:
        text = Str::status_rollback_other_game;
        break;
    case NetRollbackEnd::state_refused:
        text = Str::status_rollback_state;
        break;
    case NetRollbackEnd::out_of_sync:
        text = Str::status_rollback_out_of_sync;
        break;
    case NetRollbackEnd::no_answer:
        text = Str::status_rollback_no_answer;
        break;
    }
    return piccolo_text(&app->strings, text);
}

void app_rollback_update(App* app)
{
    AppRollback* rollback = &app->rollback;
    RollbackPlay* play = &rollback->play;
    uint64_t now_ms = SDL_GetTicks();
    rollback_play_update(play, now_ms);
    if (play->step != rollback->told_step)
    {
        bool was_tied = rollback->told_step != RollbackPlayStep::off;
        if (play->is_host && play->step == RollbackPlayStep::alone && was_tied)
        {
            const char* text = app_rollback_end_text(app);   // (the guest's own end is told by app_join.cpp)
            if (text != nullptr)
            {
                set_status(app, text);
            }
        }
        rollback->told_step = play->step;
        rollback->step_ms = now_ms;
        rollback->told_state = false;
    }
    bool state = play->step == RollbackPlayStep::sending || play->step == RollbackPlayStep::receiving;
    if (state && !rollback->told_state && now_ms - rollback->step_ms >= TELL_STATE_MS)
    {
        rollback->told_state = true;
        set_status(app, piccolo_text(&app->strings, play->is_host ? Str::status_rollback_sending : Str::status_rollback_receiving));
    }
    if (play->host_paused != rollback->told_paused)
    {
        rollback->told_paused = play->host_paused;
        if (play->host_paused)
        {
            set_status(app, piccolo_text(&app->strings, Str::status_rollback_host_paused));
        }
    }
}

bool app_netplay_on(App* app, NetLinkPipe* pipe, const NetGuestNetplayRoom* room, uint8_t seat)
{
    bool host = seat == NET_GUEST_NETPLAY_HOST;
    if (room->mode == NetGuestNetplayMode::rollback)
    {
        RollbackPlay* play = &app->rollback.play;
        uint64_t now_ms = SDL_GetTicks();
        return host ? rollback_play_host_on(play, app->session.host, pipe, &room->game, now_ms)
                    : rollback_play_guest_on(play, app->session.host, pipe, &room->game, now_ms);
    }
    return netplay_link_on(&app->second.session, pipe, host ? LibretroNetpacketRole::server : LibretroNetpacketRole::client, seat);
}

void app_netplay_off(App* app, NetLinkPipe* pipe)
{
    if (app->rollback.play.step != RollbackPlayStep::off)
    {
        rollback_play_off(&app->rollback.play, NetRollbackEnd::left);
        return;
    }
    netplay_link_off(&app->second.session, pipe);
}

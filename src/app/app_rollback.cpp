// NETPLAY's ROLLBACK mode in the app (app_rollback.h).

#include "app_rollback.h"

#include "app.h"

#include <cstring>

#include <SDL3/SDL.h>

#include "archive.h"
#include "host_fs.h"
#include "libretro_netpacket.h"
#include "netplay_link.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "platform.h"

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

// The other player's console's own folder, for its core's copy and what that
// core may write: emptied when it stops, and here after a crash.
static std::string cable_folder(const App* app)
{
    return app->paths.cache + "/link-guest";
}

void app_rollback_startup(App* app)
{
    cable_console_clean(cable_folder(app).c_str());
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

bool app_rollback_cable_offered(App* app)
{
    AppRollback* rollback = &app->rollback;
    if (PICCOLO_BROWSER || !game_running(app) || app->session.host == nullptr || !app->second.session_made)
    {
        return false;
    }
    uint64_t now_ms = SDL_GetTicks();
    if (rollback->cable_start != app->files.game_starts ||
        (!rollback->cable_offered && now_ms - rollback->cable_ms >= OFFERED_AGAIN_MS))
    {
        rollback->cable_offered = rollback_play_cable_offered(&app->second.session, app->session.host);
        rollback->cable_start = app->files.game_starts;
        rollback->cable_ms = now_ms;
    }
    return rollback->cable_offered;
}

void app_rollback_search_folders(const App* app, std::vector<std::string>* folders)
{
    piccolo_settings_game_folders(&app->settings, folders);
    std::string running = app->files.marker_content_path;
    std::string archive;
    std::string member;
    if (archive_split_path(running.c_str(), &archive, &member))
    {
        running = archive;
    }
    size_t name = running.size() - std::strlen(host_fs_file_name(running.c_str()));
    if (name > 1)
    {
        folders->insert(folders->begin(), running.substr(0, name - 1));
    }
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
        set_status(app, piccolo_text(&app->strings, play->cable ? Str::status_cable_host_only : Str::status_rollback_host_only));
    }
    return true;
}

bool app_rollback_reset(App* app)
{
    return rollback_play_reset(&app->rollback.play);
}

const char* app_rollback_end_text(const App* app)
{
    const RollbackPlay* play = &app->rollback.play;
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
        text = play->cable ? Str::status_cable_state : Str::status_rollback_state;
        break;
    case NetRollbackEnd::out_of_sync:
        text = Str::status_rollback_out_of_sync;
        break;
    case NetRollbackEnd::no_answer:
        text = Str::status_rollback_no_answer;
        break;
    case NetRollbackEnd::game_missing:
        text = play->is_host ? Str::status_cable_missing_here : Str::status_cable_missing_there;
        break;
    case NetRollbackEnd::cable_failed:
        text = Str::status_cable_failed;
        break;
    }
    return piccolo_text(&app->strings, text);
}

// LINK CABLE, host: the guest's game looked for among this device's.
static void follow_wanted_game(App* app, uint64_t now_ms)
{
    RollbackPlay* play = &app->rollback.play;
    GameFinder* finder = &app->rollback.finder;
    const NetGuestGame* wanted = rollback_play_wanted_game(play);
    if (wanted == nullptr)
    {
        if (finder->state != GameFinderState::idle)
        {
            game_finder_stop(finder);
        }
        return;
    }
    if (finder->state == GameFinderState::idle || !net_guest_game_same(&finder->wanted, wanted))
    {
        std::vector<std::string> files = {app->files.marker_content_path};
        std::vector<std::string> folders;
        app_rollback_search_folders(app, &folders);
        game_finder_start(finder, wanted, &files, &folders, app->session.cache_directory);
    }
    game_finder_update(finder);
    if (finder->state == GameFinderState::found)
    {
        rollback_play_game_found(play, finder->path.c_str(), now_ms);
    }
    else if (finder->state == GameFinderState::missing)
    {
        SDL_Log("Link cable: \"%s\" (%llu bytes) isn't on this device", wanted->name, static_cast<unsigned long long>(wanted->size));
        rollback_play_game_missing(play, now_ms);
    }
}

// What a step that takes a while says.
static bool step_text(const RollbackPlay* play, Str* text)
{
    switch (play->step)
    {
    case RollbackPlayStep::finding:
        *text = Str::status_cable_finding;
        return true;
    case RollbackPlayStep::taking:
        *text = Str::status_cable_taking;
        return true;
    case RollbackPlayStep::waiting:
        *text = Str::status_cable_waiting;
        return play->cable && play->connected;
    case RollbackPlayStep::sending:
        *text = play->cable && !play->is_host ? Str::status_cable_sending : Str::status_rollback_sending;
        return true;
    case RollbackPlayStep::receiving:
        *text = Str::status_rollback_receiving;
        return true;
    case RollbackPlayStep::off:
    case RollbackPlayStep::alone:
    case RollbackPlayStep::playing:
    case RollbackPlayStep::ended:
        break;
    }
    return false;
}

void app_rollback_update(App* app)
{
    AppRollback* rollback = &app->rollback;
    RollbackPlay* play = &rollback->play;
    uint64_t now_ms = SDL_GetTicks();
    rollback_play_update(play, now_ms);
    follow_wanted_game(app, now_ms);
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
        if (play->cable && play->step == RollbackPlayStep::playing && play->epoch == 1)
        {
            set_status(app, piccolo_text(&app->strings, Str::status_cable_on));
        }
        rollback->told_step = play->step;
        rollback->step_ms = now_ms;
        rollback->told_state = false;
    }
    Str text = {};
    if (step_text(play, &text) && !rollback->told_state && now_ms - rollback->step_ms >= TELL_STATE_MS)
    {
        rollback->told_state = true;
        set_status(app, piccolo_text(&app->strings, text));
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

// LINK CABLE: our own game, the link session it is console 0 of, and for a
// guest the host's game on this device (app_join.cpp found it).
static bool cable_on(App* app, NetLinkPipe* pipe, bool host)
{
    NetGuestGame ours;
    if (!app->second.session_made || !netplay_link_game(app->session.host, &ours))
    {
        return false;
    }
    char title[NET_GUEST_MAX_TITLE + 1] = {};
    guest_session_title(ours.name, app->game.core_name, title);
    net_guest_game_set(&ours, ours.crc, ours.size, title);
    RollbackPlayCable cable;
    cable.session = &app->second.session;
    cable.folder = cable_folder(app);
    cable.host_game = host ? std::string() : app->join.host_game.path;
    RollbackPlay* play = &app->rollback.play;
    uint64_t now_ms = SDL_GetTicks();
    return host ? rollback_play_host_on(play, app->session.host, pipe, &ours, &cable, now_ms)
                : rollback_play_guest_on(play, app->session.host, pipe, &ours, &cable, now_ms);
}

bool app_netplay_on(App* app, NetLinkPipe* pipe, const NetGuestNetplayRoom* room, uint8_t seat)
{
    bool host = seat == NET_GUEST_NETPLAY_HOST;
    if (room->mode == NetGuestNetplayMode::rollback)
    {
        RollbackPlay* play = &app->rollback.play;
        uint64_t now_ms = SDL_GetTicks();
        return host ? rollback_play_host_on(play, app->session.host, pipe, &room->game, nullptr, now_ms)
                    : rollback_play_guest_on(play, app->session.host, pipe, &room->game, nullptr, now_ms);
    }
    if (room->mode == NetGuestNetplayMode::link_cable)
    {
        return cable_on(app, pipe, host);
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

// Quitting: the search's thread ends.
void app_rollback_shutdown(App* app)
{
    game_finder_stop(&app->rollback.finder);
}

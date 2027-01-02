// The link cable's consoles (app_second.h): EXPERIMENTAL.

#include "app_second.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_game.h"
#include "app_views.h"
#include "bundled_files.h"
#include "content_archive.h"
#include "core_session.h"
#include "host_fs.h"
#include "libretro_host.h"
#include "link_away.h"
#include "link_console.h"
#include "link_saves.h"
#include "platform.h"
#include "piccolo_settings.h"
#include "app_rollback.h"
#include "app_save_file.h"
#include "app_vhs.h"

// A cable that didn't say how many consoles it joins: two, as every cable does.
constexpr uint32_t LINK_CONSOLES_UNSAID = 2;
// Netpacket says no count (a DS joins up to 16): as many as LINK CABLE runs
// (Andrés, 2026-12-27: "ponle 4").
constexpr uint32_t LINK_CONSOLES_NETPACKET = APP_LINK_CONSOLES_MAX;
// The texture's first size: a Game Boy Advance's screen and smaller fit.
constexpr uint32_t PICTURE_FIRST_WIDTH = 256;
constexpr uint32_t PICTURE_FIRST_HEIGHT = 224;
// A streamed console's sound kept between two main-thread loops: stereo
// values, a quarter second at 32 kHz (a loop takes one frame's, ~1 / 60).
constexpr size_t CONSOLE_SOUND_RESERVE = 16384;

// Console `console` (2 up) as an index into AppSecond::consoles, or -1.
static int32_t follower_index(uint32_t console)
{
    if (console < 2 || console > APP_LINK_CONSOLES_MAX)
    {
        return -1;
    }
    return static_cast<int32_t>(console - 2);
}

static LinkConsole* follower(App* app, uint32_t console)
{
    int32_t index = follower_index(console);
    return index < 0 ? nullptr : &app->second.consoles[index];
}

static const LinkConsole* follower_const(const App* app, uint32_t console)
{
    int32_t index = follower_index(console);
    return index < 0 ? nullptr : &app->second.consoles[index];
}

// ---------------------------------------------------------------------------
// Start and stop (main thread)

void app_second_startup(App* app)
{
    AppSecond* second = &app->second;
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        second->consoles[i].port = i + 1;   // console N on port N
    }
    second->session_made = libretro_link_session_create(&second->session);
    if (second->session_made)
    {
        app->session.host->link = &second->session;
        app->session.host->link_console = 0;
    }
}

// A real copy of the core file, in piccolo's cache folder, named after the
// console's link console (one copy per console running at once).
static bool copy_core(App* app, LinkConsole* one)
{
    const char* core_path = app->session.host->core_path;
    std::string folder = app->paths.cache + "/second-console";
    if (!host_fs_make_directories(folder.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console: could not make %s", folder.c_str());
        return false;
    }
    // A file of its own each start: an earlier copy may still be loaded
    // (AppSecond::kept_libraries), and a loaded library can't be written over.
    app->second.copies_made++;
    std::string copy = folder + "/" + std::to_string(one->link_console) + "-" + std::to_string(app->second.copies_made) +
                       "-" + host_fs_file_name(core_path);
    if (bundled_files_linked_consoles() != 0)
    {
        // The browser: the core's copies are in the program, one per console,
        // each opened by its own name. The session never gives a running
        // console's number to another, so nor does its copy.
        copy = folder + "/" + bundled_files_console_core(one->link_console + 1);
    }
    if (!host_fs_copy(core_path, copy.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console: could not copy %s to %s", core_path, copy.c_str());
        return false;
    }
    one->core_copy = copy;
    return true;
}

// A game to compare with another: the file's resolved path (symlinks, "..")
// and, for an archive, "#member" after it. A path that can't be resolved is
// kept as given.
static std::string game_key(const std::string* path)
{
    std::string file = content_file(path->c_str());
    std::string member = path->substr(file.size());
    char resolved[LIBRETRO_PATH_MAX] = {};
    if (host_fs_canonical(file.c_str(), resolved, sizeof(resolved)))
    {
        file = resolved;
    }
    return file + member;
}

// Is `path` console 1's game, and does that one keep its saves in a folder of its own?
static bool own_folder_game(const App* app, const std::string* path)
{
    std::string first = app->session.host->content_path;
    return app->session.own_folder[0] != '\0' && game_key(path) == game_key(&first);
}

// The folder in SAVES save 1 of the game `path` (`game`: its name) is in:
// console 1's for the same game (which may play another of its saves), what a
// different one has when it's played alone.
static std::string first_folder(const App* app, const char* core, const std::string* path, const char* game)
{
    std::string folder = core_session_saves_folder(app->session.saves_scope, core, game);
    return own_folder_game(app, path) ? folder + "/" + app->session.own_folder : folder;
}

// The saves the running consoles have, but console `console`'s.
static std::vector<std::string> taken_saves(const App* app, uint32_t console)
{
    const LibretroHost* host = app->session.host;
    std::string playing = host->saves_folder;
    std::vector<std::string> taken = {link_saves_name(&playing, host->game_name)};
    for (uint32_t other = 2; other <= APP_LINK_CONSOLES_MAX; other++)
    {
        const LinkConsole* that = follower_const(app, other);
        if (other != console && that != nullptr && that->running && !that->save_name.empty())
        {
            taken.push_back(that->save_name);
        }
    }
    return taken;
}

// Where its save goes (link_saves.h): save `number` of its game (0: the
// console's own). One it has in the folder from before is copied there first.
static void choose_saves(App* app, uint32_t console, LinkConsole* one, uint32_t number)
{
    const CoreSession* session = &app->session;
    one->saves_directory = session->saves_directory;
    one->saves_folder.clear();
    one->save_name.clear();
    if (one->saves_directory.empty())
    {
        return;   // no saves are kept
    }
    char game[LIBRETRO_PATH_MAX] = {};
    content_archive_game_name(one->game_path.c_str(), game, sizeof(game));
    std::string folder = first_folder(app, one->files_core_name.c_str(), &one->game_path, game);
    if (number == 0)
    {
        std::vector<std::string> taken = taken_saves(app, console);
        number = link_saves_choose(&folder, game, console, &taken);
    }
    one->saves_folder = link_saves_folder(&folder, number);
    one->save_name = link_saves_name(&one->saves_folder, game);
    if (number > 1 && !own_folder_game(app, &one->game_path))
    {
        // (With a folder of its own, the old save could be another game's with this name.)
        link_saves_bring(session->saves_directory, number, one->files_core_name.c_str(), &one->saves_folder, game);
    }
    app_save_file_console_starts(app, one->game_path.c_str(), number, console);
    SDL_Log("Link console %u: save %u of its game, in %s/%s", console, number, one->saves_directory.c_str(),
            one->saves_folder.c_str());
}

void app_second_plan_saves(const App* app, std::string* folders)
{
    const CoreSession* session = &app->session;
    char core_name[256] = {};
    libretro_core_short_name(session->host->core_path, core_name, sizeof(core_name));
    std::string path = session->host->content_path;
    const char* game = session->host->game_name;
    std::string folder = first_folder(app, core_name, &path, game);
    std::vector<std::string> taken = taken_saves(app, 0);
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        folders[console].clear();
        if (session->saves_directory[0] == '\0' || app_second_runs(app, console))
        {
            continue;
        }
        uint32_t number = link_saves_choose(&folder, game, console, &taken);
        std::string own = link_saves_folder(&folder, number);
        taken.push_back(link_saves_name(&own, game));
        folders[console] = number > 1 ? own : "";   // (save 1 is the one played alone: nothing is copied over it)
    }
}

uint32_t app_second_save_user(const App* app, const std::string* save_name)
{
    if (!game_running(app) || app->session.saves_directory[0] == '\0')
    {
        return 0;
    }
    std::string playing = app->session.host->saves_folder;
    if (link_saves_name(&playing, app->session.host->game_name) == *save_name)
    {
        return 1;
    }
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        const LinkConsole* one = follower_const(app, console);
        if (one->running && one->save_name == *save_name)
        {
            return console;
        }
    }
    return 0;
}

bool app_second_has_old_save(const App* app, uint32_t console)
{
    const CoreSession* session = &app->session;
    char core_name[256] = {};
    return session->saves_directory[0] != '\0' && session->own_folder[0] == '\0' &&
           libretro_core_short_name(session->host->core_path, core_name, sizeof(core_name)) &&
           link_saves_has_old(session->saves_directory, console, core_name, session->host->game_name);
}

// A console's texture after this loop's draw list may already hold it (a
// stop from a window, a texture outgrown in upload_one): it is destroyed at
// the next loop's start (destroy_retired), never while still to be drawn.
static void retire_texture(App* app, LinkConsole* one)
{
    if (!video_texture_created(&one->texture))
    {
        return;
    }
    // A texture retired before is past its last draw (no view took it since).
    for (uint32_t i = 0; i < LINK_CONSOLE_RETIRED_MAX; i++)
    {
        if (!video_texture_created(&one->retired[i]))
        {
            one->retired[i] = one->texture;
            one->texture = VideoTexture{};
            return;
        }
    }
    video_texture_destroy(&one->texture, &app->shell);   // no room: at once, as before
}

static void destroy_retired(App* app, LinkConsole* one)
{
    for (uint32_t i = 0; i < LINK_CONSOLE_RETIRED_MAX; i++)
    {
        if (video_texture_created(&one->retired[i]))
        {
            video_texture_destroy(&one->retired[i], &app->shell);   // waits for the GPU
        }
    }
}

// A start that failed before the thread: the console shows `failed`.
static bool start_failed(LinkConsole* one, LinkConsoleError error)
{
    one->error = error;
    one->seen_state = LinkConsoleState::failed;
    std::lock_guard<std::mutex> guard(one->lock);
    one->state = LinkConsoleState::failed;
    one->thread_error = error;
    return true;   // it was started, and failed: the UI shows why
}

bool app_second_start(App* app, uint32_t console, const char* game_path, uint32_t save)
{
    AppSecond* second = &app->second;
    LinkConsole* one = follower(app, console);
    if (one == nullptr || console > app_second_max_consoles(app) || !app_second_supported(app) ||
        app_second_state(app, console) != LinkConsoleState::stopped)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: not started (supported %s, %u at most, state %d)",
                     console, app_second_supported(app) ? "yes" : "NO", app_second_max_consoles(app),
                     static_cast<int>(app_second_state(app, console)));
        return false;
    }
    const char* own_game = app->session.host->content_path;
    one->game_path = game_path != nullptr && game_path[0] != '\0' ? game_path : own_game;
    if (one->game_path.empty())
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: the game has no file to load again", console);
        return start_failed(one, LinkConsoleError::game_load);
    }
    one->game_library = app->session.host->core.library.handle;
    one->error = LinkConsoleError::none;
    one->link_console = libretro_link_session_new_follower(&second->session);
    if (one->link_console == 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: the link session has no console free", console);
        return start_failed(one, LinkConsoleError::no_console);
    }
    if (!copy_core(app, one))
    {
        libretro_link_session_finish_console(&second->session, one->link_console);   // frees it
        return start_failed(one, LinkConsoleError::core_copy);
    }
    // Its files: console 1's are never shared. Named after the game's core,
    // not the copy's file ("2-mgba_libretro.so").
    char core_name[256] = {};
    libretro_core_short_name(app->session.host->core_path, core_name, sizeof(core_name));
    one->files_core_name = core_name;
    choose_saves(app, console, one, save);
    one->states_directory = link_saves_own_directory(app->session.states_directory, console);
    one->system_directory = app->session.system_directory;
    one->language = app->session.language;
    // Its own name: melonDS DS makes each console's MAC address from it
    // (link_console.cpp), and two consoles with one address can't find each
    // other. Not shown in piccolo: it is the console's.
    one->username = "PLAYER " + std::to_string(console);
    one->options_version = app->session.options_version;
    std::string save_directory = one->saves_directory + "/" + one->saves_folder;
    if ((!one->saves_directory.empty() && !host_fs_make_directories(save_directory.c_str())) ||
        !host_fs_make_directories(one->states_directory.c_str()))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: could not make %s or %s", console,
                    save_directory.c_str(), one->states_directory.c_str());
    }
    one->host = new LibretroHost();
    one->host->link = &second->session;
    one->host->link_console = one->link_console;
    one->host->views_presented = true;   // piccolo lays its screens out, as the game's (app_views.h)
    {
        std::lock_guard<std::mutex> guard(one->lock);
        one->input = LibretroInputState{};
        one->frame.reserve(PICTURE_FIRST_WIDTH * PICTURE_FIRST_HEIGHT * 4u);
        one->sound.clear();
        one->sound.reserve(CONSOLE_SOUND_RESERVE);
        one->frame_width = 0;
        one->frame_height = 0;
        one->frame_aspect = 0.0f;
        one->frame_views = LibretroVideoViews{};
        one->state = LinkConsoleState::starting;
        one->thread_error = LinkConsoleError::none;
    }
    one->seen_state = LinkConsoleState::starting;
    one->uploaded_serial = one->frame_serial;
    one->uploaded_width = 0;
    one->uploaded_height = 0;
    one->uploaded_aspect = 0.0f;
    one->uploaded_views = LibretroVideoViews{};
    one->session = &second->session;
    // Each on a thread of its own: a core on the direct link takes turns with
    // this thread (one console only); any other runs at once with the rest,
    // as many as the cable takes.
    LibretroLinkRun run = libretro_link_session_follower_run(&second->session);
    if (!libretro_link_session_start_console(&second->session, one->link_console, run, link_console_run, one))
    {
        libretro_link_session_finish_console(&second->session, one->link_console);   // frees it
        delete one->host;
        one->host = nullptr;
        host_fs_remove_file(one->core_copy.c_str());
        one->core_copy.clear();
        return start_failed(one, LinkConsoleError::no_console);
    }
    one->running = true;
    SDL_Log("Link console %u: starting %s with %s (link console %u, port %u, on a %s)", console,
            one->core_copy.c_str(), one->game_path.c_str(), one->link_console, one->port + 1,
            run == LibretroLinkRun::turns ? "thread taking turns (direct link)" : "thread");
    return true;
}

void app_second_stop(App* app, uint32_t console, const char* why)
{
    AppSecond* second = &app->second;
    LinkConsole* one = follower(app, console);
    if (one == nullptr)
    {
        return;
    }
    if (one->running)
    {
        SDL_Log("Link console %u: stopping (%s)", console, why);
        // Between game frames: it stands at a frame start, waiting for the
        // game's next frame (or still loads); told to stop, it unloads and ends.
        libretro_link_session_finish_console(&second->session, one->link_console);   // frees its console too
        one->running = false;
        delete one->host;
        one->host = nullptr;
        if (one->kept_library.handle != nullptr)
        {
            // Still open: its file goes once it is closed (Windows can't
            // delete a loaded library).
            second->kept_libraries.push_back(one->kept_library);
            second->kept_copies.push_back(one->core_copy);
            one->kept_library = DynamicLibrary{};
        }
        else
        {
            host_fs_remove_file(one->core_copy.c_str());
        }
        one->core_copy.clear();
        retire_texture(app, one);
    }
    one->error = LinkConsoleError::none;
    one->seen_state = LinkConsoleState::stopped;
    {
        std::lock_guard<std::mutex> guard(one->lock);
        one->state = LinkConsoleState::stopped;
        one->thread_error = LinkConsoleError::none;
        one->frame_width = 0;
        one->frame_height = 0;
    }
    if (second->focus == console)
    {
        second->focus = 1;
    }
    // Its view (console N is view N - 1) is left out from now on: the
    // others keep theirs. The large one goes back to console 1 only when it
    // was this console's.
    if (app->views.primary == console - 1)
    {
        app_views_set_primary(app, 0);
    }
}

void app_second_stop_all(App* app, const char* why)
{
    // Told all at once, they end together: one by one, the ones still
    // running waited for each before them. A DS in a game's multiplayer
    // spends its last frame waiting for its host (25 ms a try), and four DS
    // took most of a minute to close (Andrés, 2026-12-27). Taking turns,
    // only the console whose turn it is may be told (finish_console does).
    if (app->second.session_made &&
        libretro_link_session_follower_run(&app->second.session) != LibretroLinkRun::turns)
    {
        for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
        {
            LinkConsole* one = follower(app, console);
            if (one != nullptr && one->running)
            {
                libretro_link_session_stop_console(&app->second.session, one->link_console);
            }
        }
    }
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        app_second_stop(app, console, why);
    }
}

void app_second_close_kept(App* app)
{
    // Newest first: each copy's crash handler (melonDS's JIT) goes on to the
    // ones loaded before it.
    std::vector<DynamicLibrary>* kept = &app->second.kept_libraries;
    for (size_t i = kept->size(); i > 0; i--)
    {
        dynamic_library_close(&(*kept)[i - 1]);
    }
    kept->clear();
    for (size_t i = 0; i < app->second.kept_copies.size(); i++)
    {
        host_fs_remove_file(app->second.kept_copies[i].c_str());
    }
    app->second.kept_copies.clear();
}

void app_second_shutdown(App* app)
{
    app_second_stop_all(app, "piccolo is shutting down");
    app_second_close_kept(app);
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        destroy_retired(app, &app->second.consoles[i]);   // nothing draws any more
    }
    if (app->second.session_made)
    {
        if (app->session.host != nullptr)
        {
            app->session.host->link = nullptr;   // the game's core, unloaded later, makes no link call then
        }
        libretro_link_session_destroy(&app->second.session);
        app->second.session_made = false;
    }
}

void app_second_experimental_changed(App* app)
{
    app->second.experimental = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_LINK_CABLE);
    if (!app->second.experimental)
    {
        app_second_stop_all(app, "EXPERIMENTAL FEATURES > LINK CABLE was turned off");
    }
}

void app_second_set_netplay(App* app, bool on)
{
    if (on && !app->second.netplay)
    {
        app_second_stop_all(app, "the game is in a netplay room");
    }
    app->second.netplay = on;
}

// ---------------------------------------------------------------------------
// What the UI asks

bool app_second_supported(const App* app)
{
    // The link bus's interface, netpacket (melonDS DS, gpSP: joined by
    // host-libretro, libretro_netpacket.h), or the direct link
    // (EXT_GET_DIRECT_LINK: the test cores take it instead of the bus).
    bool cable = app->second.leader.interface_given || app->second.leader.netpacket_given ||
                 (app->second.session_made && libretro_link_session_follower_run(&app->second.session) == LibretroLinkRun::turns);
    bool one_core = bundled_files_linked_consoles() == 1;   // a browser page whose core was linked for the game only
    return app->second.experimental && !app->second.netplay && app->second.session_made && game_running(app) && cable &&
           !one_core;
}

uint32_t app_second_max_consoles(const App* app)
{
    if (!app_second_supported(app))
    {
        return 0;
    }
    uint32_t unsaid = app->second.leader.netpacket_given && !app->second.leader.interface_given ? LINK_CONSOLES_NETPACKET
                                                                                                 : LINK_CONSOLES_UNSAID;
    uint32_t cable = app->second.leader.max_consoles != 0 ? app->second.leader.max_consoles : unsaid;
    // The direct link pairs the game with one console.
    if (libretro_link_session_follower_run(&app->second.session) == LibretroLinkRun::turns)
    {
        cable = LINK_CONSOLES_UNSAID;
    }
    // The browser: no more than the copies of the core in the program.
    uint32_t linked = bundled_files_linked_consoles();
    if (linked != 0 && cable > linked)
    {
        cable = linked;
    }
    return cable < APP_LINK_CONSOLES_MAX ? cable : APP_LINK_CONSOLES_MAX;
}

const char* app_second_protocol(const App* app)
{
    return app->second.leader.protocol_id;
}

const char* app_second_core_name(const App* app)
{
    const char* name = app->session.host->system_info.library_name;
    return name != nullptr ? name : "";
}

LinkConsoleState app_second_state(const App* app, uint32_t console)
{
    if (console == 1)
    {
        return game_running(app) ? LinkConsoleState::running : LinkConsoleState::stopped;
    }
    const LinkConsole* one = follower_const(app, console);
    return one != nullptr ? one->seen_state : LinkConsoleState::stopped;
}

bool app_second_runs(const App* app, uint32_t console)
{
    LinkConsoleState state = app_second_state(app, console);
    return state == LinkConsoleState::running || state == LinkConsoleState::starting;
}

LinkConsoleError app_second_error(const App* app, uint32_t console)
{
    const LinkConsole* one = follower_const(app, console);
    return one != nullptr ? one->error : LinkConsoleError::none;
}

bool app_second_rewind_off(const App* app)
{
    return game_running(app) &&
           (app_second_linked(app) || app_rollback_tied(app) || (app->session.host != nullptr && libretro_host_linked(app->session.host)));
}

// Why, on a card, and the NO sign among the state icons.
static void say_refused(App* app)
{
    app->game.refused_ms = SDL_GetTicks();
    set_status(app, piccolo_text(&app->strings, app_rollback_tied(app) ? Str::status_rollback_disabled : Str::second_no_rewind));
}

bool app_second_refuse_rewind(App* app)
{
    if (!app_second_rewind_off(app))
    {
        return false;
    }
    say_refused(app);
    return true;
}

bool app_second_refuse_speed(App* app, bool fast_forward)
{
    bool asked = fast_forward && app->session.host != nullptr && libretro_host_fast_forward_inhibited(app->session.host);
    if (!app_second_rewind_off(app) || (!asked && !app_rollback_tied(app) && !libretro_netpacket_net_linked(&app->second.session)))
    {
        return false;
    }
    say_refused(app);
    return true;
}

bool app_second_linked(const App* app)
{
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        if (app_second_runs(app, console))
        {
            return true;
        }
    }
    return false;
}

bool app_second_take_stream(App* app, uint32_t console, uint64_t* serial, AppConsoleStream* out)
{
    out->new_picture = false;
    out->sound.clear();
    LinkConsole* one = follower(app, console);
    if (one == nullptr || !one->running)
    {
        return false;
    }
    std::lock_guard<std::mutex> guard(one->lock);
    out->sound = one->sound;   // (copied into the caller's own room, reused)
    one->sound.clear();
    if (one->frame_width == 0 || one->frame_height == 0 || one->frame_serial == *serial)
    {
        return true;
    }
    size_t bytes = static_cast<size_t>(one->frame_width) * one->frame_height * 4u;
    if (out->pixels.size() < bytes)
    {
        out->pixels.resize(bytes);   // grows to the largest picture once, then stays
    }
    std::memcpy(out->pixels.data(), one->frame.data(), bytes);
    out->width = one->frame_width;
    out->height = one->frame_height;
    out->aspect = one->frame_aspect;
    out->new_picture = true;
    *serial = one->frame_serial;
    return true;
}

void app_second_set_stream_sound(App* app, uint32_t console, bool keep)
{
    LinkConsole* one = follower(app, console);
    if (one == nullptr)
    {
        return;
    }
    std::lock_guard<std::mutex> guard(one->lock);
    if (one->keep_sound != keep)
    {
        one->keep_sound = keep;
        one->sound.clear();   // a new stream starts from now
    }
}

// Console `console`'s last picture (2 up). False before its first one, and for
// console 1: the game's picture is the screen's own.
static bool app_second_picture(const App* app, uint32_t console, AppConsolePicture* picture)
{
    *picture = AppConsolePicture{};
    const LinkConsole* one = follower_const(app, console);
    if (one == nullptr || !one->running || !one->texture.has_content)
    {
        return false;
    }
    picture->width = one->uploaded_width;
    picture->height = one->uploaded_height;
    picture->aspect = one->uploaded_aspect;
    picture->texture = one->texture.ui_texture;
    return true;
}

void app_second_set_port(App* app, uint32_t console, uint32_t port)
{
    LinkConsole* one = follower(app, console);
    if (one == nullptr || port >= LIBRETRO_MAX_PORTS)
    {
        return;
    }
    // A port plays one console: the one that had it takes this one's old port.
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        LinkConsole* other = &app->second.consoles[i];
        if (other != one && other->port == port)
        {
            other->port = one->port;
        }
    }
    one->port = port;
}

uint32_t app_second_port(const App* app, uint32_t console)
{
    const LinkConsole* one = follower_const(app, console);
    return one != nullptr ? one->port : 0;
}

void app_second_set_focus(App* app, uint32_t console)
{
    if (console == 1 || app_second_runs(app, console))
    {
        app->second.focus = console;
    }
}

void app_second_set_away(App* app, uint32_t console, bool away, bool noise)
{
    if (console >= 1 && console <= APP_LINK_CONSOLES_MAX)
    {
        app->second.away[console].wanted = away;
        app->second.away_noise[console] = noise;
    }
}

void app_second_pulse(App* app, uint32_t console, LinkConsoleSignal signal)
{
    if (console >= 1 && console <= APP_LINK_CONSOLES_MAX && settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS))
    {
        link_away_pulse(&app->second.away[console], signal, SDL_GetTicks());
    }
}

// Focus on a console that went away goes to console 1, or the first console still here (Q5).
static void focus_one_here(App* app)
{
    AppSecond* second = &app->second;
    for (uint32_t other = 1; other <= APP_LINK_CONSOLES_MAX; other++)
    {
        if ((other == 1 || app_second_runs(app, other)) && !second->away[other].away)
        {
            second->focus = other;
            return;
        }
    }
}

// Every loop, before the views: each console follows what the network wants,
// through its animation (link_away.h).
static void follow_away(App* app, uint64_t now_ms)
{
    AppSecond* second = &app->second;
    bool effects = settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS);
    for (uint32_t console = 1; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        LinkAwayMove move = link_away_update(&second->away[console], effects, now_ms);
        if (move == LinkAwayMove::none)
        {
            continue;
        }
        bool gone = move == LinkAwayMove::gone;
        SDL_Log("Link console %u: %s", console, gone ? "played on a device away" : "back on piccolo's screen");
        if (gone && second->focus == console)
        {
            focus_one_here(app);
        }
    }
}

bool app_second_away(const App* app, uint32_t console)
{
    return console >= 1 && console <= APP_LINK_CONSOLES_MAX && app->second.away[console].away;
}

uint32_t app_second_focus(const App* app)
{
    return app->second.focus;
}

void app_second_set_audio(App* app, AppLinkAudio audio)
{
    if (app_second_audio_offered(audio))
    {
        app->second.audio = audio;
    }
}

AppLinkAudio app_second_audio(const App* app)
{
    return app->second.audio;
}

bool app_second_audio_offered(AppLinkAudio audio)
{
    if (audio == AppLinkAudio::one_device_each)
    {
        return !PICCOLO_MOBILE && !PICCOLO_BROWSER;
    }
    return true;
}

LibretroHost* app_second_host(App* app, uint32_t console)
{
    if (console == 1)
    {
        return app->session.host;
    }
    LinkConsole* one = follower(app, console);
    if (one == nullptr || app_second_state(app, console) != LinkConsoleState::running)
    {
        return nullptr;
    }
    return one->host;
}

void app_second_save_memory(App* app)
{
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        LibretroHost* host = app_second_host(app, console);
        if (host != nullptr && libretro_link_session_waits(&app->second.session, follower(app, console)->link_console))
        {
            libretro_host_save_memory(host);
        }
    }
}

// ---------------------------------------------------------------------------
// Every loop

uint32_t app_second_ports(const App* app)
{
    uint32_t ports = 0;
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        const LinkConsole* one = &app->second.consoles[i];
        if (one->running && one->port + 1 > ports)
        {
            ports = one->port + 1;
        }
    }
    return ports;
}

void app_second_frame(App* app)
{
    AppSecond* second = &app->second;
    second->experimental = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_LINK_CABLE);
    second->leader = second->session_made ? libretro_link_session_leader_info(&second->session) : LibretroLinkLeaderInfo{};
    // Each console's port as the input layer set it this loop
    // (core_session_set_pads), before the game's frame k runs: the link lets
    // the console's frame k start only then, so it plays the same frame's
    // controls as the game's ports. Without external pads only the fixed
    // controls play, on port 1: the other ports are idle.
    const LibretroInputState* pads = &app->session.pads;
    bool external = app->session.external_pads;
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        LinkConsole* one = &second->consoles[i];
        destroy_retired(app, one);   // last loop's draw is done with them
        if (!one->running)
        {
            continue;
        }
        std::lock_guard<std::mutex> guard(one->lock);
        one->input.joypad_buttons[0] = external ? pads->joypad_buttons[one->port] : 0;
        if (external)
        {
            std::memcpy(one->input.analog[0], pads->analog[one->port], sizeof(one->input.analog[0]));
        }
        else
        {
            std::memset(one->input.analog[0], 0, sizeof(one->input.analog[0]));
        }
        one->input.cursor[0] = app->input_state.console_cursor[i + 2];
        one->seen_state = one->state;
        if (one->thread_error != LinkConsoleError::none)
        {
            one->error = one->thread_error;
        }
    }
    // A console whose run ended on its own (its core shut down): finished
    // here, between game frames, as a STOP would.
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        if (second->consoles[i].running && second->consoles[i].seen_state == LinkConsoleState::stopped)
        {
            app_second_stop(app, i + 2, "its run ended on its own");
        }
    }
}

static void upload_one(App* app, LinkConsole* one)
{
    std::lock_guard<std::mutex> guard(one->lock);
    if (one->frame_serial == one->uploaded_serial || one->frame_width == 0)
    {
        return;
    }
    if (!video_texture_created(&one->texture) || one->frame_width > one->texture.capacity_width ||
        one->frame_height > one->texture.capacity_height)
    {
        retire_texture(app, one);   // this loop's draw list may hold it
        uint32_t width = one->frame_width > PICTURE_FIRST_WIDTH ? one->frame_width : PICTURE_FIRST_WIDTH;
        uint32_t height = one->frame_height > PICTURE_FIRST_HEIGHT ? one->frame_height : PICTURE_FIRST_HEIGHT;
        if (!video_texture_create(&one->texture, &app->shell, width, height, FramePixelFormat::xrgb8888, true))
        {
            return;
        }
    }
    if (!app_shell_acquire(&app->shell))
    {
        return;   // the next frame
    }
    if (video_texture_upload(&one->texture, &app->shell, one->frame.data(), one->frame_width, one->frame_height))
    {
        one->uploaded_serial = one->frame_serial;
        one->uploaded_width = one->frame_width;
        one->uploaded_height = one->frame_height;
        one->uploaded_aspect = one->frame_aspect;
        one->uploaded_views = one->frame_views;
    }
}

void app_second_upload(App* app)
{
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        if (app->second.consoles[i].running)
        {
            upload_one(app, &app->second.consoles[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// The consoles on screen

// Console `console`'s P2 CONNECTED or P2 DISCONNECTED this frame, following its signal.
static void update_signal(App* app, uint32_t console, uint64_t now_ms, AppViewSource* source)
{
    AppSecond* second = &app->second;
    const LinkAway* away = &second->away[console];
    VhsEffect* vhs = &second->vhs[console];
    if (away->signal == LinkConsoleSignal::none)
    {
        vhs_effect_stop(vhs);
        return;
    }
    VhsMode mode = away->signal == LinkConsoleSignal::connecting ? VhsMode::connecting : VhsMode::signal_back;
    if (vhs->mode != mode || vhs->start_ms != away->signal_start_ms)
    {
        vhs_effect_start(vhs, mode, away->signal_start_ms);
    }
    vhs_effect_update(vhs, now_ms, &source->vhs);
    VhsOsdFacts facts = {};
    uint32_t port = console == 1 ? 0 : app_second_port(app, console);
    app_vhs_words(app, vhs, &facts, port + 1, &source->words);
    if (mode == VhsMode::signal_back && app->remote.source_played[console - 1])
    {
        source->words.bottom_left[0] = '\0';   // it shows here again (nobody here plays), but its player is still there
    }
}

// Whether console `console`, away, keeps its place on white noise. Not when
// every one is away: then the whole picture is noise (app_vhs.h).
static bool follow_noise(App* app, uint32_t console, uint64_t now_ms)
{
    AppSecond* second = &app->second;
    bool noise = second->away[console].away && second->away_noise[console] && !app->remote.headless_noise;
    if (!noise)
    {
        second->noise_ms[console] = 0;
    }
    else if (second->noise_ms[console] == 0)
    {
        second->noise_ms[console] = now_ms;
    }
    return noise;
}

// Console `console`'s picture as `count` views: its whole frame, or one per
// screen where its core says (a frame that says otherwise is left out until
// it says the same as the game's).
static void split_screens(const AppViewSource* console, const LibretroVideoViews* map, uint32_t count, AppViewSource* views)
{
    uint32_t width = console->texture != nullptr ? console->texture->content_width : 0;
    uint32_t height = console->texture != nullptr ? console->texture->content_height : 0;
    AppScreens screens = {};
    if (count >= 2)
    {
        app_views_screens(map, width, height, &screens);
    }
    for (uint32_t s = 0; s < count; s++)
    {
        AppViewSource* view = &views[s];
        *view = *console;
        view->place[2] = width;
        view->place[3] = height;
        if (count < 2)
        {
            continue;
        }
        if (screens.count != count)
        {
            view->excluded = true;
            view->aspect = 1.0f;
            view->ui_texture = 0;
            view->texture = nullptr;
            continue;
        }
        view->aspect = screens.aspect[s];
        std::memcpy(view->place, screens.place[s], sizeof(view->place));
    }
}

void app_second_views(App* app)
{
    // sources[N - 1] is console N, always (app_views takes a view's place as
    // its identity: its name, the primary): console 1 is the game's own
    // picture, then each console up to the last one running or starting. A
    // console without a picture (still starting, or stopped between two
    // that run) is left out of the layout (excluded) and keeps its place.
    uint64_t now_ms = SDL_GetTicks();
    follow_away(app, now_ms);
    AppViewSource sources[APP_LINK_CONSOLES_MAX] = {};
    uint32_t count = 0;
    const VideoTexture* texture = &app->session.texture;
    if (game_running(app) && texture->has_content && texture->capacity_width > 0 && texture->capacity_height > 0)
    {
        AppViewSource* game = &sources[0];
        game->ui_texture = texture->ui_texture;
        game->texture = &app->session.texture;
        game->aspect = app->session.host->av_info.geometry.aspect_ratio;
        if (game->aspect <= 0.0f && texture->content_height > 0)
        {
            game->aspect = static_cast<float>(texture->content_width) / static_cast<float>(texture->content_height);
        }
        count = game->aspect > 0.0f ? 1 : 0;
        bool pictured = false;   // a console besides the game shows one
        for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX && count > 0; console++)
        {
            if (!app_second_runs(app, console))
            {
                continue;
            }
            AppViewSource* source = &sources[console - 1];
            AppConsolePicture picture = {};
            if (app_second_picture(app, console, &picture) && picture.aspect > 0.0f)
            {
                source->ui_texture = picture.texture;
                source->texture = &follower(app, console)->texture;   // (there: app_second_picture found it)
                source->aspect = picture.aspect;
                pictured = true;
            }
            else
            {
                source->aspect = 1.0f;
                source->excluded = true;
            }
            count = console;
        }
        // Views only once a console besides the game has a picture.
        count = pictured ? count : 0;
        // Consoles played on a device away are left out (the others reflow),
        // or stay on white noise; console 1 stays when nothing else would be left.
        bool any_here = false;
        for (uint32_t i = 0; i < count; i++)
        {
            sources[i].noise_ms = follow_noise(app, i + 1, now_ms) ? app->second.noise_ms[i + 1] : 0;
        }
        for (uint32_t i = 1; i < count; i++)
        {
            if (app->second.away[i + 1].away && sources[i].noise_ms == 0)
            {
                sources[i].excluded = true;
            }
            any_here = any_here || !sources[i].excluded;
        }
        if (count > 0 && app->second.away[1].away && sources[0].noise_ms == 0 && any_here)
        {
            sources[0].excluded = true;
        }
        // Each one's P2 CONNECTED or P2 DISCONNECTED.
        for (uint32_t i = 0; i < count; i++)
        {
            update_signal(app, i + 1, now_ms, &sources[i]);
            if (sources[i].noise_ms != 0)
            {
                app_vhs_white_noise(now_ms, &sources[i].vhs);
            }
        }
        // Places left by stopped consoles below the last one: left out too.
        for (uint32_t i = 1; i < count; i++)
        {
            if (sources[i].aspect <= 0.0f)
            {
                sources[i].aspect = 1.0f;
                sources[i].excluded = true;
            }
        }
    }
    // A core of several screens (a DS): each console's as views of their own, as
    // many as the game's (every console runs the game's core).
    const LibretroVideoViews empty = {};
    uint32_t screens = 1;
    if (count > 0)
    {
        const LibretroVideoViews* map = &app->session.host->video.views;
        AppScreens game = {};
        app_views_screens(map, texture->content_width, texture->content_height, &game);
        screens = game.count >= 2 && game.count * count <= SCREEN_LAYOUT_MAX_VIEWS ? game.count : 1;
    }
    AppViewSource views[SCREEN_LAYOUT_MAX_VIEWS] = {};
    for (uint32_t i = 0; i < count; i++)
    {
        const LinkConsole* one = i > 0 ? follower_const(app, i + 1) : nullptr;
        const LibretroVideoViews* map = i == 0 ? &app->session.host->video.views : (one != nullptr ? &one->uploaded_views : &empty);
        split_screens(&sources[i], map, screens, &views[i * screens]);
    }
    app_views_set_sources(app, views, count * screens, screens);
}

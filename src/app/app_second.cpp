// The link cable's consoles (app_second.h): EXPERIMENTAL.

#include "app_second.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_game.h"
#include "app_views.h"
#include "host_fs.h"
#include "platform.h"

// A cable that didn't say how many consoles it joins: two, as every cable does.
constexpr uint32_t LINK_CONSOLES_UNSAID = 2;
// The texture's first size: a Game Boy Advance's screen and smaller fit.
constexpr uint32_t PICTURE_FIRST_WIDTH = 256;
constexpr uint32_t PICTURE_FIRST_HEIGHT = 224;

// Console `console` (2 up) as an index into AppSecond::consoles, or -1.
static int32_t follower_index(uint32_t console)
{
    if (console < 2 || console > APP_LINK_CONSOLES_MAX)
    {
        return -1;
    }
    return static_cast<int32_t>(console - 2);
}

static AppConsole* follower(App* app, uint32_t console)
{
    int32_t index = follower_index(console);
    return index < 0 ? nullptr : &app->second.consoles[index];
}

static const AppConsole* follower_const(const App* app, uint32_t console)
{
    int32_t index = follower_index(console);
    return index < 0 ? nullptr : &app->second.consoles[index];
}

// ---------------------------------------------------------------------------
// A console's thread

static void set_state(AppConsole* one, AppConsoleState state, AppConsoleError error)
{
    std::lock_guard<std::mutex> guard(one->lock);
    one->state = state;
    one->thread_error = error;
}

// Its picture, for the main thread to upload (XRGB8888: the host converts
// every format unless asked for native ones).
static void keep_picture(AppConsole* one)
{
    const LibretroVideoFrame* video = &one->host->video;
    if (video->pixels == nullptr || video->width == 0 || video->height == 0 || video->bytes_per_pixel != 4)
    {
        return;
    }
    size_t bytes = static_cast<size_t>(video->width) * video->height * 4u;
    float aspect = one->host->av_info.geometry.aspect_ratio;
    if (aspect <= 0.0f)
    {
        aspect = static_cast<float>(video->width) / static_cast<float>(video->height);
    }
    std::lock_guard<std::mutex> guard(one->lock);
    if (one->frame_serial == video->serial)
    {
        return;
    }
    if (one->frame.size() < bytes)
    {
        one->frame.resize(bytes);   // only when the picture grows (reserved at start for a usual size)
    }
    std::memcpy(one->frame.data(), video->pixels, bytes);
    one->frame_width = video->width;
    one->frame_height = video->height;
    one->frame_aspect = aspect;
    one->frame_serial = video->serial;
}

// Its run: on its own thread, or on a fiber of the main thread when the
// core takes the direct link (libretro_link_session_start_follower).
static void console_run(void* user)
{
    AppConsole* one = static_cast<AppConsole*>(user);
    AppSecond* second = one->second;
    LibretroHost* host = one->host;
    LibretroHostConfig config = {};
    config.core_options_version = one->options_version;
    config.language = one->language;
    config.system_directory = one->system_directory.c_str();
    config.saves_directory = one->saves_directory.c_str();
    config.states_directory = one->states_directory.c_str();
    if (!libretro_host_load_core(host, one->core_copy.c_str(), &config))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: could not load the core copy %s",
                     one->link_console, one->core_copy.c_str());
        libretro_link_session_leave(&second->session, one->link_console);
        set_state(one, AppConsoleState::failed, AppConsoleError::core_load);
        return;
    }
    // Two copies of one core must be two libraries, or they'd share globals.
    SDL_Log("Link console %u: its core library at %p, the game's at %p (%s)", one->link_console,
            host->core.library.handle, one->game_library,
            host->core.library.handle != one->game_library ? "different: good" : "THE SAME");
    if (!libretro_host_load_game(host, one->game_path.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: the core refused the game %s", one->link_console,
                     one->game_path.c_str());
        libretro_host_unload_core(host);
        libretro_link_session_leave(&second->session, one->link_console);
        set_state(one, AppConsoleState::failed, AppConsoleError::game_load);
        return;
    }
    set_state(one, AppConsoleState::running, AppConsoleError::none);
    libretro_link_session_join(&second->session, one->link_console);

    // One retro_run per game frame (the link session paces it); false once
    // it was told to stop.
    for (;;)
    {
        LibretroInputState input = {};
        {
            std::lock_guard<std::mutex> guard(one->lock);
            input.joypad_buttons[0] = one->input.joypad_buttons[0];
            std::memcpy(input.analog[0], one->input.analog[0], sizeof(input.analog[0]));
        }
        libretro_host_set_input(host, &input);
        if (!libretro_host_run_frame(host))
        {
            // Why it ends (read without the lock: only for the log).
            SDL_Log("Link console %u: its frames end (%s)", one->link_console,
                    host->shutdown_requested       ? "its core asked to shut down"
                    : second->session.stop_follower || second->session.consoles[one->link_console].stop
                        ? "piccolo asked it to stop"
                    : second->session.released      ? "the link session was released"
                                                    : "its game is not loaded");
            break;
        }
        // Its sound is dropped (muted until the link UI routes it): the next
        // run_frame clears it.
        keep_picture(one);
    }

    libretro_host_unload_game(host);   // its SRAM goes to its own saves folder
    libretro_link_session_leave(&second->session, one->link_console);
    libretro_host_unload_core(host);
    SDL_Log("Link console %u: stopped", one->link_console);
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

// A real copy of the core file, in piccolo's cache folder.
static bool copy_core(App* app, AppConsole* one)
{
    const char* core_path = app->session.host->core_path;
    std::string folder = app->paths.cache + "/second-console";
    if (!host_fs_make_directories(folder.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console: could not make %s", folder.c_str());
        return false;
    }
    // Either separator: on Windows the core's path has backslashes.
    std::string name = core_path;
    size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos)
    {
        name.erase(0, slash + 1);
    }
    std::string copy = folder + "/" + std::to_string(app->second.session.next_console) + "-" + name;
    if (!host_fs_copy(core_path, copy.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console: could not copy %s to %s", core_path, copy.c_str());
        return false;
    }
    one->core_copy = copy;
    return true;
}

// A start that failed before the thread: the console shows `failed`.
static bool start_failed(AppConsole* one, AppConsoleError error)
{
    one->error = error;
    one->seen_state = AppConsoleState::failed;
    std::lock_guard<std::mutex> guard(one->lock);
    one->state = AppConsoleState::failed;
    one->thread_error = error;
    return true;   // it was started, and failed: the UI shows why
}

bool app_second_start(App* app, uint32_t console, const char* game_path)
{
    AppSecond* second = &app->second;
    AppConsole* one = follower(app, console);
    if (one == nullptr || console > app_second_max_consoles(app) || !app_second_supported(app) ||
        app_second_state(app, console) != AppConsoleState::stopped)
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
        return start_failed(one, AppConsoleError::game_load);
    }
    one->game_library = app->session.host->core.library.handle;
    one->error = AppConsoleError::none;
    if (!copy_core(app, one))
    {
        return start_failed(one, AppConsoleError::core_copy);
    }
    one->link_console = libretro_link_session_new_follower(&second->session);
    if (one->link_console == 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: the link session has no console left (restart piccolo)",
                     console);
        host_fs_remove_file(one->core_copy.c_str());
        one->core_copy.clear();
        return start_failed(one, AppConsoleError::no_console);
    }
    // Its own files: console 1's are never shared.
    std::string folder = "console " + std::to_string(console);
    one->saves_directory = std::string(app->session.saves_directory) + "/" + folder;
    one->states_directory = std::string(app->session.states_directory) + "/" + folder;
    one->system_directory = app->session.system_directory;
    one->language = app->session.language;
    one->options_version = app->session.options_version;
    if (!host_fs_make_directories(one->saves_directory.c_str()) || !host_fs_make_directories(one->states_directory.c_str()))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: could not make %s or %s", console,
                    one->saves_directory.c_str(), one->states_directory.c_str());
    }
    one->host = new LibretroHost();
    one->host->link = &second->session;
    one->host->link_console = one->link_console;
    {
        std::lock_guard<std::mutex> guard(one->lock);
        one->input = LibretroInputState{};
        one->frame.reserve(PICTURE_FIRST_WIDTH * PICTURE_FIRST_HEIGHT * 4u);
        one->frame_width = 0;
        one->frame_height = 0;
        one->frame_aspect = 0.0f;
        one->state = AppConsoleState::starting;
        one->thread_error = AppConsoleError::none;
    }
    one->seen_state = AppConsoleState::starting;
    one->uploaded_serial = one->frame_serial;
    one->uploaded_width = 0;
    one->uploaded_height = 0;
    one->uploaded_aspect = 0.0f;
    one->second = second;
    // A core on the direct link runs on a fiber of this thread (one console
    // only); any other on a thread of its own, as many as the cable takes.
    LibretroLinkRun run = libretro_link_session_follower_run(&second->session);
    one->on_fiber = run == LibretroLinkRun::fiber;
    bool started = one->on_fiber ? libretro_link_session_start_follower(&second->session, run, console_run, one)
                                 : libretro_link_session_start_console(&second->session, one->link_console, console_run, one);
    if (!started)
    {
        libretro_link_session_leave(&second->session, one->link_console);
        delete one->host;
        one->host = nullptr;
        host_fs_remove_file(one->core_copy.c_str());
        one->core_copy.clear();
        return start_failed(one, AppConsoleError::no_console);
    }
    one->running = true;
    SDL_Log("Link console %u: starting %s with %s (link console %u, port %u, on a %s)", console,
            one->core_copy.c_str(), one->game_path.c_str(), one->link_console, one->port + 1,
            run == LibretroLinkRun::fiber ? "fiber (direct link)" : "thread");
    return true;
}

void app_second_stop(App* app, uint32_t console, const char* why)
{
    AppSecond* second = &app->second;
    AppConsole* one = follower(app, console);
    if (one == nullptr)
    {
        return;
    }
    if (one->running)
    {
        SDL_Log("Link console %u: stopping (%s)", console, why);
        // Between game frames: it stands at a frame start, waiting for the
        // game's next frame (or still loads); told to stop, it unloads and ends.
        if (one->on_fiber)
        {
            libretro_link_session_finish_follower(&second->session);
        }
        else
        {
            libretro_link_session_finish_console(&second->session, one->link_console);
        }
        one->running = false;
        delete one->host;
        one->host = nullptr;
        host_fs_remove_file(one->core_copy.c_str());
        one->core_copy.clear();
        video_texture_destroy(&one->texture, &app->shell);   // waits for the GPU
    }
    one->error = AppConsoleError::none;
    one->seen_state = AppConsoleState::stopped;
    {
        std::lock_guard<std::mutex> guard(one->lock);
        one->state = AppConsoleState::stopped;
        one->thread_error = AppConsoleError::none;
        one->frame_width = 0;
        one->frame_height = 0;
    }
    if (second->focus == console)
    {
        second->focus = 1;
    }
    // The large view goes back to console 1 (the views shift down by one).
    app_views_set_primary(app, 0);
}

void app_second_stop_all(App* app, const char* why)
{
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        app_second_stop(app, console, why);
    }
}

void app_second_shutdown(App* app)
{
    app_second_stop_all(app, "piccolo is shutting down");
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
    app->second.experimental = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_FEATURES);
    if (!app->second.experimental)
    {
        app_second_stop_all(app, "EXPERIMENTAL FEATURES was turned off");
    }
}

// ---------------------------------------------------------------------------
// What the UI asks

bool app_second_supported(const App* app)
{
    return app->second.experimental && app->second.session_made && game_running(app) &&
           app->second.leader.interface_given;
}

uint32_t app_second_max_consoles(const App* app)
{
    if (!app_second_supported(app))
    {
        return 0;
    }
    uint32_t cable = app->second.leader.max_consoles != 0 ? app->second.leader.max_consoles : LINK_CONSOLES_UNSAID;
    // The direct link pairs the game with one console.
    if (libretro_link_session_follower_run(&app->second.session) == LibretroLinkRun::fiber)
    {
        cable = LINK_CONSOLES_UNSAID;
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

AppConsoleState app_second_state(const App* app, uint32_t console)
{
    if (console == 1)
    {
        return game_running(app) ? AppConsoleState::running : AppConsoleState::stopped;
    }
    const AppConsole* one = follower_const(app, console);
    return one != nullptr ? one->seen_state : AppConsoleState::stopped;
}

AppConsoleError app_second_error(const App* app, uint32_t console)
{
    const AppConsole* one = follower_const(app, console);
    return one != nullptr ? one->error : AppConsoleError::none;
}

bool app_second_linked(const App* app)
{
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        AppConsoleState state = app_second_state(app, console);
        if (state == AppConsoleState::starting || state == AppConsoleState::running)
        {
            return true;
        }
    }
    return false;
}

bool app_second_picture(const App* app, uint32_t console, AppConsolePicture* picture)
{
    *picture = AppConsolePicture{};
    const AppConsole* one = follower_const(app, console);
    if (one == nullptr || !one->running || !one->texture.has_content)
    {
        return false;
    }
    picture->width = one->uploaded_width;
    picture->height = one->uploaded_height;
    picture->aspect = one->uploaded_aspect;
    video_texture_uv_max(&one->texture, &picture->u_max, &picture->v_max);
    picture->texture = one->texture.ui_texture;
    return true;
}

void app_second_set_port(App* app, uint32_t console, uint32_t port)
{
    AppConsole* one = follower(app, console);
    if (one == nullptr || port >= LIBRETRO_MAX_PORTS)
    {
        return;
    }
    // A port plays one console: the one that had it takes this one's old port.
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        AppConsole* other = &app->second.consoles[i];
        if (other != one && other->port == port)
        {
            other->port = one->port;
        }
    }
    one->port = port;
}

uint32_t app_second_port(const App* app, uint32_t console)
{
    const AppConsole* one = follower_const(app, console);
    return one != nullptr ? one->port : 0;
}

void app_second_set_focus(App* app, uint32_t console)
{
    AppConsoleState state = app_second_state(app, console);
    if (console == 1 || state == AppConsoleState::running || state == AppConsoleState::starting)
    {
        app->second.focus = console;
    }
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
    AppConsole* one = follower(app, console);
    if (one == nullptr || app_second_state(app, console) != AppConsoleState::running)
    {
        return nullptr;
    }
    return one->host;
}

// ---------------------------------------------------------------------------
// Every loop

uint32_t app_second_ports(const App* app)
{
    uint32_t ports = 0;
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        const AppConsole* one = &app->second.consoles[i];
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
    second->experimental = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_FEATURES);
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
        AppConsole* one = &second->consoles[i];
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
        one->seen_state = one->state;
        if (one->thread_error != AppConsoleError::none)
        {
            one->error = one->thread_error;
        }
    }
}

static void upload_one(App* app, AppConsole* one)
{
    std::lock_guard<std::mutex> guard(one->lock);
    if (one->frame_serial == one->uploaded_serial || one->frame_width == 0)
    {
        return;
    }
    if (!video_texture_created(&one->texture) || one->frame_width > one->texture.capacity_width ||
        one->frame_height > one->texture.capacity_height)
    {
        video_texture_destroy(&one->texture, &app->shell);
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

void app_second_views(App* app)
{
    // Console 1 (the game's own picture) first, then each console with a
    // picture, in order: SCREEN LAYOUT lays them out, QUICK SWITCH moves
    // between them. A console still starting has no picture yet: it slides
    // in with its first one.
    AppViewSource sources[APP_LINK_CONSOLES_MAX] = {};
    uint32_t count = 0;
    const VideoTexture* texture = &app->session.texture;
    if (game_running(app) && texture->has_content && texture->capacity_width > 0 && texture->capacity_height > 0)
    {
        AppViewSource* game = &sources[count++];
        game->ui_texture = texture->ui_texture;
        game->u_max = static_cast<float>(texture->content_width) / static_cast<float>(texture->capacity_width);
        game->v_max = static_cast<float>(texture->content_height) / static_cast<float>(texture->capacity_height);
        game->aspect = app->session.host->av_info.geometry.aspect_ratio;
        if (game->aspect <= 0.0f && texture->content_height > 0)
        {
            game->aspect = static_cast<float>(texture->content_width) / static_cast<float>(texture->content_height);
        }
        for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX && game->aspect > 0.0f; console++)
        {
            AppConsolePicture picture = {};
            if (!app_second_picture(app, console, &picture) || picture.aspect <= 0.0f)
            {
                continue;
            }
            AppViewSource* source = &sources[count++];
            source->ui_texture = picture.texture;
            source->u_max = picture.u_max;
            source->v_max = picture.v_max;
            source->aspect = picture.aspect;
        }
    }
    app_views_set_sources(app, sources, count >= 2 ? count : 0);
}

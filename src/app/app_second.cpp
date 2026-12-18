// The link cable's consoles (app_second.h): EXPERIMENTAL.

#include "app_second.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_game.h"
#include "app_views.h"
#include "host_fs.h"
#include "libretro_host.h"
#include "link_saves.h"
#include "platform.h"
#include "piccolo_settings.h"
#include "screen_effects.h"

// A cable that didn't say how many consoles it joins: two, as every cable does.
constexpr uint32_t LINK_CONSOLES_UNSAID = 2;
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

// Its sound, for a device that streams it: added to what the main thread
// hasn't taken yet, within what was reserved (no allocation on its run; a
// main thread that stopped taking loses the newest, never blocks it).
static void keep_sound(AppConsole* one)
{
    const LibretroAudioBuffer* audio = &one->host->audio;
    if (audio->frames == 0)
    {
        return;
    }
    std::lock_guard<std::mutex> guard(one->lock);
    size_t count = audio->frames * 2;
    if (!one->keep_sound || one->sound.size() + count > one->sound.capacity())
    {
        return;
    }
    one->sound.insert(one->sound.end(), audio->samples, audio->samples + count);
}

// Its run: on its own thread, taking turns with the main thread when the
// core takes the direct link (libretro_link_session_start_console).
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
    config.files_core_name = one->files_core_name.c_str();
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
            SDL_Log("Link console %u: its frames end (%s)", one->link_console,
                    host->shutdown_requested ? "its core asked to shut down" : "piccolo asked it to stop");
            break;
        }
        // Its sound is muted on piccolo's speakers (until the link UI routes
        // it); kept only for a device that streams this console.
        keep_picture(one);
        keep_sound(one);
    }

    libretro_host_unload_game(host);   // its SRAM goes to its own saves folder
    libretro_link_session_leave(&second->session, one->link_console);
    libretro_host_unload_core(host);
    // Ended: by a stop (app_second_stop sets it stopped too), or on its own
    // (its core shut down), which app_second_frame then finishes.
    set_state(one, AppConsoleState::stopped, AppConsoleError::none);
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

// A real copy of the core file, in piccolo's cache folder, named after the
// console's link console (one copy per console running at once).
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
    std::string copy = folder + "/" + std::to_string(one->link_console) + "-" + name;
    if (!host_fs_copy(core_path, copy.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console: could not copy %s to %s", core_path, copy.c_str());
        return false;
    }
    one->core_copy = copy;
    return true;
}

// A game as the saves compare it: the file's resolved path (symlinks, "..")
// and, for an archive, "#member" after it. A path that can't be resolved is
// kept as given.
static std::string game_key(const std::string* path)
{
    std::string file = *path;
    std::string member;
    size_t hash = file.find('#');
    if (hash != std::string::npos)
    {
        member = file.substr(hash);
        file.resize(hash);
    }
    char resolved[LIBRETRO_PATH_MAX] = {};
    if (host_fs_canonical(file.c_str(), resolved, sizeof(resolved)))
    {
        file = resolved;
    }
    return file + member;
}

// Its SRAM's folder (link_saves.h): its own for the same game, the game's
// normal save for a different one unless another running console keeps it.
static void choose_saves(App* app, uint32_t console, AppConsole* one)
{
    std::string first_path = app->session.host->content_path;
    std::string first = game_key(&first_path);
    one->game_key = game_key(&one->game_path);
    std::vector<std::string> taken;
    for (uint32_t other = 2; other <= APP_LINK_CONSOLES_MAX; other++)
    {
        const AppConsole* that = follower_const(app, other);
        if (other != console && that != nullptr && that->running && that->game_saves)
        {
            taken.push_back(that->game_key);
        }
    }
    LinkSaves saves = link_saves_choose(app->session.saves_directory, console, &one->game_key, &first, &taken);
    one->saves_directory = saves.saves_directory;
    one->game_saves = saves.kind == LinkSavesKind::game;
    if (saves.kind == LinkSavesKind::own_shared)
    {
        SDL_Log("Link console %u: another console keeps %s's save: this one keeps its own in %s", console,
                one->game_path.c_str(), one->saves_directory.c_str());
    }
    else
    {
        SDL_Log("Link console %u: its save in %s (%s)", console, one->saves_directory.c_str(),
                one->game_saves ? "the game's own" : "the same game as console 1");
    }
}

// A start that failed before the thread: the console shows `failed`.
// A console's texture after this loop's draw list may already hold it (a
// stop from a window, a texture outgrown in upload_one): it is destroyed at
// the next loop's start (destroy_retired), never while still to be drawn.
static void retire_texture(App* app, AppConsole* one)
{
    if (!video_texture_created(&one->texture))
    {
        return;
    }
    // A texture retired before is past its last draw (no view took it since).
    for (uint32_t i = 0; i < APP_CONSOLE_RETIRED_MAX; i++)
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

static void destroy_retired(App* app, AppConsole* one)
{
    for (uint32_t i = 0; i < APP_CONSOLE_RETIRED_MAX; i++)
    {
        if (video_texture_created(&one->retired[i]))
        {
            video_texture_destroy(&one->retired[i], &app->shell);   // waits for the GPU
        }
    }
}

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
    one->link_console = libretro_link_session_new_follower(&second->session);
    if (one->link_console == 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: the link session has no console free", console);
        return start_failed(one, AppConsoleError::no_console);
    }
    if (!copy_core(app, one))
    {
        libretro_link_session_finish_console(&second->session, one->link_console);   // frees it
        return start_failed(one, AppConsoleError::core_copy);
    }
    // Its files: console 1's are never shared. Named after the game's core,
    // not the copy's file ("2-mgba_libretro.so").
    char core_name[256] = {};
    libretro_core_short_name(app->session.host->core_path, core_name, sizeof(core_name));
    one->files_core_name = core_name;
    choose_saves(app, console, one);
    one->states_directory = link_saves_own_directory(app->session.states_directory, console);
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
        one->sound.clear();
        one->sound.reserve(CONSOLE_SOUND_RESERVE);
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
    // Each on a thread of its own: a core on the direct link takes turns with
    // this thread (one console only); any other runs at once with the rest,
    // as many as the cable takes.
    LibretroLinkRun run = libretro_link_session_follower_run(&second->session);
    if (!libretro_link_session_start_console(&second->session, one->link_console, run, console_run, one))
    {
        libretro_link_session_finish_console(&second->session, one->link_console);   // frees it
        delete one->host;
        one->host = nullptr;
        host_fs_remove_file(one->core_copy.c_str());
        one->core_copy.clear();
        return start_failed(one, AppConsoleError::no_console);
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
        libretro_link_session_finish_console(&second->session, one->link_console);   // frees its console too
        one->running = false;
        delete one->host;
        one->host = nullptr;
        host_fs_remove_file(one->core_copy.c_str());
        one->core_copy.clear();
        retire_texture(app, one);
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
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        app_second_stop(app, console, why);
    }
}

void app_second_shutdown(App* app)
{
    app_second_stop_all(app, "piccolo is shutting down");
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
    // The link bus's interface, or the direct link (EXT_GET_DIRECT_LINK: the
    // test cores take it instead of the bus).
    bool cable = app->second.leader.interface_given ||
                 (app->second.session_made && libretro_link_session_follower_run(&app->second.session) == LibretroLinkRun::turns);
    return app->second.experimental && app->second.session_made && game_running(app) && cable;
}

uint32_t app_second_max_consoles(const App* app)
{
    if (!app_second_supported(app))
    {
        return 0;
    }
    uint32_t cable = app->second.leader.max_consoles != 0 ? app->second.leader.max_consoles : LINK_CONSOLES_UNSAID;
    // The direct link pairs the game with one console.
    if (libretro_link_session_follower_run(&app->second.session) == LibretroLinkRun::turns)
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

bool app_second_time_travel_off(const App* app)
{
    return game_running(app) &&
           (app_second_linked(app) || (app->session.host != nullptr && libretro_host_linked(app->session.host)));
}

bool app_second_refuse_time_travel(App* app)
{
    if (!app_second_time_travel_off(app))
    {
        return false;
    }
    set_status(app, piccolo_text(&app->strings, Str::second_no_time_travel));
    return true;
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

bool app_second_take_stream(App* app, uint32_t console, uint64_t* serial, AppConsoleStream* out)
{
    out->new_picture = false;
    out->sound.clear();
    AppConsole* one = follower(app, console);
    if (one == nullptr || !one->running)
    {
        return false;
    }
    std::lock_guard<std::mutex> guard(one->lock);
    out->sound.insert(out->sound.end(), one->sound.begin(), one->sound.end());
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
    AppConsole* one = follower(app, console);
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

void app_second_set_away(App* app, uint32_t console, bool away)
{
    if (console >= 1 && console <= APP_LINK_CONSOLES_MAX)
    {
        app->second.away_wanted[console] = away;
    }
}

void app_second_pulse(App* app, uint32_t console, AppConsoleSignal signal)
{
    if (console < 1 || console > APP_LINK_CONSOLES_MAX || !settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS))
    {
        return;
    }
    AppSecond* second = &app->second;
    if (second->away[console] || second->away_wanted[console])
    {
        return;   // going or gone: follow_away plays its own
    }
    second->signal[console] = signal;
    second->signal_start_ms[console] = SDL_GetTicks();
    second->signal_test[console] = false;
    second->signal_pulse[console] = true;
}

void app_second_test_signal(App* app, uint32_t console, AppConsoleSignal signal)
{
    if (console >= 1 && console <= APP_LINK_CONSOLES_MAX)
    {
        app->second.signal[console] = signal;
        app->second.signal_start_ms[console] = SDL_GetTicks();
        app->second.signal_test[console] = true;
    }
}

// Off piccolo's screen, or back on it.
static void move_away(App* app, uint32_t console, bool away)
{
    AppSecond* second = &app->second;
    second->away[console] = away;
    SDL_Log("Link console %u: %s", console, away ? "played on a device away, off piccolo's screen" : "back on piccolo's screen");
    if (away && second->focus == console)
    {
        // Q5: focus goes back to console 1, or the first console still here.
        for (uint32_t other = 1; other <= APP_LINK_CONSOLES_MAX; other++)
        {
            AppConsoleState state = app_second_state(app, other);
            bool runs = other == 1 || state == AppConsoleState::running || state == AppConsoleState::starting;
            if (runs && !second->away[other])
            {
                second->focus = other;
                break;
            }
        }
    }
}

// Every loop, before the views: each console follows what the network
// wants, through its animation; finished animations end.
static void follow_away(App* app, uint64_t now_ms)
{
    AppSecond* second = &app->second;
    bool effects = settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS);
    for (uint32_t console = 1; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        uint64_t ms = now_ms - second->signal_start_ms[console];
        AppConsoleSignal* signal = &second->signal[console];
        bool wanted = second->away_wanted[console];
        if (wanted && !second->away[console])
        {
            if (!effects)
            {
                move_away(app, console, true);
                *signal = AppConsoleSignal::none;
            }
            else if (*signal != AppConsoleSignal::connecting || second->signal_test[console] || second->signal_pulse[console])
            {
                second->signal_pulse[console] = false;
                *signal = AppConsoleSignal::connecting;
                second->signal_start_ms[console] = now_ms;
                second->signal_test[console] = false;
            }
            else if (ms >= SCREEN_EFFECT_CONNECTING_MS)
            {
                move_away(app, console, true);
                *signal = AppConsoleSignal::none;
            }
            continue;
        }
        if (!wanted && second->away[console])
        {
            move_away(app, console, false);
            *signal = effects ? AppConsoleSignal::tuning : AppConsoleSignal::none;
            second->signal_start_ms[console] = now_ms;
            second->signal_test[console] = false;
            second->signal_pulse[console] = false;
            continue;
        }
        // Staying where it is: a CONNECTING called off ends (MENU > DEBUG's
        // plays on), and each ends in its time.
        bool called_off = *signal == AppConsoleSignal::connecting && !second->signal_test[console] &&
                          !second->signal_pulse[console];
        bool over = (*signal == AppConsoleSignal::connecting && ms >= SCREEN_EFFECT_CONNECTING_MS) ||
                    (*signal == AppConsoleSignal::tuning && ms >= SCREEN_EFFECT_TUNING_MS) ||
                    (*signal == AppConsoleSignal::noise && ms >= SCREEN_EFFECT_STATIC_MS);
        if (called_off || over)
        {
            *signal = AppConsoleSignal::none;
            second->signal_test[console] = false;
            second->signal_pulse[console] = false;
        }
    }
}

bool app_second_away(const App* app, uint32_t console)
{
    return console >= 1 && console <= APP_LINK_CONSOLES_MAX && app->second.away[console];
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
        one->seen_state = one->state;
        if (one->thread_error != AppConsoleError::none)
        {
            one->error = one->thread_error;
        }
    }
    // A console whose run ended on its own (its core shut down): finished
    // here, between game frames, as a STOP would.
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        if (second->consoles[i].running && second->consoles[i].seen_state == AppConsoleState::stopped)
        {
            app_second_stop(app, i + 2, "its run ended on its own");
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
    // View N - 1 is console N, always (app_views takes a view's place as its
    // identity: its name, the primary): console 1 is the game's own picture,
    // then one view per console up to the last one running or starting. A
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
        game->u_max = static_cast<float>(texture->content_width) / static_cast<float>(texture->capacity_width);
        game->v_max = static_cast<float>(texture->content_height) / static_cast<float>(texture->capacity_height);
        game->aspect = app->session.host->av_info.geometry.aspect_ratio;
        if (game->aspect <= 0.0f && texture->content_height > 0)
        {
            game->aspect = static_cast<float>(texture->content_width) / static_cast<float>(texture->content_height);
        }
        count = game->aspect > 0.0f ? 1 : 0;
        bool pictured = false;   // a console besides the game shows one
        for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX && count > 0; console++)
        {
            AppConsoleState state = app_second_state(app, console);
            if (state != AppConsoleState::running && state != AppConsoleState::starting)
            {
                continue;
            }
            AppViewSource* source = &sources[console - 1];
            AppConsolePicture picture = {};
            if (app_second_picture(app, console, &picture) && picture.aspect > 0.0f)
            {
                source->ui_texture = picture.texture;
                source->texture = &follower(app, console)->texture;   // (there: app_second_picture found it)
                source->u_max = picture.u_max;
                source->v_max = picture.v_max;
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
        // Consoles played on a device away are left out (the others reflow);
        // console 1 stays when nothing else would be left.
        bool any_here = false;
        for (uint32_t i = 1; i < count; i++)
        {
            if (app->second.away[i + 1])
            {
                sources[i].excluded = true;
            }
            any_here = any_here || !sources[i].excluded;
        }
        if (count > 0 && app->second.away[1] && any_here)
        {
            sources[0].excluded = true;
        }
        // Each one's CONNECTING, TUNING or STATIC.
        for (uint32_t i = 0; i < count; i++)
        {
            uint32_t console = i + 1;
            uint64_t ms = now_ms - app->second.signal_start_ms[console];
            ScreenEffectCaption caption = {};
            if (app->second.signal[console] == AppConsoleSignal::connecting)
            {
                screen_effect_connecting_at(ms, &sources[i].effect, &caption);
            }
            else if (app->second.signal[console] == AppConsoleSignal::tuning)
            {
                screen_effect_tuning_at(ms, &sources[i].effect);
            }
            else if (app->second.signal[console] == AppConsoleSignal::noise)
            {
                screen_effect_static_at(ms, &sources[i].effect);
            }
            sources[i].caption_y = caption.y;
            sources[i].caption_alpha = caption.alpha;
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
    app_views_set_sources(app, sources, count);
}

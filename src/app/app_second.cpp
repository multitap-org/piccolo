// TOOLS > SECOND CONSOLE (app_second.h): a PROOF OF CONCEPT of two consoles
// joined by the libretro link interface.

#include "app_second.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_game.h"
#include "host_fs.h"
#include "ui.h"

// piccolo's port 4 (0-based 3) plays the second console, on its port 1.
constexpr uint32_t SECOND_PICCOLO_PORT = 3;

// ---------------------------------------------------------------------------
// The follower (its thread or fiber)

static void set_status(AppSecond* second, SecondWindowStatus status)
{
    std::lock_guard<std::mutex> guard(second->lock);
    second->status = status;
}

// Its picture, for the main thread to upload (XRGB8888: the host converts
// every format unless asked for native ones).
static void keep_picture(AppSecond* second)
{
    const LibretroVideoFrame* video = &second->host->video;
    if (video->pixels == nullptr || video->width == 0 || video->height == 0 || video->bytes_per_pixel != 4)
    {
        return;
    }
    size_t bytes = static_cast<size_t>(video->width) * video->height * 4u;
    std::lock_guard<std::mutex> guard(second->lock);
    if (second->frame_serial == video->serial)
    {
        return;
    }
    if (second->frame.size() < bytes)
    {
        second->frame.resize(bytes);   // only when the picture grows (reserved at start for a usual size)
    }
    std::memcpy(second->frame.data(), video->pixels, bytes);
    second->frame_width = video->width;
    second->frame_height = video->height;
    second->frame_serial = video->serial;
}

static void follower_run(void* user)
{
    AppSecond* second = static_cast<AppSecond*>(user);
    LibretroHost* host = second->host;
    LibretroHostConfig config = {};
    // No saves of its own: the game's SRAM is the game's (an empty folder
    // keeps nothing), and no savestates.
    config.saves_directory = "";
    config.states_directory = "";
    if (!libretro_host_load_core(host, second->core_copy.c_str(), &config))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Second console: could not load the core copy %s",
                     second->core_copy.c_str());
        set_status(second, SecondWindowStatus::failed);
        return;
    }
    // Two copies of one core must be two libraries, or they'd share globals.
    SDL_Log("Second console: its core library at %p, the game's at %p (%s)", host->core.library.handle,
            second->game_library, host->core.library.handle != second->game_library ? "different: good" : "THE SAME");
    if (!libretro_host_load_game(host, second->game_path.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Second console: could not load the game %s", second->game_path.c_str());
        libretro_host_unload_core(host);
        set_status(second, SecondWindowStatus::failed);
        return;
    }
    set_status(second, SecondWindowStatus::running);
    libretro_link_session_join(&second->session, second->console);

    // One retro_run per game frame (the link session paces it); false once
    // it was told to stop.
    for (;;)
    {
        LibretroInputState input = {};
        {
            std::lock_guard<std::mutex> guard(second->lock);
            input.joypad_buttons[0] = second->input.joypad_buttons[0];
            std::memcpy(input.analog[0], second->input.analog[0], sizeof(input.analog[0]));
        }
        libretro_host_set_input(host, &input);
        if (!libretro_host_run_frame(host))
        {
            // Why it ends (read without the lock: only for the log).
            SDL_Log("Second console: its frames end (%s)",
                    host->shutdown_requested       ? "its core asked to shut down"
                    : second->session.stop_follower ? "piccolo asked it to stop"
                    : second->session.released      ? "the link session was released"
                                                    : "its game is not loaded");
            break;
        }
        // Its sound is dropped (muted for the proof of concept): the next
        // run_frame clears it.
        keep_picture(second);
    }

    libretro_host_unload_game(host);
    libretro_link_session_leave(&second->session, second->console);
    libretro_host_unload_core(host);
    SDL_Log("Second console: stopped");
}

// ---------------------------------------------------------------------------
// Start and stop (main thread)

void app_second_startup(App* app)
{
    AppSecond* second = &app->second;
    second->session_made = libretro_link_session_create(&second->session);
    if (second->session_made)
    {
        app->session.host->link = &second->session;
        app->session.host->link_console = 0;
    }
}

// A real copy of the core file, in piccolo's cache folder.
static bool copy_core(App* app, AppSecond* second)
{
    const char* core_path = app->session.host->core_path;
    std::string folder = app->paths.cache + "/second-console";
    if (!host_fs_make_directories(folder.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Second console: could not make %s", folder.c_str());
        return false;
    }
    // Either separator: on Windows the core's path has backslashes.
    std::string name = core_path;
    size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos)
    {
        name.erase(0, slash + 1);
    }
    std::string copy = folder + "/" + std::to_string(second->session.next_console) + "-" + name;
    if (!host_fs_copy(core_path, copy.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Second console: could not copy %s to %s", core_path, copy.c_str());
        return false;
    }
    second->core_copy = copy;
    return true;
}

void app_second_start(App* app)
{
    AppSecond* second = &app->second;
    if (second->running)
    {
        second_window_open(&second->window);
        return;
    }
    if (!second->session_made || !game_running(app) || app->session.host->content_path[0] == '\0')
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Second console: not started (link session %s, game %s, content path %s)",
                     second->session_made ? "made" : "NOT MADE", game_running(app) ? "running" : "NOT RUNNING",
                     app->session.host->content_path[0] != '\0' ? "set" : "EMPTY");
        return;
    }
    second->game_path = app->session.host->content_path;
    second->game_library = app->session.host->core.library.handle;
    if (!copy_core(app, second))
    {
        return;
    }
    second->console = libretro_link_session_new_follower(&second->session);
    if (second->console == 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Second console: the link session has no console left (restart piccolo)");
        host_fs_remove_file(second->core_copy.c_str());
        return;
    }
    second->host = new LibretroHost();
    second->host->link = &second->session;
    second->host->link_console = second->console;
    {
        std::lock_guard<std::mutex> guard(second->lock);
        second->input = LibretroInputState{};
        second->frame.reserve(256u * 224u * 4u);
        second->frame_width = 0;
        second->frame_height = 0;
        second->status = SecondWindowStatus::starting;
    }
    second->uploaded_serial = second->frame_serial;
    // A core on the direct link runs here on a fiber; any other on a thread.
    LibretroLinkRun run = libretro_link_session_follower_run(&second->session);
    if (!libretro_link_session_start_follower(&second->session, run, follower_run, second))
    {
        delete second->host;
        second->host = nullptr;
        host_fs_remove_file(second->core_copy.c_str());
        second->core_copy.clear();
        return;
    }
    second->running = true;
    second_window_open(&second->window);
    SDL_Log("Second console: starting %s with %s, console %u, on a %s", second->core_copy.c_str(), second->game_path.c_str(),
            second->console, run == LibretroLinkRun::fiber ? "fiber (direct link)" : "thread");
}

void app_second_stop(App* app, const char* why)
{
    AppSecond* second = &app->second;
    second->window.open = false;
    if (!second->running)
    {
        return;
    }
    SDL_Log("Second console: stopping (%s)", why);
    // Between game frames: the follower stands at a frame start, waiting
    // for the game's next frame; told to stop, it unloads and ends.
    libretro_link_session_finish_follower(&second->session);
    second->running = false;
    delete second->host;
    second->host = nullptr;
    host_fs_remove_file(second->core_copy.c_str());
    second->core_copy.clear();
    video_texture_destroy(&second->texture, &app->shell);   // waits for the GPU
}

void app_second_shutdown(App* app)
{
    app_second_stop(app, "piccolo is shutting down");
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

// ---------------------------------------------------------------------------
// Every loop

uint32_t app_second_ports(const App* app)
{
    return app->second.running ? SECOND_PICCOLO_PORT + 1 : 0;
}

void app_second_frame(App* app)
{
    AppSecond* second = &app->second;
    if (!second->running)
    {
        return;
    }
    // Port 4 as the input layer set it this loop (core_session_set_pads), before
    // the game's frame k runs: the link lets the second console's frame k start
    // only then, so it plays the same frame's controls as the game's ports.
    // Without external pads only the fixed controls play, on port 1: port 4 is idle.
    const LibretroInputState* pads = &app->session.pads;
    bool external = app->session.external_pads;
    std::lock_guard<std::mutex> guard(second->lock);
    second->input.joypad_buttons[0] = external ? pads->joypad_buttons[SECOND_PICCOLO_PORT] : 0;
    if (external)
    {
        std::memcpy(second->input.analog[0], pads->analog[SECOND_PICCOLO_PORT], sizeof(second->input.analog[0]));
    }
    else
    {
        std::memset(second->input.analog[0], 0, sizeof(second->input.analog[0]));
    }
}

void app_second_upload(App* app)
{
    AppSecond* second = &app->second;
    if (!second->running)
    {
        return;
    }
    std::lock_guard<std::mutex> guard(second->lock);
    if (second->frame_serial == second->uploaded_serial || second->frame_width == 0)
    {
        return;
    }
    if (!video_texture_created(&second->texture) || second->frame_width > second->texture.capacity_width ||
        second->frame_height > second->texture.capacity_height)
    {
        video_texture_destroy(&second->texture, &app->shell);
        uint32_t width = second->frame_width > 256u ? second->frame_width : 256u;
        uint32_t height = second->frame_height > 224u ? second->frame_height : 224u;
        if (!video_texture_create(&second->texture, &app->shell, width, height, FramePixelFormat::xrgb8888, true))
        {
            return;
        }
    }
    if (!app_shell_acquire(&app->shell))
    {
        return;   // the next frame
    }
    if (video_texture_upload(&second->texture, &app->shell, second->frame.data(), second->frame_width,
                             second->frame_height))
    {
        second->uploaded_serial = second->frame_serial;
    }
}

// ---------------------------------------------------------------------------
// The window

void app_second_view(App* app, UiView* view)
{
    AppSecond* second = &app->second;
    SecondWindowStatus status = SecondWindowStatus::starting;
    uint32_t width = 0;
    uint32_t height = 0;
    {
        std::lock_guard<std::mutex> guard(second->lock);
        status = second->status;
        width = second->frame_width;
        height = second->frame_height;
    }
    float u = 1.0f;
    float v = 1.0f;
    uint64_t texture = 0;
    if (second->texture.has_content)
    {
        video_texture_uv_max(&second->texture, &u, &v);
        texture = second->texture.ui_texture;
    }
    second_window_state(&view->second, &app->strings, status, texture, u, v, width, height);
}

void app_second_windows(App* app, UiWindows* windows)
{
    windows->second = &app->second.window;
}

void app_second_apply(App* app, const UiActions* actions)
{
    second_window_apply(&app->second.window, &actions->second);
    if (actions->second.closed)
    {
        app_second_stop(app, "its window was closed");
    }
}

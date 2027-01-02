// A link cable's console besides the game: its run (link_console.h).

#include "link_console.h"

#include <cstring>

#include <SDL3/SDL.h>

static void set_state(LinkConsole* one, LinkConsoleState state, LinkConsoleError error)
{
    std::lock_guard<std::mutex> guard(one->lock);
    one->state = state;
    one->thread_error = error;
}

// Its picture, for the main thread to upload (XRGB8888: the host converts
// every format unless asked for native ones).
static void keep_picture(LinkConsole* one)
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
    one->frame_views = video->views;
}

// Its sound, for a device that streams it: added to what the main thread
// hasn't taken yet, within what was reserved (no allocation on its run; a
// main thread that stopped taking loses the newest, never blocks it).
static void keep_sound(LinkConsole* one)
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
    size_t kept = one->sound.size();
    one->sound.resize(kept + count);   // within what was reserved
    std::memcpy(one->sound.data() + kept, audio->samples, count * sizeof(int16_t));
}

// Option values every link console's copy starts with, over the core's
// defaults (applied when the core declares the option). melonDS DS takes a
// console's MAC address from its firmware, the same file for every console:
// two consoles with one address never see each other's local wireless. A
// copy makes its address from its username instead (LinkConsole::username).
// Console 1 keeps its firmware's: some games tie their saves to it (Pokémon).
static const LibretroOptionValue LINK_CONSOLE_OPTIONS[] = {
    {"melonds_mac_address_mode", "from-username"},
};

// Its run: on its own thread, taking turns with the main thread when the
// core takes the direct link (libretro_link_session_start_console).
void link_console_run(void* user)
{
    LinkConsole* one = static_cast<LinkConsole*>(user);
    LibretroHost* host = one->host;
    LibretroHostConfig config = {};
    config.core_options_version = one->options_version;
    config.language = one->language;
    config.system_directory = one->system_directory.c_str();
    config.saves_directory = one->saves_directory.c_str();
    config.saves_folder = one->saves_folder.c_str();
    // The files its core writes by itself go with its save, as the game's do.
    std::string save_directory = one->saves_directory;
    if (!save_directory.empty() && !one->saves_folder.empty())
    {
        save_directory += "/" + one->saves_folder;
    }
    config.save_directory = save_directory.c_str();
    config.states_directory = one->states_directory.c_str();
    config.files_core_name = one->files_core_name.c_str();
    config.username = one->username.c_str();
    config.saved_options = LINK_CONSOLE_OPTIONS;
    config.saved_option_count = static_cast<uint32_t>(sizeof(LINK_CONSOLE_OPTIONS) / sizeof(LINK_CONSOLE_OPTIONS[0]));
    if (!libretro_host_load_core(host, one->core_copy.c_str(), &config))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: could not load the core copy %s",
                     one->link_console, one->core_copy.c_str());
        libretro_link_session_leave(one->session, one->link_console);
        set_state(one, LinkConsoleState::failed, LinkConsoleError::core_load);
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
        libretro_host_unload_core_keep_library(host, &one->kept_library);   // (see below)
        libretro_link_session_leave(one->session, one->link_console);
        set_state(one, LinkConsoleState::failed, LinkConsoleError::game_load);
        return;
    }
    set_state(one, LinkConsoleState::running, LinkConsoleError::none);
    libretro_link_session_join(one->session, one->link_console);

    // One retro_run per game frame (the link session paces it); false once
    // it was told to stop.
    for (;;)
    {
        LibretroInputState input = {};
        {
            std::lock_guard<std::mutex> guard(one->lock);
            input.joypad_buttons[0] = one->input.joypad_buttons[0];
            std::memcpy(input.analog[0], one->input.analog[0], sizeof(input.analog[0]));
            input.cursor[0] = one->input.cursor[0];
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
    libretro_link_session_leave(one->session, one->link_console);
    // Its library stays open until the game ends (app_second_close_kept):
    // melonDS's crash handler goes through every copy loaded after console 1's.
    libretro_host_unload_core_keep_library(host, &one->kept_library);
    // Ended: by a stop (app_second_stop sets it stopped too), or on its own
    // (its core shut down), which app_second_frame then finishes.
    set_state(one, LinkConsoleState::stopped, LinkConsoleError::none);
    SDL_Log("Link console %u: stopped", one->link_console);
}

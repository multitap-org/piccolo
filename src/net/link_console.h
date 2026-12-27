#pragma once

// A link cable's console besides the game (app_second.h starts and stops
// it): another LibretroHost with a copy of the game's core, run on a thread
// of its own. Here, what one is and that run: load the core copy and the
// game, then a retro_run per game frame, paced by the link session
// (libretro_link_session.h), until told to stop.
//
// The run owns `host` while it runs. What it shares with the main thread (its
// input, its last picture and sound, its state) is under `lock`. The rest is
// the main thread's.

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "libretro_host.h"
#include "libretro_link_session.h"
#include "video_texture.h"

// A console's state. Console 1 is `running` while a game runs.
enum class LinkConsoleState
{
    stopped,
    starting,   // its core and game are loading on its run
    running,
    failed,     // it couldn't start (app_second_error says why); stopping it clears it
};

// Why a console couldn't start (the UI words it).
enum class LinkConsoleError
{
    none,
    core_copy,      // the copy of the core file couldn't be made (disk full, no cache folder)
    no_console,     // the link session has no console free
    core_load,      // the core copy didn't load
    game_load,      // the core refused the game (a different game it can't run)
};

// Textures a console let go this loop, destroyed at the next one's start
// (its stop and an outgrown picture: at most two in a loop).
constexpr uint32_t LINK_CONSOLE_RETIRED_MAX = 2;

// One more console.
struct LinkConsole
{
    LibretroLinkSession* session = nullptr;   // the cable's (set at start)
    bool          running = false;     // its run was started (main thread's view)
    LibretroHost* host = nullptr;      // made at start, freed at stop; its run's while it runs
    uint32_t      link_console = 0;    // its console on the link session (a free one each start)
    uint32_t      port = 0;            // the piccolo port (0-based) that plays it: console N's is port N at first
    std::string   core_copy;           // the copy of the core it loaded (deleted at stop)
    std::string   game_path;
    std::string   saves_directory;     // <saves>/console N, or <saves> for a different game's own save (link_saves.h)
    std::string   states_directory;    // its own: <states>/console N
    std::string   files_core_name;     // the game's core's short name: its files' <core> (not the copy's)
    std::string   game_key;            // its game, resolved (archive#member): to compare with the others'
    bool          game_saves = false;  // it keeps its game's normal save (saves_directory is <saves>)
    std::string   system_directory;    // the game's (BIOS files are shared)
    uint32_t      language = 0;
    std::string   username;            // GET_USERNAME: "PLAYER N", so each console has its own name
    uint32_t      options_version = 2;
    void*         game_library = nullptr;   // the game's core library handle, to check the copy differs
    // Its core's library, left open by its run's unload
    // (libretro_host_unload_core_keep_library); app_second keeps it until the game ends.
    DynamicLibrary kept_library = {};
    // The main thread's copies of what its run says (refreshed each loop
    // by app_second_frame, and by start and stop), so the UI reads them
    // without the lock.
    LinkConsoleState seen_state = LinkConsoleState::stopped;
    LinkConsoleError error = LinkConsoleError::none;

    // Shared with its run.
    std::mutex           lock;
    LibretroInputState   input = {};        // its port 1: piccolo's `port`, and the mouse or finger over its screens
    std::vector<uint8_t> frame;             // its last picture, XRGB8888, tightly packed
    uint32_t             frame_width = 0;
    uint32_t             frame_height = 0;
    float                frame_aspect = 0.0f;
    uint64_t             frame_serial = 0;
    LibretroVideoViews   frame_views = {};   // where its screens are in it (a DS's two), as its core said
    // Its sound while a device streams it (app_second_set_stream_sound):
    // stereo pairs since the main thread last took them, reserved at start
    // and never grown by its run (what doesn't fit is dropped).
    bool                 keep_sound = false;
    std::vector<int16_t> sound;
    LinkConsoleState      state = LinkConsoleState::stopped;
    LinkConsoleError      thread_error = LinkConsoleError::none;

    // Main thread only: the picture on the GPU, and its size as uploaded.
    VideoTexture texture = {};
    VideoTexture retired[LINK_CONSOLE_RETIRED_MAX] = {};   // this loop's draw list may hold them
    uint64_t     uploaded_serial = 0;
    uint32_t     uploaded_width = 0;
    uint32_t     uploaded_height = 0;
    float        uploaded_aspect = 0.0f;
    LibretroVideoViews uploaded_views = {};
};

// Its run, for libretro_link_session_start_console: `user` is the LinkConsole,
// everything above `lock` set, its `host` made and its state `starting`.
void link_console_run(void* user);

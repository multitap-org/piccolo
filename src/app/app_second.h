#pragma once

// TOOLS > SECOND CONSOLE (link-poc, a PROOF OF CONCEPT): a second instance of
// the running core with the same game, linked to the game by the link cable
// (host-libretro's libretro_link_session.h: RetroArch pull request #20167's
// link interface and link bus).
//
// The second console is a second LibretroHost (the same host code as the
// game's), run on its own OS thread, or on a fiber of the main thread when the
// core takes the direct link (EXT_GET_DIRECT_LINK, an experiment:
// libretro_link_session_follower_run). Either calls retro_run once per frame
// in lockstep with the game: the link session makes its frame k
// wait for the game's frame k to start, and the game's frame k end wait for
// its frame k to end. Its controls are piccolo's port 4 (its own port 1);
// its sound is muted; its picture shows in the SECOND CONSOLE window
// (second_window.h).
//
// libretro cores are one global instance per loaded library: a second dlopen
// of the same file shares the first one's globals. So the second console
// loads a real copy of the core file (another inode), made in piccolo's
// cache folder and deleted when it stops.
//
// Threads: the follower (thread or fiber) owns `host` while it runs. What it
// shares with the main thread (the input for it, its last picture, its
// status) is under `lock`. The main thread stops it between two game frames,
// where both consoles stand at a frame edge.

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "libretro_host.h"
#include "libretro_link_session.h"
#include "second_window.h"
#include "video_texture.h"

struct App;
struct UiView;
struct UiWindows;
struct UiActions;

struct AppSecond
{
    LibretroLinkSession session;   // the game's host is console 0 of it from the start
    bool session_made = false;

    // The follower (the second console).
    bool         running = false;      // the follower was started (main thread's view)
    LibretroHost* host = nullptr;      // made at start, freed at stop; the follower's while it runs
    uint32_t     console = 0;          // its console on the link session
    std::string  core_copy;            // the copy of the core it loaded (deleted at stop)
    std::string  game_path;
    void*        game_library = nullptr;   // the game's core library handle, to check the copy differs

    // Shared with the follower.
    std::mutex           lock;
    LibretroInputState   input = {};        // its port 1: piccolo's port 4
    std::vector<uint8_t> frame;             // its last picture, XRGB8888, tightly packed
    uint32_t             frame_width = 0;
    uint32_t             frame_height = 0;
    uint64_t             frame_serial = 0;
    SecondWindowStatus   status = SecondWindowStatus::starting;

    // Main thread only: the picture on the GPU, and the window.
    VideoTexture texture = {};
    uint64_t     uploaded_serial = 0;
    SecondWindow window = {};
};

// At startup, after core_session_create: the game's host joins the link
// session as console 0. At shutdown, after the game's core is gone.
void app_second_startup(App* app);
void app_second_shutdown(App* app);

// TOOLS > SECOND CONSOLE: starts the second console (nothing without a game,
// or while one runs: then its window just opens again).
void app_second_start(App* app);
// Stops it (its window's X, the game ending). Between game frames.
void app_second_stop(App* app, const char* why);   // why: for the log

// Every loop, after app_update_input and before the game's frame: hands port 4's
// controls to it, for its frame of the same number.
void app_second_frame(App* app);
// The ports piccolo must show while it runs (up to port 4, its port), 0 when stopped.
uint32_t app_second_ports(const App* app);
// After the game's picture was uploaded: its picture too.
void app_second_upload(App* app);

// The SECOND CONSOLE window in the frame's UI.
void app_second_view(App* app, UiView* view);
void app_second_windows(App* app, UiWindows* windows);
void app_second_apply(App* app, const UiActions* actions);

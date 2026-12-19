#pragma once

// The link cable's consoles (EXPERIMENTAL: MENU > DEBUG > EXPERIMENTAL
// FEATURES, off by default; Andrés, 2026-12-09). Console 1 is the game; each
// more console is another instance of the same core, joined to the game by
// the link cable (host-libretro's libretro_link_session.h: RetroArch pull
// request #20167's link interface and link bus).
//
// The API below is what the link UI builds on (PORT MANAGER's GB 2 button,
// START THE SAME GAME / A DIFFERENT GAME; and, still to come, FOCUS, AUDIO
// and the CONSOLE row of CORE OPTIONS / SAVE STATES: design-notes, "PORT
// MANAGER: link cable consoles"). Consoles are numbered as the player
// sees them: 1 is the game, 2 the first one more. Everything is called from
// the main thread. Only stopping a console waits for it: it stands at its next
// frame start (or finishes loading first, then stops). Their pictures share
// piccolo's screen with the game's, console N as view N - 1
// (app_second_views: SCREEN LAYOUT, QUICK SWITCH; design-notes: no second
// window).
//
// Each more console is another LibretroHost (the same host code as the
// game's), run by libretro_link_session_start_console on its own OS thread
// (up to 3 at once, all on the game's cable), or on its own thread taking
// turns with the main thread when the core takes the direct link (EXT_GET_DIRECT_LINK, an experiment:
// libretro_link_session_follower_run; one console only). Each start takes a
// free console of the link session and each stop gives it back. Each calls retro_run
// once per frame in lockstep with the game: the link session makes its frame k
// wait for the game's frame k to start, and the game's frame k end wait for
// every console's frame k to end. Its controls are one of piccolo's ports
// (console N: port N at first), played as its port 1. It has its own saves and states folders
// (`<saves>/console 2/...`): it never shares console 1's files.
//
// libretro cores are one global instance per loaded library: a second dlopen
// of the same file shares the first one's globals. So each console loads a
// real copy of the core file (another inode), made in piccolo's cache folder
// and deleted when it stops.
//
// Threads: a console's run owns its `host` while it runs.
// What it shares with the main thread (its input, its last picture, its
// state) is under `lock`. The main thread stops it between two game frames, where every
// console stands at a frame edge.
//
// Up to APP_LINK_FOLLOWERS_MAX more consoles (a Game Boy Advance's cable
// joins 4; a Game Boy's, and the direct link, 2). Sound: console 1 is heard,
// the others are muted,
// whatever FOCUS and AUDIO say (their routing comes with the link UI).

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "libretro_host.h"
#include "libretro_link_session.h"
#include "video_texture.h"
#include "vhs_effect.h"

struct App;
struct AppSecond;

// The consoles run besides the game at once: what the link session allows.
constexpr uint32_t APP_LINK_FOLLOWERS_MAX = 3;
// Every console, the game's included.
constexpr uint32_t APP_LINK_CONSOLES_MAX = APP_LINK_FOLLOWERS_MAX + 1;

// A console's state. Console 1 is `running` while a game runs.
enum class AppConsoleState
{
    stopped,
    starting,   // its core and game are loading on its run
    running,
    failed,     // it couldn't start (app_second_error says why); stopping it clears it
};

// Why a console couldn't start (the UI words it).
enum class AppConsoleError
{
    none,
    core_copy,      // the copy of the core file couldn't be made (disk full, no cache folder)
    no_console,     // the link session has no console free
    core_load,      // the core copy didn't load
    game_load,      // the core refused the game (a different game it can't run)
};

// AUDIO in SCREEN LAYOUT (design-notes): what the speakers play.
enum class AppLinkAudio
{
    focus_only,        // the console in focus (the default)
    mix,               // every console
    left_right,        // the leftmost on the left channel, the rightmost on the right, each folded to mono
    one_device_each,   // each console on its own output (only where app_second_audio_offered)
};

// A console's last picture, uploaded to the GPU, for the UI to draw where its
// layout puts it.
struct AppConsolePicture
{
    uint64_t texture = 0;     // the UI's texture id (as an image widget takes it)
    float    u_max = 1.0f;    // the picture's part of the texture
    float    v_max = 1.0f;
    uint32_t width = 0;       // the core's frame, in pixels
    uint32_t height = 0;
    float    aspect = 0.0f;   // its display aspect (the core's, else width / height)
};

// Textures a console let go this loop, destroyed at the next one's start
// (its stop and an outgrown picture: at most two in a loop).
constexpr uint32_t APP_CONSOLE_RETIRED_MAX = 2;

// The animation a console plays while it goes to a device away or comes
// back (the VHS look, vhs_effect.h).
enum class AppConsoleSignal
{
    none,
    connecting,   // going: it leaves piccolo's screen when this ends
    back,         // SIGNAL BACK: the device left, or it's on piccolo's screen again
};

// One more console.
struct AppConsole
{
    AppSecond*    second = nullptr;    // its owner (its run gets only this console)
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
    uint32_t      options_version = 2;
    void*         game_library = nullptr;   // the game's core library handle, to check the copy differs
    // The main thread's copies of what its run says (refreshed each loop
    // by app_second_frame, and by start and stop), so the UI reads them
    // without the lock.
    AppConsoleState seen_state = AppConsoleState::stopped;
    AppConsoleError error = AppConsoleError::none;

    // Shared with its run.
    std::mutex           lock;
    LibretroInputState   input = {};        // its port 1: piccolo's `port`
    std::vector<uint8_t> frame;             // its last picture, XRGB8888, tightly packed
    uint32_t             frame_width = 0;
    uint32_t             frame_height = 0;
    float                frame_aspect = 0.0f;
    uint64_t             frame_serial = 0;
    // Its sound while a device streams it (app_second_set_stream_sound):
    // stereo pairs since the main thread last took them, reserved at start
    // and never grown by its run (what doesn't fit is dropped).
    bool                 keep_sound = false;
    std::vector<int16_t> sound;
    AppConsoleState      state = AppConsoleState::stopped;
    AppConsoleError      thread_error = AppConsoleError::none;

    // Main thread only: the picture on the GPU, and its size as uploaded.
    VideoTexture texture = {};
    VideoTexture retired[APP_CONSOLE_RETIRED_MAX] = {};   // this loop's draw list may hold them
    uint64_t     uploaded_serial = 0;
    uint32_t     uploaded_width = 0;
    uint32_t     uploaded_height = 0;
    float        uploaded_aspect = 0.0f;
};

struct AppSecond
{
    LibretroLinkSession session;   // the game's host is console 0 of it from the start
    bool session_made = false;

    AppConsole consoles[APP_LINK_FOLLOWERS_MAX];   // consoles 2, 3...

    // What the game's core said of its cable, read each loop (app_second_frame).
    LibretroLinkLeaderInfo leader = {};
    bool experimental = false;     // EXPERIMENTAL FEATURES, read each loop

    uint32_t     focus = 1;        // the console in focus (heard; console 1 drives the menus anyway)
    // Played on a device away (app_second_set_away): left out of piccolo's
    // screen, by console number (index 0 unused). `away_wanted` is what the
    // network asks; `away` follows it once CONNECTING has played.
    bool         away[APP_LINK_CONSOLES_MAX + 1] = {};
    bool         away_wanted[APP_LINK_CONSOLES_MAX + 1] = {};
    AppConsoleSignal signal[APP_LINK_CONSOLES_MAX + 1] = {};
    uint64_t     signal_start_ms[APP_LINK_CONSOLES_MAX + 1] = {};
    VhsEffect    vhs[APP_LINK_CONSOLES_MAX + 1] = {};   // how it looks, following `signal`
    bool         signal_test[APP_LINK_CONSOLES_MAX + 1] = {};   // MENU > DEBUG's: no away behind it
    // A device joined or left a console that stays on piccolo's screen
    // (app_second_pulse): its animation plays with no away behind it.
    bool         signal_pulse[APP_LINK_CONSOLES_MAX + 1] = {};
    AppLinkAudio audio = AppLinkAudio::focus_only;

};

// At startup, after core_session_create: the game's host joins the link
// session as console 0. At shutdown, after the game's core is gone.
void app_second_startup(App* app);
void app_second_shutdown(App* app);

// --- The link UI's API --------------------------------------------------------

// The game's core takes the link cable (it asked for the link interface,
// env 109), a game runs and EXPERIMENTAL FEATURES is on: the one check the UI
// needs before it shows any of the link's buttons or rows.
bool app_second_supported(const App* app);
// The most consoles the UI may offer, console 1 included: the core's cable's
// (2 for a Game Boy, 4 for a Game Boy Advance; 2 when it didn't say), capped
// at APP_LINK_CONSOLES_MAX. 0 when not supported.
uint32_t app_second_max_consoles(const App* app);
// The game's link protocol ("gb-sio", "gba-sio"; "" until its core attached a
// port), and its core's name ("Gambatte Link"): with the game's file
// extension, what the UI's table of short and long names (GB 2, GAME BOY
// ADVANCE 2) goes by.
const char* app_second_protocol(const App* app);
const char* app_second_core_name(const App* app);

// Starts console `console` (2 up to app_second_max_consoles) with the game's
// core: `game_path` nullptr = the same game as console 1, else another game
// (the core must take it, or the console fails with game_load). False when
// it can't start at all (not supported, a console number out of range, or
// already started); a console that fails later shows `failed`.
bool app_second_start(App* app, uint32_t console, const char* game_path);
// Stops it (between game frames), or clears a failed one. Nothing for console 1.
// A console whose run ends on its own (its core shut down) is stopped by
// app_second_frame.
// `why` is for the log. It waits for the console's run to end: at its next
// frame start, or once its load is done when it still loads.
void app_second_stop(App* app, uint32_t console, const char* why);
// Stops every console but the game (the game ending, EXPERIMENTAL FEATURES off).
void app_second_stop_all(App* app, const char* why);

AppConsoleState app_second_state(const App* app, uint32_t console);
AppConsoleError app_second_error(const App* app, uint32_t console);
// A console other than 1 runs or starts: no DVR (DISABLED WITH CORE
// LINKING). The host's own gate (libretro_host_linked: states, rewind,
// run-ahead) counts a console once it has joined, the only time its peer
// could be left behind; this one is the UI's, and starts with the console.
bool app_second_linked(const App* app);
// The one gate for going back in time (a state load, UNDO LOAD, rewind, the
// DVR) while linked: either test above says linked. refuse also shows
// DISABLED WITH CORE LINKING and returns true then: the caller does nothing
// more (no card of its own).
bool app_second_time_travel_off(const App* app);
bool app_second_refuse_time_travel(App* app);

// Console `console`'s last picture (2 up). False before its first one, and for
// console 1: the game's picture is the screen's own.
bool app_second_picture(const App* app, uint32_t console, AppConsolePicture* picture);

// Console `console`'s picture and sound for remote play (a piccoletto guest
// plays the console of its port, Andrés 2026-12-16): copied out under its
// lock, the picture only when newer than `serial` (then `serial` is its
// serial). XRGB8888, tightly packed. The vectors are the caller's, reused.
struct AppConsoleStream
{
    std::vector<uint8_t> pixels;
    uint32_t             width = 0;
    uint32_t             height = 0;
    float                aspect = 0.0f;
    bool                 new_picture = false;   // pixels hold a picture newer than the serial given
    std::vector<int16_t> sound;                 // stereo pairs since the last take
};
// False for console 1 and a console not running.
bool app_second_take_stream(App* app, uint32_t console, uint64_t* serial, AppConsoleStream* out);
// Whether its run keeps its sound for app_second_take_stream (only while a
// device streams it: otherwise it stays muted and costs nothing).
void app_second_set_stream_sound(App* app, uint32_t console, bool keep);

// The piccolo port (0-based) whose controls play console `console` (2 up), as
// its port 1. A port can play one console only: moving it here takes it from
// the console that had it.
void app_second_set_port(App* app, uint32_t console, uint32_t port);
uint32_t app_second_port(const App* app, uint32_t console);

// A console a piccoletto plays (Andrés, 2026-12-16): it streams there, so it
// leaves piccolo's screen and the others reflow; back when the device leaves
// or moves away. Console 1 too (Q2), unless that would leave the screen
// empty. Focus on a console that goes away returns to the first one still
// here. The network decides which (net_follow_stream_sources), every loop.
// Going, it first plays CONNECTING on its view and leaves when that ends
// (Andrés, 2026-12-08); coming back, the others reflow at once and it
// plays SIGNAL BACK. With EFFECTS off it goes and comes at once.
void app_second_set_away(App* app, uint32_t console, bool away);
// A device joined (CONNECTING) or left (SIGNAL BACK) a console that
// stays on piccolo's screen: the animation plays on its view all the same.
void app_second_pulse(App* app, uint32_t console, AppConsoleSignal signal);
bool app_second_away(const App* app, uint32_t console);
// MENU > DEBUG: console `console` plays CONNECTING or SIGNAL BACK on its view
// now, without going anywhere.
void app_second_test_signal(App* app, uint32_t console, AppConsoleSignal signal);

// FOCUS: the console heard (and later the one the touch pad plays). Console 1
// by default, and again when the focused one stops.
void app_second_set_focus(App* app, uint32_t console);
uint32_t app_second_focus(const App* app);
// AUDIO: kept and returned; the routing itself comes with the link UI.
void app_second_set_audio(App* app, AppLinkAudio audio);
AppLinkAudio app_second_audio(const App* app);
// ONE DEVICE EACH only where the platform plays to several devices at once
// (the desktop); the others everywhere.
bool app_second_audio_offered(AppLinkAudio audio);

// Console `console`'s host, for CORE OPTIONS and SAVE STATES per console:
// console 1's is the game's. Another console's host belongs to its run: use
// it only between game frames (where it waits for the next one), and nullptr
// while it isn't running.
LibretroHost* app_second_host(App* app, uint32_t console);

// After MENU > DEBUG > EXPERIMENTAL FEATURES changed: off stops every console
// but the game.
void app_second_experimental_changed(App* app);

// --- Every loop -----------------------------------------------------------------

// After app_update_input and before the game's frame: reads the game's link
// info and hands each console its port's controls, for its frame of the same
// number.
void app_second_frame(App* app);
// The ports piccolo must show while consoles run (up to the highest port that
// plays one), 0 when none runs.
uint32_t app_second_ports(const App* app);
// After the game's picture was uploaded: the consoles' pictures too.
void app_second_upload(App* app);

// Before the picture is laid out (app_views_prepare): the game's picture and
// each console's as the views, console N as view N - 1, while a console
// besides the game shows one (none otherwise). One without a picture keeps
// its place, left out of the layout (AppViewSource::excluded).
void app_second_views(App* app);

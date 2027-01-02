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
// (`<saves>/<core>/console 2`, link_saves.h; `<states>/console 2`): it never shares console 1's files.
//
// libretro cores are one global instance per loaded library: a second dlopen
// of the same file shares the first one's globals. So each console loads a
// real copy of the core file (another inode), made in piccolo's cache folder
// and deleted when it stops. The browser build loads no libraries: its program
// has the core linked in once per console, with other names in each copy
// (libretro_linked_core.h, web/build.sh), and a console opens its own.
//
// A console's own thread is link_console.h; going to a device away and
// coming back, link_away.h. The main thread stops a console between two game
// frames, where every console stands at a frame edge.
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
#include "link_away.h"
#include "link_console.h"
#include "video_texture.h"
#include "vhs_effect.h"

struct App;

// The consoles run besides the game at once: what the link session allows.
constexpr uint32_t APP_LINK_FOLLOWERS_MAX = 3;
// Every console, the game's included.
constexpr uint32_t APP_LINK_CONSOLES_MAX = APP_LINK_FOLLOWERS_MAX + 1;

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
    uint32_t width = 0;       // the core's frame, in pixels
    uint32_t height = 0;
    float    aspect = 0.0f;   // its display aspect (the core's, else width / height)
};

struct AppSecond
{
    LibretroLinkSession session;   // the game's host is console 0 of it from the start
    bool session_made = false;

    LinkConsole consoles[APP_LINK_FOLLOWERS_MAX];   // consoles 2, 3...

    // What the game's core said of its cable, read each loop (app_second_frame).
    LibretroLinkLeaderInfo leader = {};
    bool experimental = false;     // EXPERIMENTAL FEATURES > LINK CABLE, read each loop
    // A netplay room (PASSTHROUGH, ROLLBACK or LINK CABLE) has the game on the
    // network (app_second_set_netplay): no consoles of the cable meanwhile.
    bool netplay = false;

    uint32_t     focus = 1;        // the console in focus (heard; console 1 drives the menus anyway)
    // Played on a device away (app_second_set_away): left out of piccolo's
    // screen, by console number (index 0 unused).
    LinkAway     away[APP_LINK_CONSOLES_MAX + 1] = {};
    // ...or kept in its place on white noise (GO HEADLESS), and since when (0: not now).
    bool         away_noise[APP_LINK_CONSOLES_MAX + 1] = {};
    uint64_t     noise_ms[APP_LINK_CONSOLES_MAX + 1] = {};
    VhsEffect    vhs[APP_LINK_CONSOLES_MAX + 1] = {};   // how it looks, following `away`'s signal
    AppLinkAudio audio = AppLinkAudio::focus_only;
    // The stopped consoles' core libraries, still open (link_console.h,
    // kept_library), in the order they stopped: closed when the game ends.
    std::vector<DynamicLibrary> kept_libraries;
    std::vector<std::string>    kept_copies;   // their files, deleted once they are closed
    uint32_t copies_made = 0;                   // names each copy of the core apart
};

// At startup, after core_session_create: the game's host joins the link
// session as console 0. At shutdown, before the game's core goes (it makes no
// link call then).
void app_second_startup(App* app);
void app_second_shutdown(App* app);

// --- The link UI's API --------------------------------------------------------

// The game's core takes the link cable (it asked for the link interface,
// env 109), a game runs and EXPERIMENTAL FEATURES > LINK CABLE is on: the one check the UI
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
// already started); a console that fails later shows `failed`. `save`: which
// of that game's four saves it plays with (link_saves.h; 0: the console's own).
bool app_second_start(App* app, uint32_t console, const char* game_path, uint32_t save);
// The saves the consoles not started yet would take on console 1's game, in
// that order: `folders` (APP_LINK_CONSOLES_MAX + 1 of them, by console) inside
// SAVES, "" where nothing may be copied.
void app_second_plan_saves(const App* app, std::string* folders);
// The console playing with the save `save_name` (link_saves_name), 1 for the game's own. 0: none.
uint32_t app_second_save_user(const App* app, const std::string* save_name);
// Console `console` has a save of console 1's game where consoles kept them
// before (link_saves.h): starting it on that game copies it, unless COPY did.
bool app_second_has_old_save(const App* app, uint32_t console);
// Stops it (between game frames), or clears a failed one. Nothing for console 1.
// A console whose run ends on its own (its core shut down) is stopped by
// app_second_frame.
// `why` is for the log. It waits for the console's run to end: at its next
// frame start, or once its load is done when it still loads.
void app_second_stop(App* app, uint32_t console, const char* why);
// Stops every console but the game (the game ending, EXPERIMENTAL FEATURES > LINK CABLE off).
void app_second_stop_all(App* app, const char* why);
// After app_second_stop_all, when the game ends: closes the stopped
// consoles' core libraries, newest first (libretro_host_unload_core_keep_library).
void app_second_close_kept(App* app);

LinkConsoleState app_second_state(const App* app, uint32_t console);
// Running or starting (console 1: a game runs).
bool app_second_runs(const App* app, uint32_t console);
LinkConsoleError app_second_error(const App* app, uint32_t console);
// A console other than 1 runs or starts: no DVR (DISABLED WITH CORE
// LINKING). The host's own gate (libretro_host_linked: states, rewind,
// run-ahead) counts a console once it has joined, the only time its peer
// could be left behind; this one is the UI's, and starts with the console.
bool app_second_linked(const App* app);
// The one gate for taking the game back (a state load, UNDO LOAD, REWIND, the
// DVR; not saving) while linked: either test above says linked. refuse also shows
// DISABLED WITH CORE LINKING and returns true then: the caller does nothing
// more (no card of its own).
bool app_second_rewind_off(const App* app);
bool app_second_refuse_rewind(App* app);
// Fast forward and slow motion while linked, refused with rewind's notice,
// true. Over the network, always: the other device's game runs in real time,
// so a core either holds itself back (LotusGBA: the effect showed and nothing
// went faster) or makes the other one wait. Between consoles here, only fast
// forward, and only when the core asked (SET_FASTFORWARDING_OVERRIDE).
bool app_second_refuse_speed(App* app, bool fast_forward);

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
// Going, it first plays P2 CONNECTED on its view and leaves when that ends
// (Andrés, 2026-12-08); coming back, the others reflow at once and it
// plays P2 DISCONNECTED. With EFFECTS off it goes and comes at once.
// `noise`: its place stays, on white noise that turns very faint, so it shows
// that its player is still there (GO HEADLESS; Andrés, 2026-12-25).
void app_second_set_away(App* app, uint32_t console, bool away, bool noise);
// A device joined (P2 CONNECTED) or left (P2 DISCONNECTED) a console that
// stays on piccolo's screen: the animation plays on its view all the same.
void app_second_pulse(App* app, uint32_t console, LinkConsoleSignal signal);
bool app_second_away(const App* app, uint32_t console);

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
// Every console's save memory to its file, between game frames (the game's:
// libretro_host_save_memory). Not at free pace, where a console may be running
// its core: it writes its own when it stops.
void app_second_save_memory(App* app);

// A netplay room of any mode but STREAM (hosted or joined) takes the game to
// the network, or gives it back. While it has it the game is the only console:
// on stops every other one, and app_second_supported is false (the local LINK
// CABLE can't start; with PASSTHROUGH the network's seats are the consoles'
// numbers, libretro_netpacket.h).
void app_second_set_netplay(App* app, bool on);

// After MENU > DEBUG > EXPERIMENTAL FEATURES > LINK CABLE changed: off stops every console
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
// each console's as the views, in the consoles' order, while a console
// besides the game shows one (none otherwise). A core of several screens (a
// DS) gives each console that many views, one after another. One without a picture keeps
// its place, left out of the layout (AppViewSource::excluded).
void app_second_views(App* app);

#pragma once

// What differs by platform: the one list. Everything else in src/ asks one of
// these questions (named for what is asked, not for which platform answers)
// and has no platform #if of its own. Only this folder spells the platform,
// in SDL's names (SDL_PLATFORM_*), so a rule that depends on the platform is
// found here.
//
// Light on purpose (no GUI, no retroui, no SDL beyond its platform macros):
// the tools/ tests and the modules without a GUI include it.

#include <cstddef>
#include <cstdint>
#include <ctime>

#include <SDL3/SDL_platform_defines.h>

// --- Facts: constants, true or false on the platform that builds ------------

// The browser build (web/, docs/wasm.md): the page owns the window, the core
// is linked in and the network is WebRTC through the beacon only, so some
// settings are hidden there and a few defaults differ (Andrés, 2026-11-21).
#if defined(SDL_PLATFORM_EMSCRIPTEN)
constexpr bool PICCOLO_BROWSER = true;
#else
constexpr bool PICCOLO_BROWSER = false;
#endif

// A phone or tablet (Android; iOS has no build yet and counts as not mobile):
// always full screen, the status and navigation bars hidden and the picture
// under the camera cutout, as piccoletto does (testing round 3). SDL's
// activity does that only for a fullscreen window, so DISPLAY (full screen,
// the window) is hidden there.
#if defined(SDL_PLATFORM_ANDROID)
constexpr bool PICCOLO_MOBILE = true;
#else
constexpr bool PICCOLO_MOBILE = false;
#endif

// Cores load only from the app's private storage: shared storage is noexec
// on Android, so the CORES folder setting is not offered and is ignored
// (app_files.cpp, settings_window.cpp).
#if defined(SDL_PLATFORM_ANDROID)
constexpr bool PICCOLO_CORES_ONLY_IN_APP_STORAGE = true;
#else
constexpr bool PICCOLO_CORES_ONLY_IN_APP_STORAGE = false;
#endif

// TOOLS > CORE MANAGER exists. The browser has none: its core is linked into
// the page's program.
constexpr bool PICCOLO_HAS_CORE_MANAGER = !PICCOLO_BROWSER;

// There is likely a touch screen, so the ON-SCREEN GAMEPAD's settings start
// open (input_window.cpp). (Only Android: on the others a touch screen is
// the exception.)
#if defined(SDL_PLATFORM_ANDROID)
constexpr bool PICCOLO_TOUCH_SCREEN_LIKELY = true;
#else
constexpr bool PICCOLO_TOUCH_SCREEN_LIKELY = false;
#endif

// The on-screen keyboard is on without asking where it is the only way to
// type: phones and tablets (INPUT > ON-SCREEN KEYBOARD, AUTO).
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
constexpr bool PICCOLO_SCREEN_KEYBOARD_ALWAYS = true;
#else
constexpr bool PICCOLO_SCREEN_KEYBOARD_ALWAYS = false;
#endif

// VIDEO > SCALING's AUTO fills the canvas in the browser. A phone's canvas
// is small in CSS pixels, where whole sizes waste a quarter of it (or, one
// size up, cut the picture's edges off), and its many device pixels per CSS
// pixel keep a non-whole size sharp (Andrés, 2026-11-21: "wasteful").
constexpr bool PICCOLO_SCALING_AUTO_FILLS = PICCOLO_BROWSER;

// The rewind's AUTO mode is SNAPSHOTS, never measured, in the browser. The
// core, the page and everything else share one thread there, and SCRUB's
// state every frame was too much on a phone (Andrés, 2026-11-21).
constexpr bool PICCOLO_REWIND_AUTO_IS_SNAPSHOTS = PICCOLO_BROWSER;

// The rewind's MEMORY when set to AUTO, in MiB (before the cap of a quarter
// of the device's memory). The browser's page has 256 MiB in all, games and
// saves included (docs/wasm.md); Android devices have less to spare.
#if defined(SDL_PLATFORM_ANDROID)
constexpr uint64_t PICCOLO_REWIND_AUTO_MEMORY_MEGABYTES = 128;
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
constexpr uint64_t PICCOLO_REWIND_AUTO_MEMORY_MEGABYTES = 32;
#else
constexpr uint64_t PICCOLO_REWIND_AUTO_MEMORY_MEGABYTES = 256;
#endif

// --- Functions: what a fact cannot say --------------------------------------

// `time` as the local calendar time, into `out` (localtime_s on Windows,
// localtime_r elsewhere: the arguments differ and each exists on one side
// only). False when the time cannot be converted.
bool platform_local_time(std::time_t time, std::tm* out);

// --- The device -------------------------------------------------------------

// A console, not a phone: a TV, a handheld with a gamepad of its own, or one
// known by its maker and model (case doesn't matter). Facts of the device, read
// once at the start (Android: PiccoloActivity sets PICCOLO_DEVICE_*).
constexpr size_t PLATFORM_DEVICE_TEXT_SIZE = 64;
struct PlatformDevice
{
    bool tv = false;                 // SDL_IsTV
    bool built_in_gamepad = false;
    char maker[PLATFORM_DEVICE_TEXT_SIZE] = {};   // "" when unknown
    char model[PLATFORM_DEVICE_TEXT_SIZE] = {};
};
bool platform_is_console(const PlatformDevice* device);

// What PiccoloActivity said of the device (`tv` stays false: SDL knows).
// Linux: the board or the computer as the firmware names it (the device
// tree's model, else DMI's vendor and product). Nothing on the other
// platforms.
void platform_read_device(PlatformDevice* device);

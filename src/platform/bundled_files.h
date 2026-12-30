#pragma once

#include <cstdint>
#include <string>

// Files that come inside piccolo's package, found where each platform puts them.
//
// Desktop (bundled_files.cpp): next to the program (SDL_GetBasePath); shipped
// cores (Test libretro) in its cores/ folder, copied into piccolo's cores
// folder when that's somewhere else (Flatpak).
//
// Android (bundled_files_android.cpp): the APK carries cores as
// lib/<abi>/lib<name>_libretro.so (Android only extracts files named lib*.so),
// next to libmain.so; layouts/, themes/ and shaders/ are APK assets, which SDL
// can list and read but host_fs (no SDL in hosts) and librashader can't. They
// are copied out at start (frontends-common's app_assets_shipped_folder).

// Copies the cores shipped in the package into piccolo's cores folder as
// <name>_libretro.so, replacing older copies, so the core catalog lists them
// like any other core. Call before the catalog first looks.
void bundled_files_install_cores(const char* cores_directory);

// One core of the package, `from`, copied to `to`, replacing an older copy
// (bundled_core.cpp, for the platforms that copy). A file that is already the
// same isn't written again: its new time would make the catalog look into the
// core again.
void bundled_files_install_core(const char* from, const char* to);

// The name of piccolo's folder (app_paths: ~/.local/share/<name>,
// /sdcard/<name>). "piccolo", except Android debug builds: "piccolo-debug",
// told by the Java side (PICCOLO_FOLDER_NAME), because the debug package's
// cores live in its own private storage and a shared folder would list paths
// the other package can't open (core cache, RECENT).
const char* bundled_files_folder_name();

// The browser (bundled_files_web.cpp): the file name of the core linked into
// this page's program ("sameboy_libretro.so"); its folder is shared with the
// other cores' pages, so RECENT shows only this core's games. Elsewhere "".
const char* bundled_files_linked_core();

// The link cable's consoles (app_second.h) each need a core with global
// variables of its own. Where cores are files, each loads a copy of the file.
// The browser's program has the core linked in, once per console it can run.
//
// How many consoles this program has the core for, the game's included: 1 in
// a page whose core can't be linked. 0 where cores are files: any number.
uint32_t bundled_files_linked_consoles();
// The file name that opens console `console`'s linked copy (2 up). Elsewhere,
// or without a copy for it, "".
const char* bundled_files_console_core(uint32_t console);

#pragma once

// What to start: a core and its content, as LOAD GAME, RECENT, CONTINUE and a
// paired device (net_games.h) hand it over. No GUI.

#include "libretro_host.h"   // LIBRETRO_PATH_MAX

// What the user chose. CHOOSE FOLDER: the folder in content_path, no core.
// Shader preset: the preset in content_path, or empty for NONE; no core.
struct FilePickerChoice
{
    char core_path[LIBRETRO_PATH_MAX]    = {};
    char content_path[LIBRETRO_PATH_MAX] = {};   // empty = start without content
};

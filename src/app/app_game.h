#pragma once

// A game's life: starting it (from a file, a menu, another device), its
// pause, and the actions on it while it runs.
// (app_game.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "core_catalog.h"
#include "core_rewind.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "game_mode.h"
#include "libretro.h"
#include "libretro_host.h"
#include "message_widget.h"
#include "text_input_window.h"

struct App;

// The game: what app_game.cpp keeps between frames (app->game).
struct AppGame
{
    CoreCatalog catalog = {};
    std::string    cores_directory;   // the one the catalog lists now
    char           core_name[256] = {};   // for the core/game settings layers ("" = none)
    char           game_name[256] = {};
    // The running core's file name ("snes9x_libretro.so", "" = no game): set once when a game
    // starts, cleared when it ends. TOOLS > CORES never replaces or removes it.
    char running_core_file[LIBRETRO_PATH_MAX]            = {};
    // What the LOAD GAME window picked, started at the top of the NEXT loop:
    // starting stops the old core, which destroys the texture this frame's
    // picture may already have been queued with (a crash at render time).
    FilePickerChoice pending_start = {};
    bool             has_pending_start = false;
    bool      pending_close_game = false;   // CLOSE GAME: done at the top of the next loop (like starts)
    // PAUSE WHEN CONTROLLERS DISCONNECT: what played last, and the pause it set.
    uint64_t   resumed_ms = 0;   // the player's pause last lifted: PLAY shows a moment (state_widget.h)
    bool       played_with_gamepad = false;   // the last game input came from a local gamepad (CONTROLLERS cause)
    bool       android_background = false;    // the app is in the background (BACKGROUND cause)
    MessageWidget messages = {};   // what piccolo reports, as HUD cards (set_status)
    // A core's TEXT request (text_input_window.h): open while it's pending.
    TextInputWindow  text_input_window = {};
    GameMode game_mode = {};   // held while a game runs (GAME MODE setting)
    CoreRewind  rewind;                // the rewind's history (CoreSession::rewind points here; set up by rewind_setup.h)
    DvrWidget   dvr;                   // the rewind DVR's GUI over that history (dvr_widget.h)
    uint64_t    played_from_ms = 0;    // the last PLAY FROM HERE (SDL ticks, 0 = none): the PLAY state icon, the screen effects
    bool screensaver_allowed = false;   // what we last told SDL
};

// What runs, and telling the player
bool game_running(const App* app);
bool text_input_pending(const App* app);
void set_status(App* app, const char* text);
// What the core session last said, in piccolo's words when its message_key
// names a string (core errors, unreadable save or state), else its English.
const char* session_message(App* app);
void report_session(App* app, bool ok, bool announce);

// Pause
void toggle_user_pause(App* app);
void update_pause(App* app);

// A game ends
void app_game_ending(App* app);
void app_game_ended(App* app);

// Starting a game
bool start_game(App* app, const FilePickerChoice* choice);
void app_open_file(void* data, const char* path);

bool soft_reset(App* app);
bool hard_reset(App* app);
void close_game(App* app);
void open_game_dvr(App* app);
void open_controllers(App* app);

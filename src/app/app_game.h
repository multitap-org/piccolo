#pragma once

// A game's life: starting it (from a file, a menu, another device), its
// pause, and the actions on it while it runs.
// (app_game.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "core_catalog.h"
#include "core_rewind.h"
#include "core_session.h"
#include "dvr_widget.h"
#include "game_choice.h"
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
    // starts, cleared when it ends. TOOLS > CORE MANAGER never replaces or removes it.
    char running_core_file[LIBRETRO_PATH_MAX]            = {};
    // What the LOAD GAME window picked, started at the top of the NEXT loop:
    // starting stops the old core, which destroys the texture this frame's
    // picture may already have been queued with (a crash at render time).
    FilePickerChoice pending_start = {};
    bool             has_pending_start = false;
    bool      pending_close_game = false;   // CLOSE GAME: done at the top of the next loop (like starts)
    // PAUSE WHEN CONTROLLERS DISCONNECT: what played last, and the pause it set.
    uint64_t   resumed_ms = 0;   // the player's pause last lifted: PLAY shows a moment (state_widget.h)
    uint64_t   refused_ms = 0;   // the link last refused something: the NO sign shows a moment
    bool       played_with_gamepad = false;   // the last game input came from a local gamepad (CONTROLLERS cause)
    bool       android_background = false;    // the app is in the background (BACKGROUND cause)
    bool       android_small_window = false;  // ...or only its picture is left, in a TV's small window (app_background.h)
    MessageWidget messages = {};   // what piccolo reports, as HUD cards (set_status)
    // A core's TEXT request (text_input_window.h): open while it's pending.
    TextInputWindow  text_input_window = {};
    GameMode game_mode = {};   // held while a game runs (GAME MODE setting)
    CoreRewind  rewind;                // the rewind's history (CoreSession::rewind points here; set up by rewind_setup.h)
    DvrWidget   dvr;                   // the rewind DVR's GUI over that history (dvr_widget.h)
    uint64_t    measure_until_ms = 0;  // MEASURE AGAIN: the game alone, no input taken, until then (0: not measuring)
    uint64_t    played_from_ms = 0;    // the last FORK FROM HERE (SDL ticks, 0 = none): the PLAY state icon, the screen effects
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
void request_start(App* app, const char* core_path, const char* content_path);
SavesScope saves_scope(const App* app);   // SCOPED SAVES, for the next start
void app_open_file(void* data, const char* path);
// LOAD GAME in `folder` ("": the first game folder) for the core at `core_path`,
// which can't be changed there; its title ends with `title_end`. False, and not
// open, when that core isn't in the catalog.
// Reads the cores' folder again. Always this, never core_catalog_scan alone:
// LOAD GAME may be open, and keeps its core through the new order.
void app_scan_cores(App* app);
bool app_open_locked_picker(App* app, const char* folder, const char* core_path, const char* title_end);

bool soft_reset(App* app);
bool hard_reset(App* app);
void close_game(App* app);

// MEASURE AGAIN (SETTINGS > GENERAL > REWIND; Andrés, 2026-12-02): AUTO forgets
// the game's verdict and measures it again, the game alone on the screen and
// no input taken, for REWIND_MEASURE_MS; then back to the menu it came from,
// which stayed up underneath. AUTO's own measurement is
// CORE_REWIND_WARMUP_SECONDS and CORE_REWIND_MEASURE_FRAMES frames: 7 s at 60
// fps, 7.4 s at 50. A game too slow to finish goes on measuring when played.
constexpr uint64_t REWIND_MEASURE_MS = 10000;
bool rewind_measure_possible(const App* app);   // AUTO decides for the game that runs
void rewind_measure_start(App* app);
bool rewind_measuring(const App* app);
void rewind_measure_update(App* app);   // every loop, before the input: ends it
void open_controllers(App* app);

#pragma once

// What has piccolo's screen and input: one stack of what is open
// (docs/design-notes.md, "B (Andrés, 2026-12-02)" and "What pauses a core").
// No ImGui and no SDL here, so the rules can be tested alone
// (tests/ui_mode_test.cpp); app_ui_modes.cpp opens and closes the windows
// themselves.
//
// The rule: what opens goes on top of what was there; closing only closes it
// and what was under is back. Nothing open: the game has the input. Without a
// game MAIN MENU is always at the bottom.
//
// Back talks to the top of the stack only (app_ui_modes.cpp):
//   a tap of B             up a page inside it, if it has one; else nothing
//   B or SELECT held       it closes
//   Escape, Android's BACK up a page, else it closes, at once
// An open list or question closes first, and a grab before anything.
//
// Everything that depends on what is open comes from ui_derive(), in one
// place: the input router's layer, the hotkeys' modifier, the on-screen pad,
// the pause and its causes, and when AUTO FRAME DELAY stops measuring.

#include <cstdint>

// What can be open. Each is drawn by its own module; app_ui_modes.cpp keeps
// the modules' open flags and the stack in step (a window closing itself with
// its X leaves the stack).
enum class UiLayer
{
    none,
    main_menu,         // the menu bar, or the phone's HOME and ☰
    // During play only (ui_layer_needs_game):
    quick_menu,        // QUICK MENU: the actions on the running core
    ports,             // DEVICES (the ports widget's popup)
    text_input,        // a core's TEXT request (libretro extension); the core waits for it
    shader_check,      // KEEP / REVERT a preset that's too slow; it measures the frame time
    dvr,               // the DVR's GUI (piccolo-rewind): leaving it goes to the game
    remapper,          // the remapper widget (HOLD START in PORT MANAGER): REMAP ALL, EDIT MAPPING, the creators
    link_cable,        // LINK CABLE: the link cable's consoles to add (link_cable_window.h)
    screen_manager,    // SCREEN MANAGER: the game's views' layout (F7, app_views.h)
    slots,             // SAVE SLOTS: the slot SAVE STATE and LOAD STATE use (F3, app_slots.h)
    save_file,         // SAVE FILE: which of its saves the game is played with (app_save_file.h)
    // Windows:
    load_game,
    choose_folder,     // CHOOSE FOLDER (the file picker, from SETTINGS)
    settings,
    image_settings,
    shader_params,     // QUICK MENU > PICTURE > PARAMETERS
    core_options,      // CORE OPTIONS MANAGER
    cores,             // TOOLS > CORE MANAGER
    share,             // TOOLS > FILE MANAGER
    input,             // SETTINGS > INPUT
    map_controller,    // MAP CONTROLLER
    safe_start,        // SAFE START (after a crash, before the game starts)
    newer_save,        // a newer save elsewhere, asked before the game starts (app_save_file.h)
    load_core,         // FILE MANAGER's LOAD: which core (load_core_window.h)
    device_game,       // a game of another device on its way here, or why it can't start (device_game_window.h)
    debug,             // the debug window
    pad_editor,        // the on-screen pad's EDIT LAYOUT (drawn by the overlay)
    choose_shader,     // GAME > PICTURE > PRESET > CHOOSE: the shader picker
    about,             // MISC > ABOUT
    help,              // MISC > HELP (F1)
    continue_window,   // RECENT GAMES: the desktop's CONTINUE (RECENT > SHOW RECENTS)
    settings_error,    // SETTINGS COULD NOT BE READ
    netplay,           // TOOLS > NETPLAY (netplay_window.h)
    pair,              // TOOLS > PAIR, also a device asking to pair
    devices,           // TOOLS > DEVICES: connected and paired devices
    tour,              // the first start's tour (tour.h), over what it explains; a game waits for it
    count,
};

constexpr uint32_t UI_LAYER_MAX = static_cast<uint32_t>(UiLayer::count);

// Input grabs: a control is being read raw for a binding. Owned by what was on
// top when it started, cancelled when that closes.
enum class UiGrab
{
    none,
    capture,   // SET (INPUT, EDIT MAPPING): input_capture_*
    mapping,   // MAP CONTROLLER: the router suspended
    macro,     // the macro recorder
};

struct UiState
{
    UiLayer  stack[UI_LAYER_MAX] = {UiLayer::main_menu};   // what is open, the bottom first
    uint32_t count = 1;
    bool     game_running = false;             // set by ui_game_started / ui_game_stopped
    UiGrab   grab = UiGrab::none;
    UiLayer  grab_layer = UiLayer::none;       // its owner (none: the game)
    bool     user_paused = false;              // the USER pause cause: only the user lifts it
    bool     user_pause_lifted = false;        // leaving QUICK MENU lifted it (the app shows PLAY and clears this)
    uint32_t changes = 0;                      // counts the times the input changed hands (ui_context)
};

// A game started (everything closed, no USER pause: it was the old game's) or
// stopped (what needs a game closes). Stopping again does nothing.
void ui_game_started(UiState* state);
void ui_game_stopped(UiState* state);

// Opens on top (already open: moves there). False: refused, it needs a game.
bool ui_open(UiState* state, UiLayer layer);
// Closes only it (MAIN MENU stays while no game runs). The DVR on top: every
// way out of it goes to the game.
void ui_close(UiState* state, UiLayer layer);
// Everything closes: the game has the input (refused without a game). QUICK
// MENU closing with the game next lifts the USER pause, however it closes.
bool ui_to_game(UiState* state);

bool    ui_is_open(const UiState* state, UiLayer layer);
UiLayer ui_top(const UiState* state);          // none: the game
bool    ui_layer_needs_game(UiLayer layer);
// Who has the input: none (the game), what needs a game, or main_menu (it and
// every window). `changes` counts this changing: app_ui_modes.cpp then lets go
// of every held key and cancels any grab.
UiLayer ui_context(const UiState* state);
// MAIN MENU shows: open, under windows at most.
bool    ui_menu_shown(const UiState* state);

// A grab starts (owned by the top now) or ends. Orphaned: its owner is gone;
// app_ui_modes.cpp cancels it (the lockout guard).
void ui_grab_begin(UiState* state, UiGrab grab);
void ui_grab_end(UiState* state);
bool ui_grab_orphaned(const UiState* state);

// What gets a back: B, Escape and Android's back button.
enum class UiBack
{
    none,              // the game's own key
    cancel_grab,       // a control is being read: that's cancelled, nothing closes
    close_list,        // an open list, popup or question
    top,               // the top of the stack: up a page, or it closes
    open_quick_menu,   // Android's back button in the game
};

// `list_open`: a list, popup or question is open over the top. `back_button`:
// Android's, which in the game opens QUICK MENU (Andrés, 2026-12-01).
UiBack ui_back(const UiState* state, bool list_open, bool back_button);

// `layer` closes and what was under it shows, even the DVR (whose own
// closing, RESUME or FORK, goes to the game: ui_close).
void ui_close_to_under(UiState* state, UiLayer layer);

// Android: BACK on a gamepad is the system's back, whatever it is bound to,
// while anything is open. In the game it's the gamepad's button, and while a
// control is being read for a binding too.
bool ui_takes_gamepad_back(const UiState* state);

// The pause causes (a bit each; the pause is their sum).
enum class UiPause
{
    menu,          // a window that isn't a HUD, with PAUSE IN MENU
    focus,         // the window lost focus, with PAUSE ON FOCUS LOSS
    controllers,   // every controller gone, with PAUSE WHEN CONTROLLERS DISCONNECT
    user,          // the PAUSE hotkey / button / menu item, a device's PAUSE
    background,    // Android: piccolo is behind the other apps and nobody plays from another device
    pairing,       // a device asks to pair: its dialog is up (Andrés, 2026-11-22)
    count,
};

uint32_t ui_pause_bit(UiPause cause);

// What ui_derive() needs besides the state: settings and facts of this frame.
struct UiFacts
{
    bool pause_in_menu = false;         // PAUSE IN MENU
    bool pause_on_focus_loss = false;   // PAUSE ON FOCUS LOSS
    bool pause_on_disconnect = false;   // PAUSE WHEN CONTROLLERS DISCONNECT
    bool focused = true;
    bool played_away = false;           // somebody plays from another device (app_played_away): they aren't at this window
    bool headless = false;              // HEADLESS MODE: nobody sees this window's menus
    bool played_with_gamepad = false;   // the last game input came from a local gamepad
    bool gamepad_on_port = false;       // a local gamepad is on a port now
    bool background = false;            // Android: behind the other apps
    bool measuring = false;             // MEASURE AGAIN: the game alone, no input taken
    bool pairing_request = false;       // a device asks to pair (TOOLS > PAIR... shows it)
};

struct UiDerived
{
    bool     interface_layer = false;         // the router's INTERFACE layer: the core gets no input
    bool     keyboard_hotkeys_free = false;   // the keyboard's hotkeys without the modifier (MAIN MENU, the sheets over the game)
    bool     overlay_active = false;          // the on-screen pad takes touches (GAME only)
    uint32_t pause = 0;                       // UiPause bits; 0 = runs
    bool     frame_delay_interrupt = false;   // AUTO FRAME DELAY stops measuring
};

UiDerived ui_derive(const UiState* state, const UiFacts* facts);

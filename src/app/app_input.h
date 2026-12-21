#pragma once

// Input, once per loop: the hotkeys, gamepads driving the UI, what the
// controllers say to the core session, and SDL's events.
// (app_input.cpp; each function's comment is at its definition.)

#include <cstddef>
#include <cstdint>
#include <vector>

#include "button_guide.h"
#include "input_bindings.h"
#include "input_hold.h"
#include "input_layouts.h"
#include "input_sdl.h"
#include "input_window.h"
#include "libretro.h"
#include "libretro_host.h"
#include "map_window.h"
#include "mobile_home.h"
#include "onscreen_pad.h"
#include "ports_widget.h"
#include "remap_prompt.h"
#include "bind_capture.h"
#include "core_config_window.h"
#include "macro_recorder.h"
#include "remapper.h"
#include "remapper_widget.h"
#include "menu_button.h"
#include "overlay_window.h"
#include "rotate_widget.h"
#include "button_guide_bar.h"
#include "ui_toolkit.h"

struct App;

// Gamepads drive the menus and dialogs as the keyboard does: their
// interface actions become the toolkit's move and activate keys; BACK
// closes an open list or popup, otherwise the topmost window (as Escape).
struct UiKey
{
    InputAction action;
    UiNavKey    key;
};

static const UiKey UI_KEYS[] = {
    {InputAction::ui_up, UiNavKey::up},
    {InputAction::ui_down, UiNavKey::down},
    {InputAction::ui_left, UiNavKey::left},
    {InputAction::ui_right, UiNavKey::right},
    {InputAction::ui_accept, UiNavKey::accept},
};
constexpr size_t UI_KEY_COUNT = sizeof(UI_KEYS) / sizeof(UI_KEYS[0]);

// The touch gamepad's loose buttons: whose set is loaded, its file (app_overlay.cpp).
struct AppOverlay
{
    SettingsFile             file;
    std::string              path;
    std::string              core;                 // the set's
    std::string              game;
    bool                     game_scope = false;   // the game has its own
    bool                     playing = false;      // last frame
    bool                     editing = false;
    OverlayChoices           choices;
    std::vector<std::string> keys_down;            // the keys the core was told are held
};

// Input: what app_input.cpp keeps between frames (app->input_state).
struct AppInputState
{
    bool        pad_edit_from_input = false;   // EDIT LAYOUT opened from INPUT > OVERLAY: closed, back there
    InputSdl    input_sdl = {};   // the keyboard and gamepads, from SDL
    bool        ui_keys_down[UI_KEY_COUNT] = {};   // gamepad interface actions given to the toolkit as keys (drive_ui_with_gamepads)
    bool        ui_back_down = false;
    // RESET and ALTERNATE, the UI actions of their own (Andrés, 2026-12-04):
    // from any controller in the interface, the keyboard's too (not while text is typed).
    InputTapHold ui_reset_button;          // a tap resets the focused row, held off every scope
    bool        ui_reset_tap = false;      // ...this frame
    bool        ui_reset_held = false;
    bool        ui_alternate_pressed = false;   // ALTERNATE went down this frame
    bool        ui_alternate_held = false;      // ...is down (IMAGE SETTINGS, PARAMETERS: the picture before)
    uint64_t    ui_back_since_ms = 0;      // BACK / SELECT held since (0 = not held)
    bool        ui_back_done = false;      // this hold already closed a window
    uint64_t    escape_since_ms = 0;       // Escape held since, in the UI (0 = not held): held, to the game
    // GAME FOCUS (B8; Andrés, 2026-12-04), the keyboard's only: while it is on
    // (and the game has the keyboard) every key is the game's, no hotkey fires.
    // On by itself when the core asks for a keyboard (its keyboard callback, a
    // keyboard device on a port); Scroll Lock turns it on and off.
    bool        game_focus = false;
    bool        game_focus_wanted = false;   // the core asked for a keyboard (last frame): a change turns it on / off
    InputWindow input_window = {};   // CONFIG > INPUT
    BindCapture bind_capture;        // ...its SET / BIND ALL in progress
    MapWindow   map_window = {};     // MAP CONTROLLER
    std::vector<uint32_t> map_offered;   // joysticks offered MAP CONTROLLER this session
    LibretroInputState cursor_input = {};
    bool               mouse_grabbed = false;
    bool               mouse_released = false;   // MOUSE GRAB let it go
    uint64_t    last_input_ms = 0;     // the last key, button, stick, mouse or touch
    bool        someone_joined = false;   // a controller joined a port with START since the start (button_guide_play)
    bool        keyboard_there = false;   // the phone UI: a real keyboard (asked now and then)
    uint64_t    keyboard_asked_ms = 0;    // when it is asked next
    ButtonGuide button_guide;          // who drives the menus, for the line at the bottom (button_guide.h)
    PortsWidget ports_widget;          // the ports' tabs over the game, and DEVICES (the ports hotkey)
    uint64_t    ports_ping_ms = 0;     // when the tabs' pings were last read
    OnscreenPad onscreen_pad;          // the touch gamepad over the game (onscreen_pad.h)
    AppOverlay  overlay;               // the pad's loose buttons and menus (app_overlay.h)
    MenuButton  menu_button;           // the floating ☰ over the game (menu_button.h)
    TouchDevice touch_device;          // its device in the router, and AUTO hiding it (touch_device.h)
    MobileHome  mobile_home;           // the phone UI's HOME and ☰ (app->phone_ui; mobile_home.h)
    RotateWidget rotate_widget;        // ROTATE during play on the phone UI, a few seconds after a turn (rotate_widget.h)
    RemapPrompt remap_prompt;          // HOLD START TO REMAP: a card per undecided controller (remap_prompt.h)
    uint32_t    hud_finger = 0;        // the HUD card a finger or the mouse holds this frame (hud_action.h's press ids; 0: none)
    // The remapper widget (remapper.h): its flow, and the CONTROLS instance its
    // EDIT MAPPING and creators run on (open on that controller's remap), with
    // its own SET and macro recorder.
    Remapper         remapper;
    CoreConfigWindow remapper_config;
    BindCapture      remapper_capture;
    MacroRecorder    remapper_recorder;
    // REMAP held in the remapper: to the game to try it; held again in the
    // game (the keyboard's F9), back where it was (Andrés, 2026-12-17).
    InputHold        remap_trip_hold;
    bool             remap_trip = false;   // left that way: the way back is open
};

// The controllers, once per loop
bool gamepad_on_a_port(const App* app);
const InputLayout* find_layout_by_name(const InputLayouts* layouts, const char* name);
const InputLayout* auto_layout(const App* app);
void app_update_input(App* app);
void button_guide_fill(const App* app, ButtonGuideBarState* state);
// Who drives the menus over the remapper widget (the button guide's driver,
// the last device used): the pad being remapped, the keyboard or another pad,
// or the mouse / a finger (pointer). `*controller`: the one driving (its
// names), the remapped one when none does.
RemapperDriver app_remapper_driver(const App* app, uint32_t* controller);
// `action`'s key on the keyboard, short as the button guide writes it (F7,
// PG UP), or nothing (no keyboard, or nothing bound there).
void app_input_keyboard_key_name(const App* app, InputAction action, char* out, size_t out_size);
// `action`'s name on the controller that drives the menus now, as the
// button guide names it (a pad's LB, the keyboard's PG UP), or nothing (a
// finger with no pad or keyboard to name).
void app_input_driver_key_name(const App* app, InputAction action, char* out, size_t out_size);

// Events
void app_handle_events(App* app);

// The HUD cards' action lines say what a finger does (TAP AND HOLD HERE...)
// rather than a button: a touch screen, and no pad or keyboard drives the menus.
bool app_hud_touch(const App* app);

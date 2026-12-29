#pragma once

// Input, once per loop: the hotkeys, gamepads driving the UI, what the
// controllers say to the core session, and SDL's events.
// (app_input.cpp; each function's comment is at its definition.)

#include <cstddef>
#include <cstdint>
#include <vector>

#include "button_guide.h"
#include "hold_latch.h"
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
#include "app_mice.h"
#include "app_overlay.h"
#include "app_second.h"   // APP_LINK_CONSOLES_MAX
#include "rotate_widget.h"
#include "session_widget.h"
#include "button_guide_bar.h"
#include "ui_toolkit.h"

struct App;

constexpr size_t UI_KEY_COUNT = 5;   // the interface actions given to the toolkit as keys (app_input.cpp's UI_KEYS)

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
    uint64_t    ui_back_since_ms = 0;      // BACK / SELECT held since (0 = not held)
    bool        ui_back_done = false;      // this hold already closed a window
    uint64_t    escape_since_ms = 0;       // Escape held since, in the UI (0 = not held): held, to the game
    // GAME FOCUS (B8; Andrés, 2026-12-04), the keyboard's only: while it is on
    // (and the game has the keyboard) every key is the game's, no hotkey fires.
    // On by itself when the core asks for a keyboard (its keyboard callback, a
    // keyboard device on a port); its hotkey (Scroll Lock) turns it on and off.
    bool        game_focus = false;
    bool        game_focus_wanted = false;   // the core asked for a keyboard (last frame): a change turns it on / off
    InputWindow input_window = {};   // SETTINGS > INPUT
    BindCapture bind_capture;        // ...its SET / BIND ALL in progress
    MapWindow   map_window = {};     // MAP CONTROLLER
    std::vector<uint32_t> map_offered;   // joysticks offered MAP CONTROLLER this session
    LibretroInputState cursor_input = {};
    // The cursor over a linked console's screens (by console number; 0 and 1
    // unused: the game's are cursor_input's), and the console each port's press
    // began on (0: none): the press is that console's until it lets go.
    LibretroCursorState console_cursor[APP_LINK_CONSOLES_MAX + 1] = {};
    uint32_t            pressed_console[INPUT_PORT_COUNT] = {};
    bool               mouse_grabbed = false;
    bool               mouse_released = false;   // MOUSE GRAB let it go
    bool               mouse_asked = false;      // MOUSE GRAB grabbed it (so a second mouse can join)
    uint64_t           pointer_moved_ms[INPUT_PORT_COUNT] = {};   // when each port's mouse was last used
    MenuMice           menu_mice;                // each mouse's pointer over the menus (app_mice.h)
    uint64_t    last_input_ms = 0;     // the last key, button, stick, mouse or touch
    uint64_t    nobody_since_ms = 0;      // PRESS START TO PLAY first showed then (0: somebody is on a port, or no game)
    bool        someone_joined = false;   // a controller joined a port with START since the start (button_guide_play)
    HoldLatch   forward_latch;            // FAST FORWARD's hotkey: a double tap leaves it on, for this game only
    bool        keyboard_there = false;   // the phone UI: a real keyboard (asked now and then)
    uint64_t    keyboard_asked_ms = 0;    // when it is asked next
    ButtonGuide button_guide;          // who drives the menus, for the line at the bottom (button_guide.h)
    PortsWidget ports_widget;          // the ports' tabs over the game, and DEVICES (the ports hotkey)
    uint64_t    ports_ping_ms = 0;     // when the tabs' pings were last read
    OnscreenPad onscreen_pad;          // the touch gamepad over the game (onscreen_pad.h)
    AppOverlay  overlay;               // the pad's loose buttons and menus (app_overlay.h)
    TouchDevice touch_device;          // its device in the router, and AUTO hiding it (touch_device.h)
    MobileHome  mobile_home;           // the phone UI's HOME and ☰ (app->phone_ui; mobile_home.h)
    RotateWidget rotate_widget;        // ROTATE during play on the phone UI, a few seconds after a turn (rotate_widget.h)
    SessionWidget session_widget;      // who plays while a network session is on (session_widget.h)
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
    // game (app_remap_back_action), back where it was (Andrés, 2026-12-17).
    InputHold        remap_trip_hold;
    bool             remap_trip = false;   // left that way: the way back is open
};

// The controllers, once per loop
bool gamepad_on_a_port(const App* app);
const InputLayout* find_layout_by_name(const InputLayouts* layouts, const char* name);
const InputLayout* auto_layout(const App* app);
// The keys go to the core (one that reads a keyboard): the game has the input
// and the keyboard joined a port, as any device must (Andrés, 2026-12-27: "ni
// dosbox se salta la regla"); or the core asked for the system's on-screen
// keyboard, which only then can be typed on.
bool keyboard_plays(const App* app);
// The running game's file extension, lowercase and with no dot ("sfc"; the file
// inside an archive: "snes.7z#USA/Game.sfc"), or "" (none, or one too long for a layout to list).
constexpr size_t CONTENT_EXTENSION_MAX = 32;
void content_extension(const App* app, char* out, size_t out_size);
void app_update_input(App* app);
// The touch controls shown or hidden by the player, for this game only: SHOW
// stays as it is (Andrés, 2026-12-26). `squares_stay`: from the overlay's own square.
void app_show_touch_controls(App* app, bool shown, bool squares_stay);
void app_input_release_ui_keys(App* app);   // the keys gamepads hold in the toolkit, let go

// Events
void app_handle_events(App* app);

// The HUD cards' action lines say what a finger does (TAP AND HOLD HERE...)
// rather than a button: a touch screen, and no pad or keyboard drives the menus.
bool app_hud_touch(const App* app);

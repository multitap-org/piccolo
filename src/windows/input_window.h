#pragma once

// SETTINGS > INPUT (milestone 3, step 4), one level of tabs:
//
//   GENERAL    the input settings, with the SCOPE selector (GLOBAL / THIS
//              CORE / THIS GAME): SHARE PORT 1, PORTS, ON-SCREEN KEYBOARD,
//              TIMERS last. (HOTKEYS has the hotkey mode the same way, above
//              its bindings.)
//   RETROPAD   the bindings of one controller (MAPPING: the one on port 1
//   INTERFACE  unless another is picked), no scope (they're the
//   HOTKEYS    controller's): GAME / GAMEPAD (or KEY) columns, SET / CLEAR,
//              RESET on changed rows (shown highlighted), BIND ALL asks for
//              each in turn (5 s each skips one, Esc stops).
//   DEVICES    every device: state, NAME, DEADZONE, IGNORE; keyboard players.
//   OVERLAY    what is drawn on the screen to touch: the ON-SCREEN GAMEPAD
//              (SHOW, opacities, VIBRATE, SLIDE GRACE, STYLE, EDIT LAYOUT),
//              with the same SCOPE (Andrés, 2026-12-15).
//
// Nothing about the running game here: a core's own devices are asked for
// in the game (step 5). Binding changes mark the window dirty (piccolo
// saves settings/input.cfg); the settings go to piccolo.cfg.
//
// Split like every window: input_window_update writes what a SET / BIND ALL
// in progress takes (no GUI; the process itself is bind_capture.h's, the
// window keeps the controller and the backup CANCEL goes back to),
// input_window_state fills what the window shows, input_window_draw draws it
// and records what was pressed, and input_window_apply changes the bindings,
// devices and settings (no GUI).

#include <cstdint>
#include <string>
#include <vector>

#include "bind_capture.h"
#include "input_bindings.h"
#include "input_layouts.h"
#include "input_sdl.h"
#include "localization.h"
#include "panel_levels.h"
#include "settings.h"
#include "settings_ui.h"

#include "retro_ui_font.h"

struct RetroUiHost;   // retro_ui_controls.h

// What the window keeps between frames (the drawing may change it).
struct InputWindow
{
    bool         open = false;
    int          tab = 0;                    // 0 GENERAL .. 4 DEVICES (for PAGE LEFT / RIGHT)
    int          open_tab = -1;              // shown on the next draw (-1: as it was)
    uint32_t     mapping = UINT32_MAX;       // the controller mapped in RETROPAD / INTERFACE / HOTKEYS (UINT32_MAX: port 1's)
    bool         mapping_picked = false;     // picked in its list: stays; else it follows port 1 (who joins it)

    // A SET / BIND ALL in progress is the BindCapture handed to the
    // functions (its row is the one being set; its count = a new row (+));
    // its target is this controller.
    uint32_t    capture_controller = 0;
    InputBindingSet capture_backup;          // the controller's bindings as the SET / BIND ALL began (CANCEL)
    InputAction pad_action = InputAction::count;   // the row the floating pad shows (focused or hovered)
    uint32_t    pad_row = 0;

    // DEVICES > MAP...: this joystick. Kept here: piccolo opens MAP CONTROLLER
    // from its input step (with the offers), on the next frame.
    uint32_t     map_request = 0;
    bool dirty = false;                      // bindings or devices changed: save settings/input.cfg
};

// What the window shows from the rest of piccolo, read only. The drawing
// reads the controllers, devices and profiles through `input`, and SDL's
// gamepads (labels, extra buttons, mapping) through `sdl`.
struct InputWindowState
{
    const InputSystem*  input = nullptr;
    const InputSdl*     sdl = nullptr;
    const Localization* strings = nullptr;
    const Settings*     settings = nullptr;  // the rows read it (settings_ui)
    const char*         core_name = "";      // "" = no core running (SCOPE)
    const char*         game_name = "";
    SettingLayer*       scope = nullptr;     // the app's one SCOPE (SettingsScope): the rows edit there, SCOPE picks it
    const InputLayouts* layouts = nullptr;   // the controllers' button names
    uint64_t            now_ms = 0;
    // A SET / BIND ALL in progress: the control being held, and how far.
    bool                holding = false;
    InputSource         held = {};
    float               hold_progress = 0.0f;
    PanelStrip          strip;               // a phone's one panel: its strip (the level under it, the foot)
};

enum class InputWindowPress
{
    none,
    set,                // SET or +: `controller`'s `input_action` takes its next control into `row`
    bind_all,           // BIND ALL: `controller`, from `input_action` to `last`
    reset,              // a row's RESET: `input_action` back to `controller`'s defaults
    clear,              // CLEAR: `row` of `input_action` removed
    defaults,           // DEFAULTS: `input_action` to `last` back to the defaults
    cancel,             // CANCEL: the SET / BIND ALL stops, its changes put back
    hotkey_mode,        // HOTKEY MODE picked: `hotkey_mode`
    deadzone,           // DEADZONE moved: `deadzone`
    ignore,             // IGNORE picked: `device_id`'s `ignore`
    map,                // DEVICES > MAP...: `joystick` (piccolo opens MAP CONTROLLER)
    remove_player,      // a keyboard player's REMOVE: `controller`
    add_player,         // the keyboard's ADD: one more player on `device_id`
    edit_touch_layout,  // SETTINGS > EDIT LAYOUT
};

constexpr uint32_t INPUT_WINDOW_NAME_MAX = 64;
constexpr uint32_t INPUT_WINDOW_LABEL_MAX = 48;

// What the user did this frame (zeroed before drawing).
// GENERAL, INTERFACE, HOTKEYS, DEVICES, OVERLAY: tabs on the desktop, pages elsewhere.
constexpr int INPUT_WINDOW_PAGES = 5;
// A page's (a tab's) name: GENERAL, INTERFACE, HOTKEYS, OVERLAY, DEVICES.
Str input_window_page_label(int tab);
// Its tabs, in order (OVERLAY before DEVICES: Andrés, 2026-12-20).
constexpr int INPUT_TAB_GENERAL   = 0;
constexpr int INPUT_TAB_INTERFACE = 1;
constexpr int INPUT_TAB_HOTKEYS   = 2;
constexpr int INPUT_TAB_OVERLAY   = 3;
constexpr int INPUT_TAB_DEVICES   = 4;

struct InputWindowAction
{
    int32_t          settings_step = 0;      // pages: PAGE LEFT / RIGHT went past INPUT's ends (-1: back, 1: on)
    int32_t          settings_page = -1;     // pages: a SETTINGS page's tab tapped (settings_rail_pages' order)
    PanelLevel       foot = PanelLevel::none;   // a phone's one panel: a tab of the strip's foot (panel_levels.h)
    int32_t          level_tab = -1;         // ... a tab of the level under it: that level, on this page (PanelStripTab::page)
    bool             close_all = false;      // ... its ×: back to the game (or HOME)
    SettingsUiEdit   setting;                // a settings row changed (SETTINGS)
    InputWindowPress press = InputWindowPress::none;
    uint32_t         controller = 0;
    InputAction      input_action = InputAction::pad_b;
    InputAction      last = InputAction::pad_b;
    uint32_t         row = 0;
    InputHotkeyMode  hotkey_mode = InputHotkeyMode::hold;
    float            deadzone = 0.0f;
    uint32_t         device_id = 0;
    InputIgnore      ignore = InputIgnore::automatic;
    uint32_t         joystick = 0;
    // A NAME field left with a new name (may come with a press: the click
    // that left it).
    bool             rename = false;
    uint32_t         rename_controller = 0;
    char             name[INPUT_WINDOW_NAME_MAX] = {};
    // An extra button's own name typed (DEVICES).
    bool             button_label = false;
    uint32_t         label_controller = 0;
    uint16_t         label_button = 0;
    char             label[INPUT_WINDOW_LABEL_MAX] = {};
};

// What app_ui.cpp does itself after input_window_apply.
enum class InputWindowRequest
{
    none,
    edit_touch_layout,   // close INPUT and edit the on-screen pad
};

void input_window_open(InputWindow* window);

// SPLIT: one more player on keyboard `device_id`, with no keys yet (REMAP
// gives them), named after the first ("KEYBOARD 2"). INPUT > DEVICES' SPLIT
// and PORT MANAGER's (which opens no window, Andrés 2026-12-16). Returns the
// new controller, or UINT32_MAX when there's no such device.
uint32_t input_window_split(InputSystem* input, uint32_t device_id);

// Every frame, before the state: runs the SET / BIND ALL in `capture` and
// writes the control it takes. (The app ends a capture whose window closed:
// ui_follow_grabs.)
void input_window_update(InputWindow* window, BindCapture* capture, InputSystem* input, uint64_t now_ms);

void input_window_state(InputWindowState* state, const InputSystem* input, const InputSdl* sdl,
                        const Localization* strings, const Settings* settings, const char* core_name,
                        const char* game_name, const InputLayouts* layouts, uint64_t now_ms);

// Draws the window while open. `host`: on a phone, the one panel's place
// for the page (as SETTINGS' pages, settings_window_draw); nullptr or off: a
// window of its own.
void input_window_draw(InputWindow* window, const BindCapture* capture, const InputWindowState* state,
                       RetroUiFont* pixel_font, int32_t scale, RetroUiHost* host, InputWindowAction* action);

// The settings row's edit, and the press: bindings, devices, players, a SET
// / BIND ALL started or cancelled. DEVICES > MAP... sets window->map_request.
InputWindowRequest input_window_apply(InputWindow* window, BindCapture* capture, const InputWindowAction* action,
                                      InputSystem* input, Settings* settings, uint64_t now_ms);

// A gamepad's layout (its appearance, as kept in its profile), or nullptr
// when it has none (never mapped, declined, or a layout that's gone).
const InputLayout* input_window_layout(const InputSystem* input, const InputLayouts* layouts, const InputDevice* device);

// --- What the web page's rows (web_input.h) share with the window ---

// An action's name; `out` is used when it needs the hold's ring before it.
const char* input_window_action_title(const Localization* strings, uint32_t index, char* out, size_t out_size);
// "XBOX PAD 2 (NOT CONNECTED)".
void input_window_controller_title(const InputWindowState* state, uint32_t controller, char* out, size_t out_size);
// MAPPING's controller: the one picked, else port 1's, else the keyboard.
uint32_t input_window_mapped_controller(InputWindow* window, const InputSystem* input);
// The same sources of one action, in any order.
bool input_window_same_sources(const InputSource* a, const InputSource* b);
constexpr uint32_t INPUT_WINDOW_EXTRA_BUTTONS = 11;
struct InputWindowExtraButton
{
    uint16_t button = 0;
    char     own[48] = {};                        // its own name
    char     given[INPUT_WINDOW_LABEL_MAX] = {};  // the user's ("": none)
};
// EXTRA BUTTONS' row `e` of a controller. False: it has no such button.
bool input_window_extra_button(const InputWindowState* state, uint32_t controller, uint32_t e, InputWindowExtraButton* out);

// A source as the user sees it on that device: "RETURN", "A", "✕",
// "D-PAD UP", "LEFT STICK RIGHT", "ZL"... A button the controller's profile
// gave a name to has that name; the rest are named by its layout, without
// one by SDL's labels (button_names.h). `profile` may be nullptr.
void input_window_source_label(const InputSdl* sdl, const InputDevice* device, const InputLayout* layout,
                               const InputProfile* profile, InputSource source, char* out, size_t out_size);

// A gamepad with no layout whose faces SDL doesn't name: its hints use the
// RetroPad's letters, and the button guide says "(RetroPad layout)".
bool input_window_retropad_names(const InputSystem* input, const InputSdl* sdl, const InputLayouts* layouts,
                                 uint32_t controller);

// The first control bound to `action` on that controller, named as above
// ("" and false when nothing is bound; a pad with no layout: RetroPad letters).
// An action's name ("FAST FORWARD").
const char* input_window_action_name(const Localization* strings, InputAction action);

bool input_window_action_label(const InputSystem* input, const InputSdl* sdl, const InputLayouts* layouts,
                               uint32_t controller, InputAction action, char* out, size_t out_size);

// The hotkey modes as the HOTKEY MODE lists show them (INPUT's HOTKEYS and
// MAP CONTROLLER's step 3): `m` below INPUT_WINDOW_HOTKEY_MODE_COUNT is the
// m-th row, and the mode's label is that row's text.
constexpr uint32_t INPUT_WINDOW_HOTKEY_MODE_COUNT = 3;
InputHotkeyMode input_window_hotkey_mode_at(uint32_t m);
const char* input_window_hotkey_mode_label(const Localization* strings, InputHotkeyMode mode);

// A binding's sources in `width`: all of them ("D-PAD UP, LEFT STICK UP"),
// or when they don't fit the first and how many more ("D-PAD UP +1") with
// all of them in the tooltip; one alone that doesn't fit is cut short with
// "…" (all of it in the tooltip); NONE when there's none.
void input_window_draw_sources(const InputSdl* sdl, const InputDevice* device, const InputLayout* layout,
                               const InputProfile* profile, const InputSource* sources, float width, const Localization* strings);

// The RetroPad face button (0 none, 1 A east, 2 B south, 3 X north, 4 Y
// west) a controller's first input for `action` is: the button guide's colors.
uint32_t input_window_action_face(const InputSystem* input, uint32_t controller, InputAction action);

// Waiting for a binding: PRESS A BUTTON (4) / PRESS A KEY (4).
void input_window_draw_waiting(bool keyboard, uint64_t seconds_left, float hold_progress, const Localization* strings);

// The defaults a controller goes back to with RESET / DEFAULTS: the
// keyboard's or a gamepad's, none for the keyboard's extra players.
void input_window_controller_defaults(const InputSystem* input, uint32_t controller, InputBindingSet* set);

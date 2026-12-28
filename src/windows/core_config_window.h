#pragma once

// The running core's settings, without a window of their own: what the QUICK
// MENU's CORE SETTINGS, CONTROLS and PICTURE show and record
// (CoreConfigWindowState and CoreConfigWindowAction), and the mapping of one
// port's controller that the remapper edits (CoreConfigWindow: EDIT MAPPING and
// the combo and macro creators, remapper_widget.h). The window it was, CORE
// SETTINGS with its three tabs, went away with the desktop's GAME menu (Andrés,
// 2026-12-27).
//
// Split like every window: core_config_window_update runs the SET and the
// macro recording in progress (bind_capture.h, macro_recorder.h: the mapping
// keeps the target and what is written), core_config_window_state fills what
// is shown, the widgets draw it and record what was pressed, and
// core_config_window_apply changes the mapping, the combos and macros and the
// core device (no GUI in any of them).

#include <cstdint>
#include <string>
#include <vector>

#include "bind_capture.h"
#include "core_options_ui.h"
#include "core_session.h"
#include "input_bindings.h"
#include "input_layouts.h"
#include "input_sdl.h"
#include "localization.h"
#include "macro_recorder.h"
#include "settings.h"
#include "settings_ui.h"

// The mapping being edited, between frames (the drawing may change it): one
// port's controller for the running core and that port's device, the core's or
// THIS GAME's when the game has its own (SCOPE). Changes mark input_dirty
// (piccolo saves input.cfg).
struct CoreConfigWindow
{
    bool          remap = false;        // one is being edited
    uint32_t      remap_port = 0;
    uint32_t      remap_controller = 0;
    // The SET in progress is the BindCapture handed to the functions (its row is
    // the one being set; its count = a new row (+)).
    std::string   capture_combo;        // SET on a combo's row: its id ("" = on the capture's action)
    bool          capture_turbo = false;   // SET on TURBO's dedicated row: the control taken is the action's turbo input
    InputAction   pad_action = InputAction::count;   // the row the drawn pad shows when not capturing (focused or hovered)
    std::string   pad_combo;            // ...or this combo's row (its id)
    uint32_t      pad_row = 0;          // which of its sources
    // COMBOS: making or changing one, in a modal (the core's, any game of it can bind it).
    bool          combo_editing = false;
    std::string   combo_edit_id;        // "" = a new one
    char          combo_edit_name[64] = {};
    uint16_t      combo_edit_buttons = 0;
    // MACROS: the same, in their own modal (its recorder is the MacroRecorder handed to the functions).
    bool          macro_editing = false;
    std::string   macro_edit_id;        // "" = a new one
    char          macro_edit_name[64] = {};
    std::vector<InputMacroStep> macro_edit_steps;
    bool          macro_edit_repeat = false;
    int32_t       macro_edit_selected = -1;   // the step whose buttons are shown (-1 none)
    int32_t       macro_change_steps = 3;     // CHANGE STEPS TO
    int32_t       macro_change_pauses = 3;    // CHANGE PAUSES TO
    bool          input_dirty = false;
};

// What the window shows from the rest of piccolo, read only. The drawing
// reads the controllers, ports, devices, remaps, combos and macros through
// `input`, the core's ports and descriptors through `host`, SDL's gamepads
// through `sdl` and the shader rows through `settings`.
struct CoreConfigWindowState
{
    const Localization*  strings = nullptr;
    const char*          core_name = "";         // the title line and SHADER's scope names
    const char*          game_name = "";
    uint64_t             now_ms = 0;
    bool                 shaders_available = false;   // librashader was found
    CoreOptionsUiState   options;                // OPTIONS (core_options_ui.h)
    const InputSystem*   input = nullptr;        // CONTROLS: who plays on which port (nullptr: no CONTROLS)
    const LibretroHost*  host = nullptr;         // CONTROLS: the core's devices per port, and the one plugged in
    const Settings*      settings = nullptr;     // SHADER's rows (nullptr: no SHADER)
    SettingLayer*        scope = nullptr;        // the app's one SCOPE (SettingsScope): SHADER's rows edit
                                                 // there, its SCOPE row picks it (the QUICK MENU's PICTURE too)
    const InputSdl*      sdl = nullptr;          // CONTROLS: button names
    const InputLayouts*  layouts = nullptr;      // CONTROLS: the controllers' button names
    bool                 game_loaded = false;    // a core with a game: CORE DEVICE, REMAP
    uint32_t             ports = INPUT_PORT_COUNT;   // the ports shown (SETTINGS > INPUT > PORTS)
    // A SET / BIND ALL in progress: the control being held, and how far.
    bool                 holding = false;
    InputSource          held = {};
    float                hold_progress = 0.0f;
    // The remap view (when it's up and its controller and port exist): what
    // plays now, the game's own remap if any, the controller and its names.
    bool                    remap_valid = false;
    InputBindingSet         remap_effective;
    const InputCoreProfile* remap_active = nullptr;   // the remap in use (its combos' bindings)
    const InputCoreProfile* remap_game = nullptr;     // THIS GAME's own remap, or nullptr (SCOPE)
    const InputDevice*      remap_pad = nullptr;
    const InputLayout*      remap_layout = nullptr;
    const InputProfile*     remap_profile = nullptr;
};

enum class CoreConfigPress
{
    none,
    port_device,          // CORE DEVICE picked: `port`'s core device is `device`
    set,                  // SET or +: `input_action`'s `row` takes the next control
    clear,                // CLEAR: `row` of `input_action` removed
    reset_row,            // RESET on a row: `input_action` back to the controller's own binding
    turbo_set,            // TURBO's dedicated row: SET (the next control is `input_action`'s turbo input)
    turbo_clear,          // ...CLEAR (no turbo input)
    turbo_frequency,      // ...its frequency is `percent` (1 .. 3)
    combo_set,            // SET or + on combo / macro `combo`'s `row`
    combo_clear,          // CLEAR on combo / macro `combo`'s `row`
    combo_save,           // the combo editor's SAVE (what it edits is in the window)
    combo_delete,         // the combo editor's DELETE
    macro_save,           // the macro editor's SAVE
    macro_delete,         // the macro editor's DELETE
    macro_record,         // RECORD: get ready, then record
    macro_stop,           // STOP: a recording ends (getting ready: cancelled)
};

// What the user did this frame (zeroed before drawing).
struct CoreConfigWindowAction
{
    CoreOptionsUiAction options;             // OPTIONS: piccolo applies it (core_options_ui_apply)
    SettingsUiEdit      setting;             // SHADER: a settings row changed
    bool                choose_shader = false;   // SHADER's CHOOSE
    CoreConfigPress     press = CoreConfigPress::none;
    uint32_t            port = 0;
    unsigned            device = 0;
    InputAction         input_action = InputAction::pad_b;
    uint32_t            row = 0;
    uint8_t             percent = 0;
    std::string         combo;               // the combo's or macro's id
};

// Every frame, before the state: a mapping whose controller or core is gone
// closes, and a SET or a macro recording in progress runs.
void core_config_window_update(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                               InputSystem* input, const LibretroHost* host, uint64_t now_ms);

// `config`: nullptr without a mapping being edited (the QUICK MENU).
void core_config_window_state(CoreConfigWindowState* state, const CoreConfigWindow* config,
                              const Localization* strings, const CoreOptionsUiState* options, const InputSystem* input,
                              const LibretroHost* host, const Settings* settings, const InputSdl* sdl,
                              const InputLayouts* layouts, const char* core_name, const char* game_name,
                              bool shaders_available, uint64_t now_ms);

// The core device on a port: told to the core, and kept for it (CONTROLS,
// another device's port_device). The device is one the core offers there.
void core_config_set_port_device(LibretroHost* host, Settings* settings, uint32_t port, uint32_t device);

// The press: the mapping, combos and macros, a SET started, a recording started
// or stopped, the port's core device. Also drops a macro recording nobody looks
// at any more: call every frame. Changes to the input mark input_dirty.
void core_config_window_apply(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                              const CoreConfigWindowAction* action, InputSystem* input, LibretroHost* host,
                              Settings* settings, uint64_t now_ms);

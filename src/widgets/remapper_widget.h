#pragma once

// The remapper widget, drawn (its flow: input/remapper.h; mockup v4, approved
// by Andrés 2026-12-04). A modal over the game, on every platform; its
// heading names the page, the port, the controller and the core's device:
//
//   +- REMAP - PORT 1 - SHIELD CONTROLLER -> SNES JOYPAD --------------+
//   | [ the controller ]     SCOPE        [ CORE v ]                    |
//   |  MAPPING: SHIELD       CORE DEVICE  [ SNES JOYPAD v ]             |
//   | [ the core's pad ]     [ REMAP ALL                ]               |
//   |  TO: SNES JOYPAD       [ PRESETS                  ]               |
//   |                        [ EDIT MAPPING             ]               |
//   |                        [ COMBO CREATOR            ]               |
//   |                        [ MACRO CREATOR            ]               |
//   |                        EVERY BUTTON OF THE SNES JOYPAD, ONE AT ... |
//   +--------------------------------------------------------------------+
//
//   MENU     the two pads at the left (where there's room), SCOPE and CORE
//            DEVICE, the five buttons and what the focused one does. The
//            hints (A OK, B BACK, B CLOSE with the hold ring, X RESTART) are the button guide's; with the mouse or touch a
//            CLOSE button.
//   WIZARD   INTRO (STARTING IN 3, its ring) and the steps: the core's pad
//            lit, the answers so far at its right (they follow the step),
//            the dots, HOLD THE BUTTON YOU WANT FOR <button> with the hold
//            ring; a notice when the pad being remapped drives the menus. No
//            buttons on a step (touch too); INTRO's START NOW and BACK for
//            the mouse and touch.
//   PRESETS  a card per preset that fits the core's device: its name, a line
//            about it, APPLY (IN USE when it's what plays now); the whole card
//            is the button. At the left the two pads light what the focused
//            one reads and what it moves.
//   EDIT     EDIT MAPPING: the controller (top) and the core's pad under it
//            at the left where there's room, tabs MAPPING / TURBO / COMBOS /
//            MACROS (PAGE LEFT / RIGHT) with CONTROLS' rows: standard
//            navigation, real buttons. Narrow (a phone upright, Andrés
//            2026-12-21): the four sections one under the other, each card
//            its name and inputs then its buttons on a second line, the help
//            in its own space at the panel's bottom; on a phone a first tap
//            picks a card, the second acts.
//   COMBO, MACRO  the creators: CONTROLS' combo and macro editors as a page.
//
// Split like every widget: the app fills the state (names need SDL, the
// rows need CONTROLS' state), remapper_widget_draw draws it and records what
// was pressed, the app applies it (remapper.h, core_config_window_apply).

#include <cstdint>
#include <vector>

#include "core_config_window.h"
#include "input_layouts.h"
#include "libretro_input.h"
#include "localization.h"
#include "pad_pictures.h"
#include "remap_presets.h"
#include "remapper.h"

#include "retro_ui_font.h"

constexpr uint32_t REMAPPER_NAME_MAX = 48;
constexpr uint32_t REMAPPER_ROWS_MAX = 32;   // the wizard's answers (BIND ALL's controls: at most 24)

// Who drives the menus now (the button guide's driver), for what a page offers.
enum class RemapperDriver
{
    pointer,    // the mouse or a finger (or nothing yet): buttons
    remapped,   // the pad being remapped: a step shows the notice, the guide only the count
    keys,       // the keyboard or another pad: its keys in the guide
};

// A preset that fits the core's device, in piccolo's language.
struct RemapperPresetRow
{
    const RemapPreset* preset = nullptr;
    const char*        name = "";
    const char*        help = "";
    bool               in_use = false;
};

struct RemapperWidgetState
{
    const Localization* strings = nullptr;
    RemapperDriver      driver = RemapperDriver::pointer;
    bool                touch = false;   // the phone UI: a first tap picks a card, the second acts (EDIT MAPPING)
    char                controller[REMAPPER_NAME_MAX] = {};   // the controller in the hands
    bool                other_controllers = false;            // CONTROLLER can change (another one is connected)
    char                picture_name[REMAPPER_NAME_MAX] = {}; // the pad table's name for the drawing (layouts/pad_pictures.cfg; "" none)
    char                device[REMAPPER_NAME_MAX] = {};       // the core's device on the port (SNES JOYPAD)
    const InputLayout*  physical = nullptr;                   // the controller's drawing (nullptr: every part)
    bool                physical_pad = false;                 // a gamepad: its drawing shows
    PadPictureKind      picture_kind = PadPictureKind::pad;   // what the core's device is drawn as (a mouse has no layout)
    const InputLayout*  emulated = nullptr;                   // the core's pad, or the console it is drawn as (pad_pictures.h; nullptr: the RetroPad)
    // MENU
    bool                has_game = false;                     // GAME scope possible
    bool                game_scope = false;
    bool                core_remap = false;    // the core's remap differs from the defaults (its C box lit)
    bool                game_remap = false;    // this game has its own remap (its G box lit)
    const LibretroPortControllers* devices = nullptr;         // CORE DEVICE's list (nullptr / none: its name only)
    unsigned            device_id = 0;
    std::vector<RemapperPresetRow> presets;                   // PRESETS' (none: its button is greyed)
    // WIZARD
    InputMapControl     lit = InputMapControl::count;         // the step's RetroPad button on the core's pad
    bool                minus = false;
    uint32_t            row_count = 0;
    char                row_label[REMAPPER_ROWS_MAX][REMAPPER_NAME_MAX] = {};
    char                row_value[REMAPPER_ROWS_MAX][REMAPPER_NAME_MAX] = {};   // "": not reached; the button; UNCHANGED; DEFAULT
    uint64_t            seconds_left = 0;
    float               intro_progress = 0.0f;
    float               bind_progress = 0.0f;
    // EDIT, COMBO, MACRO: CONTROLS' state of the remapper's instance (nullptr: not on those pages)
    const CoreConfigWindowState* config_state = nullptr;
    // The driving controller's names (the menu's description of a hold, INTRO's).
    char                accept[REMAPPER_NAME_MAX] = {};
    char                back[REMAPPER_NAME_MAX] = {};
    char                tab_left[REMAPPER_NAME_MAX] = {};    // PAGE LEFT / RIGHT's (EDIT MAPPING's tabs: LB / RB, a key)
    char                tab_right[REMAPPER_NAME_MAX] = {};
};

struct RemapperWidgetAction
{
    RemapperItem     chosen = RemapperItem::count;   // a menu button
    bool             set_scope = false;
    bool             scope_game = false;
    int32_t          controller_step = 0;               // CONTROLLER: the next (1) or previous (-1) one
    bool             set_device = false;
    unsigned         device = 0;
    const RemapPreset* preset = nullptr;             // PRESETS: this one applied
    RemapWizardPress wizard = RemapWizardPress::none;   // INTRO's START NOW / BACK (mouse, touch)
    bool             close = false;                     // CLOSE (mouse, touch)
    bool             back = false;                      // BACK: up a page, as the pad's CANCEL (mouse, touch)
    bool             test = false;                      // TEST: to the game to try it (mouse, touch; a pad's REMAP held)
    CoreConfigWindowAction config;                      // EDIT MAPPING's and the creators' (core_config_window_apply)
};

// The remapper's own CONTROLS instance, its SET and its recorder (EDIT MAPPING, the creators draw on them).
struct RemapperWidgetParts
{
    CoreConfigWindow*    config = nullptr;
    const BindCapture*   capture = nullptr;
    const MacroRecorder* recorder = nullptr;
};

void remapper_widget_draw(Remapper* remapper, const RemapperWidgetParts* parts, const RemapperWidgetState* state,
                          RetroUiFont* pixel_font, int32_t scale, RemapperWidgetAction* action);

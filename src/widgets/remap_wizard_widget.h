#pragma once

// The remapper's wizard, drawn (its logic: input/remap_wizard.h). A modal in
// the middle of the screen, on every platform, over the paused game:
//
//   +- REMAP CONTROLLER -----------------------------+
//   | SN30 PRO  -  PORT 1                            |
//   | [ the emulated pad,  ]  > B      START         |
//   | [ the button lit     ]    Y      UNCHANGED     |
//   |                           SELECT -             |
//   | # # o . . . . . . . . .   (done, now, to do)    |
//   | HOLD THE BUTTON YOU WANT FOR JUMP  (4) (ring)  |
//   | BACK   SKIP   DEFAULT   CLOSE                  |
//   +------------------------------------------------+
//
// The drawing is the emulated controller's (pad_pictures.h), the step's
// RetroPad button lit. The buttons at the bottom are for the mouse and touch
// (the controller being
// remapped is listened to). Split like every widget: the app fills the state
// (names need SDL), remap_wizard_widget_draw draws it and records the press.

#include <cstdint>

#include "input_layouts.h"
#include "localization.h"
#include "remap_wizard.h"

#include "retro_ui_font.h"

constexpr uint32_t REMAP_WIZARD_NAME_MAX = 48;
constexpr uint32_t REMAP_WIZARD_ROWS_MAX = 32;   // the answers' list (BIND ALL's controls: at most 24)

// Who drives the menus now (the button guide's driver), for what the page offers.
enum class RemapWizardDriver
{
    pointer,    // the mouse or a finger (or nothing yet): the buttons
    remapped,   // the pad being remapped: only the rules (its presses are answers)
    keys,       // the keyboard or another pad: its keys for SKIP, DEFAULT, BACK, CLOSE
};

struct RemapWizardWidgetState
{
    const Localization* strings = nullptr;
    const InputLayout*  layout = nullptr;       // the emulated controller's drawing (pad_pictures.h; nullptr: the RetroPad, every part)
    bool                gamepad = false;        // the drawing shows
    char                controller[REMAP_WIZARD_NAME_MAX] = {};
    InputMapControl     lit = InputMapControl::count;   // the step's RetroPad button on the drawing
    bool                minus = false;
    RemapWizardDriver   driver = RemapWizardDriver::pointer;
    // The driving controller's UI buttons, named.
    char                accept[REMAP_WIZARD_NAME_MAX] = {};
    char                back[REMAP_WIZARD_NAME_MAX] = {};
    char                alternate[REMAP_WIZARD_NAME_MAX] = {};
    char                reset[REMAP_WIZARD_NAME_MAX] = {};
    // The answers so far, a row per step: the core's name for the button, and
    // what it has ("": not reached; the button taken; UNCHANGED; DEFAULT).
    uint32_t            row_count = 0;
    char                row_label[REMAP_WIZARD_ROWS_MAX][REMAP_WIZARD_NAME_MAX] = {};
    char                row_value[REMAP_WIZARD_ROWS_MAX][REMAP_WIZARD_NAME_MAX] = {};
    bool                game_scope = false;     // the remap is the game's own (SCOPE: THIS GAME)
    uint64_t            seconds_left = 0;       // to the step moving on by itself
    float               bind_progress = 0.0f;   // the control held for the step: how far to taken (its ring)
    float               close_progress = 0.0f;  // CANCEL held: how far
};

// The press the widget's own buttons made this frame.
struct RemapWizardWidgetAction
{
    RemapWizardPress press = RemapWizardPress::none;
};

void remap_wizard_widget_draw(const RemapWizard* wizard, const RemapWizardWidgetState* state, RetroUiFont* pixel_font,
                              int32_t scale, RemapWizardWidgetAction* action);

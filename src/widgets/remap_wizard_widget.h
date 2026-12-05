#pragma once

// The remapper's wizard, drawn (its logic: input/remap_wizard.h). A modal in
// the middle of the screen, on every platform, over the paused game:
//
//   +- REMAP CONTROLLER ----------------------------------+
//   | SNES JOYPAD  -  PORT 1  -  SN30 PRO                  |
//   | BUTTON 3 OF 12: B                                    |
//   |            [ the controller, its button lit ]        |
//   | HOLD THE BUTTON YOU WANT FOR B  (ring)               |
//   | NOW: B                                               |
//   | SKIPPING IN 4 (THE BUTTON STAYS AS IT IS)            |
//   | [B] BACK   [Y] SKIP   [X] DEFAULT   CLOSE            |
//   +------------------------------------------------------+
//
// INTRO first (what will happen, starts by itself), DONE last. The heading
// names the core's device on the port (as CONTROLS' CORE DEVICE does); the
// drawing lights what the button has now. The bottom buttons say the
// controller's UI button that does each (a tap of it on a step; the mouse
// and touch press them too). Split like every widget: the app fills the
// state (names need SDL), remap_wizard_widget_draw draws it and records the
// press.

#include <cstdint>

#include "input_layouts.h"
#include "localization.h"
#include "remap_wizard.h"

#include "retro_ui_font.h"

constexpr uint32_t REMAP_WIZARD_NAME_MAX = 48;

struct RemapWizardWidgetState
{
    const Localization* strings = nullptr;
    const InputLayout*  layout = nullptr;       // the controller's drawing (nullptr: every part)
    bool                gamepad = false;        // a gamepad: the drawing shows
    char                controller[REMAP_WIZARD_NAME_MAX] = {};
    char                device[REMAP_WIZARD_NAME_MAX] = {};   // the core's device on the port (SNES JOYPAD), as CONTROLS names it
    char                now[REMAP_WIZARD_NAME_MAX] = {};   // what the step's button has now ("": nothing)
    InputMapControl     lit = InputMapControl::count;
    bool                minus = false;
    // The controller's own UI buttons, named.
    char                accept[REMAP_WIZARD_NAME_MAX] = {};
    char                back[REMAP_WIZARD_NAME_MAX] = {};
    char                alternate[REMAP_WIZARD_NAME_MAX] = {};
    char                reset[REMAP_WIZARD_NAME_MAX] = {};
    bool                game_scope = false;     // the remap is the game's own (SCOPE: THIS GAME)
    uint64_t            seconds_left = 0;       // INTRO's start, a step's skip
    uint64_t            timeout_s = 0;          // INPUT TIMEOUT, whole seconds (INTRO says it)
    float               bind_progress = 0.0f;   // the control held for the step: how far to taken
    float               close_progress = 0.0f;  // CANCEL held: how far
};

// The press the widget's own buttons made this frame.
struct RemapWizardWidgetAction
{
    RemapWizardPress press = RemapWizardPress::none;
};

void remap_wizard_widget_draw(const RemapWizard* wizard, const RemapWizardWidgetState* state, RetroUiFont* pixel_font,
                              int32_t scale, RemapWizardWidgetAction* action);

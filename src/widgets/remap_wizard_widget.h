#pragma once

// The remapper's wizard, drawn (its logic: input/remap_wizard.h). A modal in
// the middle of the screen, on every platform, over the paused game:
//
//   +- REMAP CONTROLLER -----------------------------+
//   | SN30 PRO  ·  PORT 1                            |
//   | BUTTON 3 OF 12: JUMP                           |
//   |            [ the controller, its button lit ]  |
//   | PRESS THE BUTTON YOU WANT FOR JUMP  (4)        |
//   | NOW: B                                         |
//   | [B] BACK  [Y] SKIP  [X] DEFAULT  [B] CLOSE (HOLD)
//   | BACK   SKIP   DEFAULT   CLOSE                  |
//   +------------------------------------------------+
//
// The drawing lights what the button has now. The help line names the
// controller's own UI buttons (its labels, or the RetroPad's letters); the
// buttons at the bottom are for the mouse and touch (the controller being
// remapped is listened to). Split like every widget: the app fills the state
// (names need SDL), remap_wizard_widget_draw draws it and records the press.

#include <cstdint>

#include "input_layouts.h"
#include "localization.h"
#include "remap_wizard.h"

#include "retro_ui_font.h"

constexpr uint32_t REMAP_WIZARD_NAME_MAX = 48;

struct RemapWizardWidgetState
{
    const Localization* strings = nullptr;
    const InputLayout*  layout = nullptr;       // the emulated controller's drawing (pad_pictures.h; nullptr: the RetroPad, every part)
    bool                gamepad = false;        // the drawing shows
    char                controller[REMAP_WIZARD_NAME_MAX] = {};
    char                now[REMAP_WIZARD_NAME_MAX] = {};   // what the step's button has now ("": nothing)
    InputMapControl     lit = InputMapControl::count;   // the step's RetroPad button on the drawing
    bool                minus = false;
    // The controller's own UI buttons, named.
    char                accept[REMAP_WIZARD_NAME_MAX] = {};
    char                back[REMAP_WIZARD_NAME_MAX] = {};
    char                alternate[REMAP_WIZARD_NAME_MAX] = {};
    char                reset[REMAP_WIZARD_NAME_MAX] = {};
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

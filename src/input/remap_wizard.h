#pragma once

// The remapper's wizard with no GUI (Andrés, 2026-12-02, design-notes "Desktop
// keeps windows"): one controller's remap for the running core, on one port,
// a RetroPad button at a time. The widget (remap_wizard_widget.h) draws it;
// everything decided is here:
//
//   - It goes through the controls BIND ALL goes through (the port's buttons
//     and stick directions, by the game's names), one step each. A step
//     listens to the controller at once (after BIND ALL's cool-off): a pad's
//     control held HOLD TO BIND (a ring fills) or a key, alone, becomes the
//     button's, and the next step starts. The SET rule: while it listens
//     every pad button is the binding's, so only Escape and Android's BACK
//     (both close the wizard) stop it. Nothing taken in INPUT TIMEOUT: the
//     step moves on by itself (the button stays as it was; Andrés,
//     2026-12-04: it must never stay at NOTHING WAS PRESSED), so when the
//     remapped pad is also the one driving the menus, every button is
//     walked through.
//   - The other controllers (the keyboard, another pad) give the four UI
//     actions on a step too: ALTERNATE skips, RESET puts the default back,
//     CANCEL tapped goes back, held it closes; the widget's buttons (mouse,
//     touch) the same. On DONE any controller's: ACCEPT keeps.
//   - After the last step, DONE: ACCEPT keeps the remap, CANCEL tapped goes
//     back to the last step, held closes.
//   - It writes the remap CORE CONFIGURATION > CONTROLS edits, in the scope
//     chosen there (the game's own when it has one, else the core's), as it
//     goes (the game plays with it); closing before DONE puts the remap back
//     as it was.
//   - The buttons a step answers are this controller's own UI actions (as the
//     ports board reads them), not port 1's: whoever plays on port 3 can remap
//     there. The mouse and touch press the widget's buttons.

#include <cstdint>
#include <string>
#include <vector>

#include "bind_capture.h"
#include "input_bindings.h"
#include "input_hold.h"

enum class RemapWizardStage
{
    closed,
    step,   // a button: listening (after the cool-off); moves on by itself after INPUT TIMEOUT
    done,   // after the last one: keep it?
};

// What each step ended as (what DONE lists).
enum class RemapWizardAnswer : uint8_t
{
    none,      // not reached yet
    bound,     // a control was pressed for it
    skipped,   // UNCHANGED: ALTERNATE, or nothing taken in time (as it was)
    reset,     // RESET: its default
};

struct RemapWizard
{
    RemapWizardStage stage = RemapWizardStage::closed;
    uint32_t controller = 0;
    uint32_t port = 0;
    std::vector<InputAction>       actions;   // the steps, in order
    std::vector<std::string>       labels;    // the game's name for each
    std::vector<RemapWizardAnswer> answers;
    uint32_t at = 0;                          // the step shown
    uint64_t step_ms = 0;                     // when the step started
    bool     wait_release = true;             // the controller's UI buttons count once all are let go
    BindCapture capture;
    InputTapHold cancel;                      // CANCEL: a tap goes back, held it closes
    uint8_t  held = 0;                        // the controller's ACCEPT / ALTERNATE / RESET last frame
    InputCoreProfile backup;                  // the remap as it opened (closing puts it back)
    bool     kept = false;                    // DONE's ACCEPT: the app saves input.cfg (it clears this)
};

// The presses the widget records (mouse, touch); the controller's own
// buttons do the same (remap_wizard_update).
enum class RemapWizardPress
{
    none,
    back,     // CANCEL tapped: one step back
    skip,     // ALTERNATE
    reset,    // RESET: its default
    keep,     // DONE
    close,    // CANCEL held, Escape: nothing kept
};

// Opens on the first step. False (nothing opens): no steps, or no such
// controller or port.
bool remap_wizard_open(RemapWizard* wizard, InputSystem* input, uint32_t controller, uint32_t port,
                       const std::vector<InputAction>& actions, const std::vector<std::string>& labels, uint64_t now_ms);

bool remap_wizard_open_now(const RemapWizard* wizard);

// Listening now (an input grab: Escape and BACK cancel it, and close the wizard).
bool remap_wizard_listening(const RemapWizard* wizard);

// Closes, the remap put back as it opened (any way out but DONE).
void remap_wizard_close(RemapWizard* wizard, InputSystem* input);

// Every frame after input_update: the listening, the time-out, and the
// controller's own UI actions. `close_ms`: how long CANCEL is held to close
// (piccolo's hold to close a window).
void remap_wizard_update(RemapWizard* wizard, InputSystem* input, uint64_t now_ms, uint64_t close_ms);

// A press (the widget's buttons, or the controller's through update).
void remap_wizard_press(RemapWizard* wizard, InputSystem* input, RemapWizardPress press, uint64_t now_ms);

// How far the control held for the step is from being taken (0..1; 0: none held): its ring.
float remap_wizard_bind_progress(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);

// The step's countdown to moving on by itself: whole seconds left (0: not listening).
uint64_t remap_wizard_seconds_left(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);


// A step's dot under the drawing (the progress): before the one shown, the
// one shown, after it. On DONE every step is done.
enum class RemapWizardDot
{
    done,
    current,
    to_do,
};
RemapWizardDot remap_wizard_dot(const RemapWizard* wizard, uint32_t step);

// How far CANCEL's hold is (0..1; 0: not held).
float remap_wizard_close_progress(const RemapWizard* wizard, uint64_t now_ms, uint64_t close_ms);

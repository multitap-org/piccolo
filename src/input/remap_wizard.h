#pragma once

// REMAP ALL, the remapper widget's wizard, with no GUI (mockup v4, Andrés
// 2026-12-04; the widget: remapper.h, drawn by remap_wizard_widget.h): one
// controller's remap for the running core on one port and the core's device
// there, a button at a time:
//
//   - INTRO first (not after RESTART): what happens; it starts by itself
//     after INPUT TIMEOUT, or on ACCEPT; CANCEL tapped goes back to the
//     menu (`left`).
//   - Then a step per control BIND ALL goes through (the game's descriptors
//     for that port, by its names; the whole RetroPad only when there are
//     none). A step listens after BIND ALL's cool-off: a pad's control held
//     HOLD TO BIND (a ring fills) or a key, alone, becomes the button's.
//     Nothing taken in INPUT TIMEOUT: it moves on, UNCHANGED, so it never
//     stops; when the remapped pad also drives the menus every step runs,
//     start to end. The SET rule: while it listens only Escape and Android's
//     BACK (both close the widget) stop it.
//   - The other controllers (the keyboard, another pad) give the UI actions
//     on a step: ALTERNATE skips (UNCHANGED), RESET puts the default back,
//     CANCEL tapped goes back a step (from the first, INTRO), held it closes
//     the widget (`close_all`). The remapped pad's buttons are answers.
//   - After the last step it's over (`finished`): no summary, the widget's
//     menu again.
//   - It writes as it goes (remap_edit.h: the remap CONTROLS edits, for that
//     core, device and controller, in the scope chosen), so what was done
//     stays however it ends (`changed`: input.cfg to save).

#include <cstdint>
#include <string>
#include <vector>

#include "bind_capture.h"
#include "input_bindings.h"
#include "input_hold.h"

enum class RemapWizardStage
{
    closed,
    intro,   // what happens; starts by itself
    step,    // a button: listening (after the cool-off); moves on by itself after INPUT TIMEOUT
};

// What each step ended as (the answers' list).
enum class RemapWizardAnswer : uint8_t
{
    none,      // not reached yet
    bound,     // a control was taken for it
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
    uint64_t page_ms = 0;                     // when INTRO or the step started
    bool     wait_release = true;             // the UI buttons count once all are let go
    BindCapture capture;
    InputTapHold cancel;                      // the other controllers' CANCEL (and INTRO's): tapped back, held closes
    uint8_t  held = 0;                        // their ACCEPT / ALTERNATE / RESET last frame
    bool     finished = false;                // the last step is done (the menu again)
    bool     left = false;                    // CANCEL on INTRO: the menu again
    bool     close_all = false;               // CANCEL held: the widget closes
    bool     changed = false;                 // something was written (save input.cfg)
};

// The presses: the controllers' UI actions (remap_wizard_update), the
// widget's (mouse, touch: INTRO's START NOW / BACK).
enum class RemapWizardPress
{
    none,
    start,    // INTRO: at once
    back,     // CANCEL tapped: INTRO leaves, a step goes back one
    skip,     // ALTERNATE: UNCHANGED
    reset,    // RESET: its default
    close,    // CANCEL held: the widget closes
};

// Opens on INTRO (`intro`; else straight at the first step: RESTART). False
// (nothing opens): no steps, or no such controller or port.
bool remap_wizard_open(RemapWizard* wizard, InputSystem* input, uint32_t controller, uint32_t port,
                       const std::vector<InputAction>& actions, const std::vector<std::string>& labels, bool intro,
                       uint64_t now_ms);

bool remap_wizard_open_now(const RemapWizard* wizard);

// Listening now (an input grab: Escape and BACK cancel it, and close the widget).
bool remap_wizard_listening(const RemapWizard* wizard);

// Stops (what was written stays).
void remap_wizard_close(RemapWizard* wizard, InputSystem* input);

// Every frame after input_update: INTRO's time, the listening, a step's
// time-out, the other controllers' UI actions. `close_ms`: CANCEL held this
// long closes (piccolo's hold to close a window).
void remap_wizard_update(RemapWizard* wizard, InputSystem* input, uint64_t now_ms, uint64_t close_ms);

void remap_wizard_press(RemapWizard* wizard, InputSystem* input, RemapWizardPress press, uint64_t now_ms);

// How far the control held for the step is from being taken (0..1): its ring.
float remap_wizard_bind_progress(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);

// INTRO's start or the step's moving on: whole seconds left (0: none now).
uint64_t remap_wizard_seconds_left(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);

// How far the step's moving on is (0..1): the button guide's ring before SKIPPING IN.
float remap_wizard_skip_progress(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);

// How far INTRO's countdown is (0..1): its ring.
float remap_wizard_intro_progress(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);

// A step's dot under the drawing: before the one shown, the one shown, after it.
enum class RemapWizardDot
{
    done,
    current,
    to_do,
};
RemapWizardDot remap_wizard_dot(const RemapWizard* wizard, uint32_t step);

// How far CANCEL's close hold is (0..1; 0: not held).
float remap_wizard_close_progress(const RemapWizard* wizard, uint64_t now_ms, uint64_t close_ms);

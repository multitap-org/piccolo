#pragma once

// The remapper's wizard with no GUI (Andrés, 2026-12-02, design-notes "Desktop
// keeps windows"; second round after his testing, 2026-12-04): one
// controller's remap for the running core, on one port and the device the
// core has there, a button at a time. The widget (remap_wizard_widget.h)
// draws it; everything decided is here:
//
//   - INTRO first: what will happen. It starts by itself after INPUT TIMEOUT,
//     or on ACCEPT.
//   - Then a step per control the game uses on that port (its input
//     descriptors, by its names; the whole RetroPad only when the core names
//     none), as BIND ALL goes. A step listens after BIND ALL's cool-off: a
//     pad's control held HOLD TO BIND (the ring fills) becomes the button's,
//     alone (a key at once), and the next step starts. Nothing taken in INPUT
//     TIMEOUT: the step skips itself (the button stays as it was) and the
//     next starts, so a pad alone never gets stuck.
//   - The four UI actions answer on every page. On a step, the controller
//     being remapped gives them with a tap (let go before HOLD TO BIND; held,
//     the button is the answer); any other controller (the keyboard, another
//     pad) with a press. ACCEPT: INTRO starts, DONE keeps. CANCEL tapped: one
//     step back (from the first, INTRO again); held (the close hold, its ring
//     shown) it closes, but on a step only from another controller (there
//     the remapped one's hold binds). ALTERNATE: skip (as it was). RESET:
//     the button back to its default, and on. Escape and Android's BACK
//     close it anywhere (the app's).
//   - DONE after the last step: ACCEPT keeps the remap.
//   - It writes the remap CORE CONFIGURATION > CONTROLS edits (remap_edit.h):
//     for that core, the device the core has on the port (SNES Joypad and
//     SNES Mouse are different remaps), the controller, and the scope chosen
//     there (the game's own when it has one, else the core's). It writes as it
//     goes (the game plays with it); closing before DONE puts the remap back.

#include <cstdint>
#include <string>
#include <vector>

#include "bind_capture.h"
#include "input_bindings.h"
#include "input_hold.h"

enum class RemapWizardStage
{
    closed,
    intro,   // what will happen; starts by itself
    step,    // a button: listening (after the cool-off)
    done,    // after the last one: keep it?
};

// What each step ended as (what DONE lists).
enum class RemapWizardAnswer : uint8_t
{
    none,      // not reached yet
    bound,     // a control was taken for it
    skipped,   // ALTERNATE, or nothing in time: as it was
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
    uint64_t page_ms = 0;                     // when this page (INTRO, a step, DONE) started
    BindCapture capture;
    InputTapHold cancel;                      // CANCEL where a hold closes: a tap goes back, held it closes
    uint8_t  own_held = 0;                    // the remapped controller's UI buttons last frame
    uint64_t own_down_ms[4] = {};             // ...when each went down on this page (0: not, or held over)
    std::vector<uint8_t> others_held;         // every other controller's UI buttons last frame
    InputCoreProfile backup;                  // the remap as it opened (closing puts it back)
    bool     kept = false;                    // DONE's ACCEPT: the app saves input.cfg (it clears this)
};

// The presses the widget records (mouse, touch); the controllers' UI actions
// do the same (remap_wizard_update).
enum class RemapWizardPress
{
    none,
    start,    // INTRO: ACCEPT
    back,     // CANCEL tapped: one step back
    skip,     // ALTERNATE
    reset,    // RESET: its default
    keep,     // DONE: ACCEPT
    close,    // CANCEL held, Escape: nothing kept
};

// Opens on INTRO. False (nothing opens): no steps, or no such controller or port.
bool remap_wizard_open(RemapWizard* wizard, InputSystem* input, uint32_t controller, uint32_t port,
                       const std::vector<InputAction>& actions, const std::vector<std::string>& labels, uint64_t now_ms);

bool remap_wizard_open_now(const RemapWizard* wizard);

// Listening now (an input grab: Escape and BACK cancel it, and close the wizard).
bool remap_wizard_listening(const RemapWizard* wizard);

// Closes, the remap put back as it opened (any way out but DONE).
void remap_wizard_close(RemapWizard* wizard, InputSystem* input);

// Every frame after input_update: INTRO's time, the listening, a step's
// time-out, and the controllers' UI actions. `close_ms`: how long CANCEL is
// held to close (piccolo's hold to close a window).
void remap_wizard_update(RemapWizard* wizard, InputSystem* input, uint64_t now_ms, uint64_t close_ms);

// A press (the widget's buttons, or a controller's through update).
void remap_wizard_press(RemapWizard* wizard, InputSystem* input, RemapWizardPress press, uint64_t now_ms);

// The page's countdown, whole seconds left: INTRO's start, a step's skip (0: none now).
uint64_t remap_wizard_seconds_left(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);

// How far the control held for the step is from being taken (0..1; 0: none held).
float remap_wizard_bind_progress(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms);

// What the step's button has now (its first source; type none: nothing).
InputSource remap_wizard_current_source(const RemapWizard* wizard, const InputSystem* input);

// How far CANCEL's close hold is (0..1; 0: not held).
float remap_wizard_close_progress(const RemapWizard* wizard, uint64_t now_ms, uint64_t close_ms);

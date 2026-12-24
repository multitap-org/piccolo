#pragma once

// SET and BIND ALL with no GUI: waiting for the key or button a binding takes,
// one action or a list of them in turn. INPUT and CORE CONFIGURATION's remap
// view both run their SET / BIND ALL through this; each keeps only what is
// its own (which controller or combo is the target, the backup CANCEL goes
// back to, and writing the control that was taken).
//
// The steps: begin listening on the controller's device (input_capture_*);
// in BIND ALL wait out a cool-off before taking the next control, so one press
// doesn't land on two; take the first control pressed (a gamepad's or mouse's
// once held, a key at once); Escape stops; without one it gives up after
// TIME TO PRESS (+ the cool-off in BIND ALL), unless a control is being held;
// then the next action of the list or the end.

#include <cstdint>
#include <vector>

#include "input_bindings.h"

// BIND ALL waits this long before taking the next control.
constexpr uint64_t BIND_CAPTURE_COOL_OFF_MS = 500;

// HID usage of the Escape key: it stops a SET / BIND ALL.
constexpr uint16_t BIND_CAPTURE_HID_ESCAPE = 41;

struct BindCapture
{
    bool     active = false;             // waiting for a key or button
    bool     all = false;                // BIND ALL: go on to the next action
    std::vector<InputAction> actions;    // what is being set, in order (SET: one)
    uint32_t at = 0;                     // the one waiting now (an index of actions)
    uint32_t row = 0;                    // the row (source) being set (BIND ALL: 0)
    uint32_t device_id = 0;              // the controller's device the capture listens to
    uint64_t started_ms = 0;             // when this action began to wait
    // INPUT TIMEOUT: how long a control waits for a press before going on. The
    // app sets it from the settings each frame.
    uint64_t press_ms = 5000;
};

enum class BindCaptured
{
    nothing,   // still waiting (or not active)
    source,    // a control was taken for bind_capture_action() on `row`: write it, then bind_capture_next
    ended,     // the capture is over (Escape, a time-out on the last action, or no device)
};

// SET: `action`'s `row` takes the next control. (A target that is not a
// RetroPad action, like a combo's row, passes InputAction::count.)
void bind_capture_start(BindCapture* capture, InputSystem* input, uint32_t device_id, InputAction action, uint32_t row,
                        uint64_t now_ms);

// BIND ALL: each of `actions` (`count` of them, at least one) takes a control
// in turn, from the first.
void bind_capture_start_all(BindCapture* capture, InputSystem* input, uint32_t device_id, const InputAction* actions,
                            uint32_t count, uint64_t now_ms);

// The action waiting now (InputAction::count when not active).
InputAction bind_capture_action(const BindCapture* capture);
// The rows a binding shows: its `count` inputs, at least one; `waiting` (a SET
// or + for this binding): the new one too.
uint32_t bind_capture_rows(const BindCapture* capture, bool waiting, uint32_t count);

// Every frame while active: polls the device, and gives up on time. When it
// returns `source`, `*source` is the control taken: the caller writes the
// binding and calls bind_capture_next. A time-out goes on to the next action
// of a BIND ALL (or ends) by itself.
BindCaptured bind_capture_update(BindCapture* capture, InputSystem* input, uint64_t now_ms, InputSource* source);

// After a control was taken: the next action of a BIND ALL starts waiting,
// or the capture ends.
void bind_capture_next(BindCapture* capture, InputSystem* input, uint64_t now_ms);

// Stops (flags off, the input capture cancelled). Safe when not active.
void bind_capture_end(BindCapture* capture, InputSystem* input);

// The waiting row's countdown: how long it has waited and how long it may
// (TIME TO PRESS, + the cool-off in BIND ALL). Both 0 when not active.
void bind_capture_progress(const BindCapture* capture, uint64_t now_ms, uint64_t* elapsed_ms, uint64_t* total_ms);

// The same as whole seconds still left, rounded up (what the row shows).
uint64_t bind_capture_seconds_left(const BindCapture* capture, uint64_t now_ms);

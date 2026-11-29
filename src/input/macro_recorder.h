#pragma once

// The macro recorder with no GUI: GET READY (a countdown with the router
// suspended, so the presses only go here), then the controller's RetroPad
// changes until it rests, turned into a macro's steps (frames at the core's
// rate). CORE CONFIGURATION's macro editor starts it and takes the steps.

#include <cstdint>
#include <vector>

#include "input_bindings.h"

constexpr uint64_t MACRO_GET_READY_MS = 3000;
constexpr uint64_t MACRO_IDLE_STOP_MS = 1000;   // nothing held this long after a press: done
constexpr uint64_t MACRO_RECORD_MAX_MS = 10000;
constexpr uint16_t MACRO_FRAMES_MAX = 9999;

enum class MacroRecording
{
    off,
    getting_ready,   // the countdown (the router suspended)
    recording,       // the first press starts the clock
};

struct MacroRecorder
{
    MacroRecording state = MacroRecording::off;
    uint64_t       ms = 0;                 // when getting ready began, then the last change
    std::vector<uint64_t> times;           // a change of the RetroPad buttons: when...
    std::vector<uint16_t> buttons;         // ...and to what
};

// A core's frame rate as recordings use it: `core_fps` (0 when there is no
// core), or 60 when it is not a usable one.
double macro_recorder_fps(double core_fps);

// The recording as steps. `times` / `buttons` are the changes (a change at
// times[i] to buttons[i]); the last one lasted until `end_ms`. Equal
// neighbours merge, changes shorter than a frame are dropped, the wait at the
// end is trimmed and a step is at most MACRO_FRAMES_MAX frames. Empty `times`:
// no steps.
void macro_recorder_steps(const std::vector<uint64_t>* times, const std::vector<uint16_t>* buttons, uint64_t end_ms,
                          double fps, std::vector<InputMacroStep>* steps);

// RECORD: starts getting ready, and suspends the router (input->suspended).
void macro_recorder_start(MacroRecorder* recorder, InputSystem* input, uint64_t now_ms);

// Whole seconds of GET READY left, rounded up (0 when it is over or not getting ready).
uint64_t macro_recorder_seconds_left(const MacroRecorder* recorder, uint64_t now_ms);

// Every frame while recording: GET READY, then `controller`'s RetroPad
// buttons on `port` as the core sees them. Returns true when the recording
// just finished (it rested, or the maximum length) with something pressed:
// `*steps` is the macro's steps. The router runs again then.
bool macro_recorder_update(MacroRecorder* recorder, InputSystem* input, uint32_t controller, uint32_t port, double fps,
                           uint64_t now_ms, std::vector<InputMacroStep>* steps);

// STOP while recording: finishes at `now_ms`, with `*steps` as above (true
// when something was pressed). While getting ready, or off: cancels (false).
bool macro_recorder_stop(MacroRecorder* recorder, InputSystem* input, double fps, uint64_t now_ms,
                         std::vector<InputMacroStep>* steps);

// Stops without a result; the router runs again. Safe when off.
void macro_recorder_cancel(MacroRecorder* recorder, InputSystem* input);

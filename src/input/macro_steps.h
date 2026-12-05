#pragma once

// A macro's steps as MACRO CREATOR (and CONTROLS' macro editor) edits them
// (Andrés, 2026-12-04): each step has EDIT (its buttons), FRAMES, + STEP and
// + PAUSE (a new one right after it), DELETE, and MOVE up / down. No GUI.

#include <cstdint>
#include <vector>

#include "input_bindings.h"

// An empty step after `at` (-1: at the start; past the end: at the end),
// `frames` long: a pause, or a step once EDIT gives it buttons (+ STEP opens
// its EDIT, + PAUSE doesn't). Returns its index.
uint32_t macro_steps_add(std::vector<InputMacroStep>* steps, int32_t at, uint16_t frames);

// Removes step `at` (nothing if there's none).
void macro_steps_delete(std::vector<InputMacroStep>* steps, uint32_t at);

// Moves step `at` one up (`up`) or down; returns where it is now.
uint32_t macro_steps_move(std::vector<InputMacroStep>* steps, uint32_t at, bool up);

// A step's length, kept to 1 .. `max` frames.
void macro_steps_set_frames(std::vector<InputMacroStep>* steps, uint32_t at, int32_t frames, int32_t max);

// Every step with buttons (`pauses`: every pause) `frames` long: MACRO
// CREATOR's ALL STEPS / ALL PAUSES: 1 FRAME (Andrés, r2a063).
void macro_steps_set_lengths(std::vector<InputMacroStep>* steps, bool pauses, uint16_t frames);

// The index the selection has after `deleted` was removed (-1: none, or it was that one).
int32_t macro_steps_after_delete(int32_t selected, uint32_t deleted);

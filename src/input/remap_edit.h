#pragma once

// Editing one controller's remap for the running core and a port's device
// (CORE CONFIGURATION > CONTROLS and the remapper's wizard write the same
// one). The remap edited is the game's when it has its own (SCOPE: THIS
// GAME), else the core's (THIS CORE). No GUI.

#include <cstdint>

#include "input_bindings.h"

// The remap being edited (made, undecided, if there is none yet).
InputCoreProfile* remap_edit_profile(InputSystem* input, uint32_t controller, uint32_t port);

// This action's change, made from what plays now when it has none (a remap
// that turns custom keeps the rest as it was). The remap becomes decided and
// custom.
InputBindingOverride* remap_edit_override(InputSystem* input, uint32_t controller, uint32_t port, InputAction action);

// `source` alone on the action (what BIND ALL and the wizard write).
void remap_edit_bind_only(InputSystem* input, uint32_t controller, uint32_t port, InputAction action, InputSource source);

// The action back to its default: the controller's own binding (its change
// dropped). The remap stays decided.
void remap_edit_default(InputSystem* input, uint32_t controller, uint32_t port, InputAction action);

// SCOPE (CORE or GAME, never GLOBAL): the game has its own remap of this.
bool remap_edit_game_scope(const InputSystem* input, uint32_t controller, uint32_t port);

// SCOPE set: CORE drops the game's own remap; GAME starts it as a copy of the
// core's. Returns true when something changed.
bool remap_edit_set_scope(InputSystem* input, uint32_t controller, uint32_t port, bool game);

// RESET ALL: the remap back to the controller's RetroPad bindings, at this
// scope (custom off, no changes, no combos bound); decided.
void remap_edit_reset_all(InputSystem* input, uint32_t controller, uint32_t port);

// TURBO's dedicated input for a RetroPad button (Andrés, 2026-12-04): one
// key or button with turbo set apart from the button's own (MAPPING's), at
// a frequency 1 / 2 / 3 (InputSource::turbo, frames pressed and let go).
constexpr uint8_t REMAP_TURBO_FREQUENCIES = 3;

// The button's dedicated turbo input (type none: none).
InputSource remap_edit_turbo_source(const InputSystem* input, uint32_t controller, uint32_t port, InputAction action);

// `source` becomes it (replacing any), at `frequency` (0: the default).
void remap_edit_set_turbo(InputSystem* input, uint32_t controller, uint32_t port, InputAction action, InputSource source,
                          uint8_t frequency);

// None any more.
void remap_edit_clear_turbo(InputSystem* input, uint32_t controller, uint32_t port, InputAction action);

// Its frequency (1 .. REMAP_TURBO_FREQUENCIES); nothing without one.
void remap_edit_turbo_frequency(InputSystem* input, uint32_t controller, uint32_t port, InputAction action,
                                uint8_t frequency);

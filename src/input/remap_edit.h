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

#pragma once

// CONTROLS' remap view of one port's controller: the controls it lists, the
// remap being edited, the capture state machine behind SET and BIND ALL,
// and the rows it draws (controls, turbo, combos, macros).
// (core_config_remap.cpp; each function's comment is at its definition.)

#include "core_config_parts.h"

// The controls the remap lists
void remap_view_controls(const CoreConfigWindow* config, const LibretroHost* host, const Localization* strings,
                         std::vector<RemapControl>* controls);

// The remap being edited
bool remap_valid(const CoreConfigWindow* config, const InputSystem* input, const LibretroHost* host);
InputCoreProfile* remap_profile(CoreConfigWindow* config, InputSystem* input);
InputBindingOverride* remap_override(CoreConfigWindow* config, InputSystem* input, InputAction action);
void set_remap_scope(CoreConfigWindow* config, InputSystem* input, bool game_scope);
void clear_combo_row(CoreConfigWindow* config, InputSystem* input, const std::string& id, uint32_t row);

// The capture state machine (SET, BIND ALL)
void remap_start_capture(CoreConfigWindow* config, InputSystem* input, uint64_t now_ms, InputAction action, uint32_t row);
void remap_start_combo_capture(CoreConfigWindow* config, InputSystem* input, uint64_t now_ms, const std::string& combo,
                               uint32_t row);
void remap_run_capture(CoreConfigWindow* config, InputSystem* input, uint64_t now_ms, const std::vector<RemapControl>& controls);

// Drawing: SCOPE and CORE DEVICE
void draw_device_combo(const CoreConfigWindowState* state, uint32_t p, float label_width, CoreConfigWindowAction* action);

// Drawing: the remap view
void draw_remap(CoreConfigWindow* config, const CoreConfigWindowState* state, float block, CoreConfigWindowAction* action);

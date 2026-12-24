#pragma once

// CONTROLS' remap view of one port's controller: the controls it lists, the
// remap being edited, the SET and BIND ALL it runs (bind_capture.h's process;
// the target and what it writes are here), and the rows it draws (controls,
// turbo, combos, macros).
// (core_config_remap.cpp; each function's comment is at its definition.)

#include "core_config_parts.h"

// The controls the remap lists
void core_config_remap_view_controls(const CoreConfigWindow* config, const LibretroHost* host, const Localization* strings,
                         std::vector<RemapControl>* controls);
void core_config_remap_port_controls(const LibretroHost* host, const Localization* strings, uint32_t port,
                         std::vector<RemapControl>* controls);

// The remap being edited
bool core_config_remap_valid(const CoreConfigWindow* config, const InputSystem* input, const LibretroHost* host);
InputCoreProfile* core_config_remap_profile(CoreConfigWindow* config, InputSystem* input);
InputBindingOverride* core_config_remap_override(CoreConfigWindow* config, InputSystem* input, InputAction action);
void core_config_remap_set_scope(CoreConfigWindow* config, InputSystem* input, bool game_scope);
void core_config_remap_clear_combo(CoreConfigWindow* config, InputSystem* input, const char* id, uint32_t row);

// SET and BIND ALL
void core_config_remap_start_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                         InputAction action, uint32_t row);
void core_config_remap_start_turbo(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               InputAction action);
void core_config_remap_start_combo(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               const char* combo, uint32_t row);
void core_config_remap_run_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms);

// Shared with the remapper widget's EDIT MAPPING
struct CoreConfigPadLit
{
    InputMapControl physical = InputMapControl::count;   // on the controller in the hands
    bool            minus = false;
    InputAction     action = InputAction::count;         // the RetroPad action (the emulated pad's)
    bool            waiting = false;                     // a SET waits: only the emulated one lit
};
CoreConfigPadLit core_config_remap_pad_lit(const CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state);

// Drawing: SCOPE and CORE DEVICE
void core_config_draw_device_combo(const CoreConfigWindowState* state, uint32_t p, float label_width, CoreConfigWindowAction* action);

// Drawing: the remap view
void core_config_draw_remap(CoreConfigWindow* config, const BindCapture* capture, const MacroRecorder* recorder,
                const CoreConfigWindowState* state, float block, CoreConfigWindowAction* action);

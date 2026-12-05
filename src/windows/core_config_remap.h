#pragma once

// CONTROLS' remap view of one port's controller: the controls it lists, the
// remap being edited, the SET and BIND ALL it runs (bind_capture.h's process;
// the target and what it writes are here), and the rows it draws (controls,
// turbo, combos, macros).
// (core_config_remap.cpp; each function's comment is at its definition.)

#include "core_config_parts.h"

// The controls the remap lists
void remap_view_controls(const CoreConfigWindow* config, const LibretroHost* host, const Localization* strings,
                         std::vector<RemapControl>* controls);
void remap_port_controls(const LibretroHost* host, const Localization* strings, uint32_t port,
                         std::vector<RemapControl>* controls);

// The remap being edited
bool remap_valid(const CoreConfigWindow* config, const InputSystem* input, const LibretroHost* host);
InputCoreProfile* remap_profile(CoreConfigWindow* config, InputSystem* input);
InputBindingOverride* remap_override(CoreConfigWindow* config, InputSystem* input, InputAction action);
void set_remap_scope(CoreConfigWindow* config, InputSystem* input, bool game_scope);
void clear_combo_row(CoreConfigWindow* config, InputSystem* input, const std::string& id, uint32_t row);

// SET and BIND ALL
void remap_bind_all_actions(const std::vector<RemapControl>& controls, std::vector<InputAction>* actions);
void remap_start_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                         InputAction action, uint32_t row);
void remap_start_turbo_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               InputAction action);
void remap_start_combo_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               const std::string& combo, uint32_t row);
void remap_run_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms);

// Shared with the remapper widget's EDIT MAPPING
struct RemapPadLit
{
    InputMapControl physical = InputMapControl::count;   // on the controller in the hands
    bool            minus = false;
    InputAction     action = InputAction::count;         // the RetroPad action (the emulated pad's)
    bool            waiting = false;                     // a SET waits: only the emulated one lit
};
RemapPadLit remap_pad_lit(const CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state);
enum class RemapSection
{
    mapping,
    turbo,
    combos,
    macros,
};
void draw_remap_section(CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state,
                        const std::vector<RemapControl>& controls, RemapSection section, float label_width,
                        CoreConfigWindowAction* action);

// Drawing: SCOPE and CORE DEVICE
void draw_device_combo(const CoreConfigWindowState* state, uint32_t p, float label_width, CoreConfigWindowAction* action);

// Drawing: the remap view
void draw_remap(CoreConfigWindow* config, const BindCapture* capture, const MacroRecorder* recorder,
                const CoreConfigWindowState* state, float block, CoreConfigWindowAction* action);

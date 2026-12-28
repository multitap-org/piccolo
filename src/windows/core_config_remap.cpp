// The mapping of one port's controller: the controls it lists, the remap being
// edited, and the SET it runs (bind_capture.h's process; the target and what it
// writes are here).

#include "core_config_remap.h"

#include <cstddef>

#include "remap_edit.h"

// --- The controls the remap lists -------------------------------------------

// What the remap view lists: MAPPING's controls (BIND ALL goes through
// these), or a mouse or lightgun port's own.
void core_config_remap_view_controls(const CoreConfigWindow* config, const LibretroHost* host, const Localization* strings,
                         std::vector<RemapControl>* controls)
{
    core_config_remap_port_controls(host, strings, config->remap_port, controls);
}

// The same for any port: what the core describes for its device there, by
// its names (remap_controls.h; any device: a mouse's, a lightgun's...).
void core_config_remap_port_controls(const LibretroHost* host, const Localization* strings, uint32_t port,
                         std::vector<RemapControl>* controls)
{
    remap_controls_list(&host->input_info, host->port_devices[port], port, strings, controls);
}

// --- The remap being edited -------------------------------------------------

// The remap view can show: a game runs, and its controller and port exist.
bool core_config_remap_valid(const CoreConfigWindow* config, const InputSystem* input, const LibretroHost* host)
{
    return host != nullptr && host->game_loaded && config->remap_controller < input->controllers.size() &&
           config->remap_port < INPUT_PORT_COUNT;
}

// A combo's binding in what plays now, or nullptr.
static const InputComboBinding* combo_binding_of(const InputCoreProfile* profile, const char* combo)
{
    for (size_t k = 0; profile != nullptr && k < profile->combos.size(); k++)
    {
        if (profile->combos[k].combo == combo)
        {
            return &profile->combos[k];
        }
    }
    return nullptr;
}

// The remap being edited: the game's when it has its own, else the core's.
InputCoreProfile* core_config_remap_profile(CoreConfigWindow* config, InputSystem* input)
{
    return remap_edit_profile(input, config->remap_controller, config->remap_port);
}

// A combo's binding in the remap being edited (made if it has none).
static InputComboBinding* remap_combo_binding(CoreConfigWindow* config, InputSystem* input, const char* combo)
{
    InputCoreProfile* profile = core_config_remap_profile(config, input);
    profile->decided = true;
    config->input_dirty = true;
    for (size_t k = 0; k < profile->combos.size(); k++)
    {
        if (profile->combos[k].combo == combo)
        {
            return &profile->combos[k];
        }
    }
    InputComboBinding binding = {};
    binding.combo = combo;
    profile->combos.push_back(binding);
    return &profile->combos.back();
}

// This action's change for the core and device, made from what plays now
// when it has none (switching to custom keeps the rest as it was).
InputBindingOverride* core_config_remap_override(CoreConfigWindow* config, InputSystem* input, InputAction action)
{
    config->input_dirty = true;
    return remap_edit_override(input, config->remap_controller, config->remap_port, action);
}

// CLEAR on a combo's row; nothing on it any more: unbound.
void core_config_remap_clear_combo(CoreConfigWindow* config, InputSystem* input, const char* id, uint32_t row)
{
    InputComboBinding* changed = remap_combo_binding(config, input, id);
    input_sources_remove(changed->sources, row);
    if (input_sources_count(changed->sources) == 0)
    {
        // Nothing on it any more: unbound.
        InputCoreProfile* profile = core_config_remap_profile(config, input);
        for (size_t k = 0; k < profile->combos.size(); k++)
        {
            if (profile->combos[k].combo == id)
            {
                profile->combos.erase(profile->combos.begin() + static_cast<long>(k));
                break;
            }
        }
    }
}

// --- SET -------------------------------------------------------------------

// The captured source becomes this action's binding for the core and device,
// on `row` (BIND ALL: alone).
static void remap_set(CoreConfigWindow* config, const BindCapture* capture, InputSystem* input, InputAction action,
                      uint32_t row, InputSource source)
{
    if (!config->capture_combo.empty())
    {
        input_sources_set(remap_combo_binding(config, input, config->capture_combo.c_str())->sources, row, source);
        return;
    }
    if (config->capture_turbo)
    {
        // TURBO's dedicated input: at the frequency it had (a new one: the default).
        InputSource before = remap_edit_turbo_source(input, config->remap_controller, config->remap_port, action);
        remap_edit_set_turbo(input, config->remap_controller, config->remap_port, action, source, before.turbo);
        config->input_dirty = true;
        return;
    }
    InputBindingOverride* change = core_config_remap_override(config, input, action);
    if (capture->all)
    {
        for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
        {
            change->sources[s] = InputSource{};
        }
        row = 0;
    }
    else if (row < INPUT_SOURCES_PER_ACTION)
    {
        source.turbo = change->sources[row].turbo;   // SET again keeps the row's turbo
    }
    input_sources_set(change->sources, row, source);
}

// SET / +.
void core_config_remap_start_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                         InputAction action, uint32_t row)
{
    config->capture_combo.clear();
    config->capture_turbo = false;
    bind_capture_start(capture, input, input->controllers[config->remap_controller].device_id, action, row, now_ms);
}

// SET on TURBO's dedicated row: the next control is the action's turbo input.
void core_config_remap_start_turbo(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               InputAction action)
{
    core_config_remap_start_capture(config, capture, input, now_ms, action, 0);
    config->capture_turbo = true;
}

// SET / + on a combo's row.
void core_config_remap_start_combo(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               const char* combo, uint32_t row)
{
    core_config_remap_start_capture(config, capture, input, now_ms, InputAction::count, row);
    config->capture_combo = combo;
}

// Every frame while a SET / BIND ALL waits for a press: when the device
// gives a control, binds it to the action and row waiting, then goes on to
// the next of a BIND ALL (or ends). Called by core_config_window_update.
void core_config_remap_run_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms)
{
    InputSource source = {};
    if (bind_capture_update(capture, input, now_ms, &source) != BindCaptured::source)
    {
        return;
    }
    remap_set(config, capture, input, bind_capture_action(capture), capture->row, source);
    bind_capture_next(capture, input, now_ms);
}

// --- What EDIT MAPPING's pads light -----------------------------------------

// What the pads light: the control being held to be bound, else the row in
// focus or under the mouse (its source on the controller in the hands), and
// the RetroPad action it is for (the emulated pad lights that; while a SET
// waits, only that one).
CoreConfigPadLit core_config_remap_pad_lit(const CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state)
{
    CoreConfigPadLit shown;
    InputAction action = capture->active ? bind_capture_action(capture) : config->pad_action;
    std::string combo = capture->active ? config->capture_combo : config->pad_combo;
    uint32_t row = capture->active ? capture->row : config->pad_row;
    shown.action = combo.empty() ? action : InputAction::count;
    if (capture->active)
    {
        shown.waiting = true;
        if (state->holding)
        {
            shown.physical = input_map_control_for_source(state->held);   // being held to be bound (let go sooner: not taken)
            shown.minus = state->held.type == InputSourceType::axis_minus;
        }
        return shown;
    }
    if (!combo.empty() && row < INPUT_SOURCES_PER_ACTION)
    {
        const InputComboBinding* binding = combo_binding_of(state->remap_active, combo.c_str());
        if (binding != nullptr)
        {
            shown.physical = input_map_control_for_source(binding->sources[row]);
            shown.minus = binding->sources[row].type == InputSourceType::axis_minus;
        }
    }
    else if (static_cast<uint32_t>(action) < INPUT_ACTION_COUNT && row < INPUT_SOURCES_PER_ACTION)
    {
        InputSource source = state->remap_effective.sources[static_cast<uint32_t>(action)][row];
        shown.physical = input_map_control_for_source(source);
        shown.minus = source.type == InputSourceType::axis_minus;
    }
    return shown;
}

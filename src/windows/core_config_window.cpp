// The running core's settings (core_config_window.h): what each frame runs and
// gathers, and applying what was pressed.

#include "core_config_window.h"

#include "core_config_editors.h"
#include "core_config_remap.h"
#include "input_window.h"
#include "piccolo_settings.h"
#include "remap_edit.h"

// --- Every frame: update and state ------------------------------------------

void core_config_window_update(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                               InputSystem* input, const LibretroHost* host, uint64_t now_ms)
{
    if (!config->remap || input == nullptr)
    {
        return;
    }
    if (!core_config_remap_valid(config, input, host))
    {
        config->remap = false;
        return;
    }
    if (capture->active)
    {
        core_config_remap_run_capture(config, capture, input, now_ms);
    }
    if (config->macro_editing)
    {
        // The steps recorded replace the macro's.
        if (macro_recorder_update(recorder, input, config->remap_controller, config->remap_port,
                                  macro_recorder_fps(host != nullptr ? host->av_info.timing.fps : 0.0), now_ms,
                                  &config->macro_edit_steps))
        {
            config->macro_edit_selected = -1;
        }
    }
}

void core_config_window_state(CoreConfigWindowState* state, const CoreConfigWindow* config,
                              const Localization* strings, const CoreOptionsUiState* options, const InputSystem* input,
                              const LibretroHost* host, const Settings* settings, const InputSdl* sdl,
                              const InputLayouts* layouts, const char* core_name, const char* game_name,
                              bool shaders_available, uint64_t now_ms)
{
    state->strings = strings;
    state->core_name = core_name;
    state->game_name = game_name;
    state->now_ms = now_ms;
    state->shaders_available = shaders_available;
    state->options = *options;
    state->input = input;
    state->host = host;
    state->settings = settings;
    state->sdl = sdl;
    state->layouts = layouts;
    state->game_loaded = host != nullptr && host->game_loaded;
    // The core's ports, as many as SETTINGS > INPUT > PORTS says (4, or per
    // core). Controllers on ports not shown stay there, unseen.
    state->ports = INPUT_PORT_COUNT;
    if (settings != nullptr)
    {
        uint32_t core_ports = state->game_loaded ? host->input_info.port_count : 0;
        state->ports = piccolo_settings_ports(settings, core_ports);
    }
    if (input == nullptr)
    {
        return;
    }
    state->holding = input_capture_candidate(input, &state->held);
    state->hold_progress = input_capture_hold_progress(input, now_ms);
    state->remap_valid = config != nullptr && config->remap && core_config_remap_valid(config, input, host);
    if (!state->remap_valid)
    {
        return;
    }
    uint32_t controller = config->remap_controller;
    uint32_t port = config->remap_port;
    input_effective_bindings(input, controller, port, &state->remap_effective);
    state->remap_active = input_active_core_profile(input, controller, port);
    std::string id = input_controller_profile_id(input, controller);
    if (!input->game_name.empty())
    {
        state->remap_game = input_core_profile(input, input->core_name.c_str(), input->game_name.c_str(),
                                               input->port_devices[port], id.c_str());
    }
    state->remap_pad = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
    state->remap_layout = input_window_layout(input, layouts, state->remap_pad);
    state->remap_profile = input_profile(input, id.c_str());
}

// --- Applying a press -------------------------------------------------------

// What the press changes: the ports (any time) and the remap (while its
// controller and port exist).
void core_config_set_port_device(LibretroHost* host, Settings* settings, uint32_t port, uint32_t device)
{
    libretro_host_set_port_device(host, port, device);
    settings_set_int(settings, SettingLayer::core, PICCOLO_INPUT_PORT_DEVICES[port], static_cast<int32_t>(device));
}

static void apply_press(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                        const CoreConfigWindowAction* action, InputSystem* input, LibretroHost* host, Settings* settings,
                        uint64_t now_ms)
{
    bool remap_ok = config->remap_controller < input->controllers.size() && config->remap_port < INPUT_PORT_COUNT;
    switch (action->press)
    {
        case CoreConfigPress::none:
            break;
        case CoreConfigPress::port_device:
            if (host != nullptr && settings != nullptr)
            {
                core_config_set_port_device(host, settings, action->port, action->device);
            }
            break;
        case CoreConfigPress::set:
            if (remap_ok)
            {
                core_config_remap_start_capture(config, capture, input, now_ms, action->input_action, action->row);
            }
            break;
        case CoreConfigPress::clear:
            if (remap_ok)
            {
                input_sources_remove(core_config_remap_override(config, input, action->input_action)->sources, action->row);
            }
            break;
        case CoreConfigPress::reset_row:
            if (remap_ok)
            {
                remap_edit_default(input, config->remap_controller, config->remap_port, action->input_action);
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::turbo_set:
            if (remap_ok)
            {
                core_config_remap_start_turbo(config, capture, input, now_ms, action->input_action);
            }
            break;
        case CoreConfigPress::turbo_clear:
            if (remap_ok)
            {
                remap_edit_clear_turbo(input, config->remap_controller, config->remap_port, action->input_action);
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::turbo_frequency:
            if (remap_ok)
            {
                remap_edit_turbo_frequency(input, config->remap_controller, config->remap_port, action->input_action,
                                           action->percent);
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::combo_set:
            if (remap_ok)
            {
                core_config_remap_start_combo(config, capture, input, now_ms, action->combo.c_str(), action->row);
            }
            break;
        case CoreConfigPress::combo_clear:
            if (remap_ok)
            {
                core_config_remap_clear_combo(config, input, action->combo.c_str(), action->row);
            }
            break;
        case CoreConfigPress::combo_save:
            core_config_save_combo(config, input);
            break;
        case CoreConfigPress::combo_delete:
            input_combo_remove(input, input->core_name.c_str(), config->combo_edit_id.c_str());
            config->input_dirty = true;
            break;
        case CoreConfigPress::macro_save:
            core_config_save_macro(config, input);
            break;
        case CoreConfigPress::macro_delete:
            input_macro_remove(input, input->core_name.c_str(), config->macro_edit_id.c_str());
            config->input_dirty = true;
            break;
        case CoreConfigPress::macro_record:
            macro_recorder_start(recorder, input, now_ms);
            break;
        case CoreConfigPress::macro_stop:
            // Recording: the steps replace the macro's; getting ready: cancelled.
            if (macro_recorder_stop(recorder, input, macro_recorder_fps(host != nullptr ? host->av_info.timing.fps : 0.0),
                                    now_ms, &config->macro_edit_steps))
            {
                config->macro_edit_selected = -1;
            }
            break;
    }
}

void core_config_window_apply(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                              const CoreConfigWindowAction* action, InputSystem* input, LibretroHost* host,
                              Settings* settings, uint64_t now_ms)
{
    apply_press(config, capture, recorder, action, input, host, settings, now_ms);
    if (!config->macro_editing)
    {
        macro_recorder_cancel(recorder, input);   // the macro editor closed while recording
    }
}

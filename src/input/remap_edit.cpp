#include "remap_edit.h"

#include <string>

InputCoreProfile* remap_edit_profile(InputSystem* input, uint32_t controller, uint32_t port)
{
    std::string id = input_controller_profile_id(input, controller);
    uint32_t device = input->port_devices[port];
    bool game_has = !input->game_name.empty() &&
                    input_core_profile(input, input->core_name.c_str(), input->game_name.c_str(), device, id) != nullptr;
    return input_core_profile_for(input, input->core_name.c_str(), game_has ? input->game_name.c_str() : "", device, id);
}

InputBindingOverride* remap_edit_override(InputSystem* input, uint32_t controller, uint32_t port, InputAction action)
{
    InputBindingSet effective = {};
    input_effective_bindings(input, controller, port, &effective);   // (before the profile may be made)
    InputCoreProfile* profile = remap_edit_profile(input, controller, port);
    profile->decided = true;
    profile->custom = true;
    for (size_t o = 0; o < profile->overrides.size(); o++)
    {
        if (profile->overrides[o].action == action)
        {
            return &profile->overrides[o];
        }
    }
    InputBindingOverride change = {};
    change.action = action;
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
    {
        change.sources[s] = effective.sources[static_cast<uint32_t>(action)][s];
    }
    profile->overrides.push_back(change);
    return &profile->overrides.back();
}

void remap_edit_bind_only(InputSystem* input, uint32_t controller, uint32_t port, InputAction action, InputSource source)
{
    InputBindingOverride* change = remap_edit_override(input, controller, port, action);
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
    {
        change->sources[s] = InputSource{};
    }
    input_sources_set(change->sources, 0, source);
}

void remap_edit_default(InputSystem* input, uint32_t controller, uint32_t port, InputAction action)
{
    InputCoreProfile* profile = remap_edit_profile(input, controller, port);
    profile->decided = true;
    for (size_t o = 0; o < profile->overrides.size(); o++)
    {
        if (profile->overrides[o].action == action)
        {
            profile->overrides.erase(profile->overrides.begin() + static_cast<long>(o));
            return;
        }
    }
}

bool remap_edit_game_scope(const InputSystem* input, uint32_t controller, uint32_t port)
{
    if (input->game_name.empty() || controller >= input->controllers.size() || port >= INPUT_PORT_COUNT)
    {
        return false;
    }
    std::string id = input_controller_profile_id(input, controller);
    return input_core_profile(input, input->core_name.c_str(), input->game_name.c_str(), input->port_devices[port], id) !=
           nullptr;
}

bool remap_edit_set_scope(InputSystem* input, uint32_t controller, uint32_t port, bool game)
{
    if (input->game_name.empty() && game)
    {
        return false;   // (no game: only CORE)
    }
    std::string id = input_controller_profile_id(input, controller);
    uint32_t device = input->port_devices[port];
    const InputCoreProfile* own = input_core_profile(input, input->core_name.c_str(), input->game_name.c_str(), device, id);
    if (!game && own != nullptr)
    {
        input_core_profile_remove(input, own);
        return true;
    }
    if (game && own == nullptr)
    {
        const InputCoreProfile* core = input_core_profile(input, input->core_name.c_str(), "", device, id);
        InputCoreProfile copy = core != nullptr ? *core : InputCoreProfile{};
        copy.core = input->core_name;
        copy.game = input->game_name;
        copy.device = device;
        copy.profile_id = id;
        copy.decided = true;
        input->core_profiles.push_back(copy);
        return true;
    }
    return false;
}

void remap_edit_reset_all(InputSystem* input, uint32_t controller, uint32_t port)
{
    InputCoreProfile* profile = remap_edit_profile(input, controller, port);
    profile->decided = true;
    profile->custom = false;
    profile->overrides.clear();
    profile->combos.clear();
}

InputSource remap_edit_turbo_source(const InputSystem* input, uint32_t controller, uint32_t port, InputAction action)
{
    InputBindingSet effective = {};
    input_effective_bindings(input, controller, port, &effective);
    const InputSource* sources = effective.sources[static_cast<uint32_t>(action)];
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
    {
        if (sources[s].type != InputSourceType::none && sources[s].turbo > 0)
        {
            return sources[s];
        }
    }
    return InputSource{};
}

// The action's change without its turbo inputs (MAPPING's stay).
static InputBindingOverride* without_turbo(InputSystem* input, uint32_t controller, uint32_t port, InputAction action)
{
    InputBindingOverride* change = remap_edit_override(input, controller, port, action);
    InputSource kept[INPUT_SOURCES_PER_ACTION] = {};
    uint32_t count = 0;
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
    {
        if (change->sources[s].type != InputSourceType::none && change->sources[s].turbo == 0)
        {
            kept[count] = change->sources[s];
            count++;
        }
    }
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
    {
        change->sources[s] = kept[s];
    }
    return change;
}

void remap_edit_set_turbo(InputSystem* input, uint32_t controller, uint32_t port, InputAction action, InputSource source,
                          uint8_t frequency)
{
    InputBindingOverride* change = without_turbo(input, controller, port, action);
    frequency = frequency == 0 ? INPUT_TURBO_DEFAULT : frequency;
    source.turbo = frequency > REMAP_TURBO_FREQUENCIES ? REMAP_TURBO_FREQUENCIES : frequency;
    source.percent = 100;
    // The same control as one of MAPPING's: that one becomes the turbo one.
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
    {
        if (change->sources[s].type != InputSourceType::none && input_source_equal(change->sources[s], source))
        {
            input_sources_remove(change->sources, s);
            break;
        }
    }
    uint32_t count = input_sources_count(change->sources);
    if (count >= INPUT_SOURCES_PER_ACTION)
    {
        count = INPUT_SOURCES_PER_ACTION - 1;   // full: the last of MAPPING's makes room
    }
    input_sources_set(change->sources, count, source);
}

void remap_edit_clear_turbo(InputSystem* input, uint32_t controller, uint32_t port, InputAction action)
{
    without_turbo(input, controller, port, action);
}

void remap_edit_turbo_frequency(InputSystem* input, uint32_t controller, uint32_t port, InputAction action,
                                uint8_t frequency)
{
    InputSource source = remap_edit_turbo_source(input, controller, port, action);
    if (source.type == InputSourceType::none || frequency == 0)
    {
        return;
    }
    remap_edit_set_turbo(input, controller, port, action, source, frequency);
}

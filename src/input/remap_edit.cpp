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

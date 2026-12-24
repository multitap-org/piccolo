#include "map_result.h"

static const MapRole ROLES[] = {
    {InputAction::ui_up, InputAction::count, false},
    {InputAction::ui_down, InputAction::count, false},
    {InputAction::ui_left, InputAction::count, false},
    {InputAction::ui_right, InputAction::count, false},
    {InputAction::ui_page_left, InputAction::count, true},
    {InputAction::ui_page_right, InputAction::count, true},
    {InputAction::ui_accept, InputAction::count, false},
    {InputAction::ui_back, InputAction::count, false},
    // ALTERNATE in the interface (the menu bar on the desktop), and with HOTKEY
    // ENABLE in a game the menu, the one menu key (no QUICK MENU step since
    // 2026-12-21: it had a hotkey of its own before).
    {InputAction::ui_alternate, InputAction::hotkey_menu, false},
    {InputAction::hotkey_enable, InputAction::count, false},
};
constexpr uint32_t ROLE_COUNT = MAP_RESULT_ROLE_COUNT;
static_assert(sizeof(ROLES) / sizeof(ROLES[0]) == ROLE_COUNT, "MAP_RESULT_ROLE_COUNT is the roles' count");
static_assert(ROLE_COUNT <= MAP_RESULT_ROLES_MAX, "MAP_RESULT_ROLES_MAX too small");

const MapRole* map_result_role(uint32_t role)
{
    return role < ROLE_COUNT ? &ROLES[role] : nullptr;
}

// STEP 3's buttons as changes to the profile's bindings (and to the
// controller's own, if it is in use). Each role gets the button pressed for
// it and nothing else; a skipped one keeps its default.
static void apply_roles(const MapChoices* choices, InputSystem* input)
{
    InputProfile* profile = input_profile_for(input, choices->guid.c_str());
    for (uint32_t r = 0; r < ROLE_COUNT; r++)
    {
        InputSource source = choices->role_sources[r];
        InputBindingOverride change = {};
        uint32_t count = 0;
        if (source.type != InputSourceType::none)
        {
            change.sources[count++] = source;
        }
        else if (!ROLES[r].optional)
        {
            continue;   // skipped: the default stays
        }
        InputAction targets[2] = {ROLES[r].action, ROLES[r].also};
        for (uint32_t t = 0; t < 2 && targets[t] != InputAction::count; t++)
        {
            change.action = targets[t];
            bool found = false;
            for (size_t o = 0; o < profile->overrides.size() && !found; o++)
            {
                if (profile->overrides[o].action == targets[t])
                {
                    profile->overrides[o] = change;
                    found = true;
                }
            }
            if (!found)
            {
                profile->overrides.push_back(change);
            }
            for (size_t c = 0; c < input->controllers.size(); c++)
            {
                if (input_controller_profile_id(input, static_cast<uint32_t>(c)) != choices->guid)
                {
                    continue;
                }
                input_unbind_all(&input->controllers[c].bindings, targets[t]);
                for (uint32_t s = 0; s < count; s++)
                {
                    input_bind(&input->controllers[c].bindings, targets[t], change.sources[s]);
                }
            }
        }
    }
}

void map_result_apply(const MapChoices* choices, InputSystem* input)
{
    InputProfile* profile = input_profile_for(input, choices->guid.c_str());
    if (!choices->pending_mapping.empty())
    {
        profile->sdl_mapping = choices->pending_mapping;
    }
    if (!choices->skip_type)
    {
        profile->appearance = choices->layout;
        profile->hotkey_mode = choices->hotkey_mode;
        for (size_t c = 0; c < input->controllers.size(); c++)
        {
            if (input_controller_profile_id(input, static_cast<uint32_t>(c)) == choices->guid)
            {
                input->controllers[c].hotkey_mode = choices->hotkey_mode;
            }
        }
    }
    if (choices->roles_done)
    {
        apply_roles(choices, input);
    }
    if (choices->shoulders_mapped)
    {
        // misc5 / misc6 as the extra shoulders: named so (unless named already).
        std::string* l4 = &profile->button_labels[static_cast<uint32_t>(InputButton::misc5)];
        std::string* r4 = &profile->button_labels[static_cast<uint32_t>(InputButton::misc6)];
        *l4 = l4->empty() ? choices->l4_label : *l4;
        *r4 = r4->empty() ? choices->r4_label : *r4;
    }
}

bool map_result_not_now(const char* guid, InputSystem* input)
{
    InputProfile* profile = input_profile_for(input, guid);
    if (profile->appearance.empty())
    {
        profile->appearance = "none";   // asked: not again
        return true;
    }
    return false;
}

#pragma once

// What a finished MAP CONTROLLER keeps, with no GUI: the wizard's choices
// written into the controller's profile (and into the controllers that use
// it), and what NOT NOW leaves behind. The window (map_window.h) keeps its
// pages and collects what the user chose into a MapChoices; the text it
// names L4 / R4 with comes from it, the profile gets it as given.
//
//   - The SDL mapping the wizard made (STEP 2) goes to the profile; SDL itself
//     takes it from there.
//   - STEP 1's type and hotkey mode (unless skipped): the profile's appearance
//     and hotkey mode, and the hotkey mode of its controllers.
//   - STEP 3's buttons as the profile's binding overrides (and the bindings of
//     its controllers): each role gets the button pressed for it and nothing
//     else; a skipped one keeps its default, a skipped optional one is unbound.
//   - STEP 4's L4 / R4 (misc5 / misc6) are named, unless named already.

#include <cstdint>
#include <string>

#include "input_bindings.h"

// STEP 3: the actions each role binds, in the order asked.
struct MapRole
{
    InputAction action;
    InputAction also;       // the same button goes here too (count = nothing more)
    bool        optional;   // a pad may not have it (shoulders for the pages)
};

constexpr uint32_t MAP_RESULT_ROLES_MAX = 16;
constexpr uint32_t MAP_RESULT_ROLE_COUNT = 11;

// The role (nullptr past MAP_RESULT_ROLE_COUNT).
const MapRole* map_result_role(uint32_t role);

// What the wizard chose.
struct MapChoices
{
    std::string     guid;                    // the controller's profile
    std::string     pending_mapping;         // the SDL mapping made ("" = SDL's stays)
    bool            skip_type = false;       // STEP 1 skipped: its type and hotkey mode stay
    std::string     layout = "Generic/generic";   // STEP 1's pick (an InputLayout id)
    InputHotkeyMode hotkey_mode = InputHotkeyMode::hold;
    bool            roles_done = false;      // STEP 3 done (not skipped)
    InputSource     role_sources[MAP_RESULT_ROLES_MAX] = {};   // per map_result_role()
    bool            shoulders_mapped = false;   // L4 / R4 mapped as the extra shoulders
    std::string     l4_label;                // what to name them
    std::string     r4_label;
};

// FINISH: the profile (made if it isn't there) gets what was chosen.
void map_result_apply(const MapChoices* choices, InputSystem* input);

// NOT NOW: the controller is marked as asked, so it isn't offered again.
// True when the profile changed (input.cfg is to be saved).
bool map_result_not_now(const std::string& guid, InputSystem* input);

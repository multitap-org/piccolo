// Checks what a finished MAP CONTROLLER keeps (map_result.h) on an
// InputSystem built here, with no window and no SDL: the mapping going to the
// profile, STEP 1's type and hotkey mode (and a skipped STEP 1 leaving them),
// each of STEP 3's roles (the button pressed for it and nothing else, a skipped
// one keeping its default, a skipped optional one unbound, the main menu's two
// actions), only the controllers of that profile changing, L4 / R4's names
// (not over a name already given), and NOT NOW marking the controller as asked
// once.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "input_devices.h"
#include "map_result.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

struct Rig
{
    InputSystem* input = nullptr;
    uint32_t     pad = 0;            // a gamepad: its controller
    uint32_t     other = 0;          // another gamepad's controller
    std::string  guid = "pad-guid";
};

static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    uint32_t device = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "pad-guid", "Pad");
    uint32_t second = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "other-guid", "Other");
    input_add_controllers_for_device(rig->input, device);
    input_add_controllers_for_device(rig->input, second);
    rig->pad = static_cast<uint32_t>(input_first_controller(rig->input, device));
    rig->other = static_cast<uint32_t>(input_first_controller(rig->input, second));
}

static void rig_destroy(Rig* rig)
{
    delete rig->input;
    rig->input = nullptr;
}

static InputSource button(InputButton which)
{
    InputSource source = {};
    source.type = InputSourceType::button;
    source.code = static_cast<uint16_t>(which);
    return source;
}

static bool is_button(const InputSource* source, InputButton which)
{
    return source->type == InputSourceType::button && source->code == static_cast<uint16_t>(which);
}

// The first source of `action` on a controller's bindings.
static InputSource first_source(Rig* rig, uint32_t controller, InputAction action)
{
    return rig->input->controllers[controller].bindings.sources[static_cast<uint32_t>(action)][0];
}

static const InputBindingOverride* find_override(const InputProfile* profile, InputAction action)
{
    for (size_t o = 0; o < profile->overrides.size(); o++)
    {
        if (profile->overrides[o].action == action)
        {
            return &profile->overrides[o];
        }
    }
    return nullptr;
}

static const InputProfile* find_profile(Rig* rig, const std::string& id)
{
    for (size_t p = 0; p < rig->input->profiles.size(); p++)
    {
        if (rig->input->profiles[p].id == id)
        {
            return &rig->input->profiles[p];
        }
    }
    return nullptr;
}

static void choices_for(Rig* rig, MapChoices* choices)
{
    choices->guid = rig->guid;
    choices->skip_type = true;
}

static void test_roles_table()
{
    check(map_result_role(0) != nullptr && map_result_role(0)->action == InputAction::ui_up, "roles: the first is UP");
    check(map_result_role(MAP_RESULT_ROLE_COUNT - 1) != nullptr &&
              map_result_role(MAP_RESULT_ROLE_COUNT - 1)->action == InputAction::hotkey_quick_menu,
          "roles: the last is the quick menu");
    check(map_result_role(MAP_RESULT_ROLE_COUNT) == nullptr, "roles: none past the end");
    bool menu_also = false;
    for (uint32_t r = 0; r < MAP_RESULT_ROLE_COUNT; r++)
    {
        const MapRole* role = map_result_role(r);
        menu_also = menu_also || (role->action == InputAction::ui_alternate && role->also == InputAction::hotkey_menu);
    }
    check(menu_also, "roles: the main menu also binds the hotkey menu");
}

static void test_type_and_mapping()
{
    Rig rig;
    rig_create(&rig);
    MapChoices choices;
    choices.guid = rig.guid;
    choices.pending_mapping = "pad-guid,Pad,a:b0,";
    choices.layout = "Sony/dualshock";
    choices.hotkey_mode = InputHotkeyMode::one_hotkey;
    map_result_apply(&choices, rig.input);
    const InputProfile* profile = find_profile(&rig, rig.guid);
    check(profile != nullptr, "type: the profile is made");
    check(profile->sdl_mapping == "pad-guid,Pad,a:b0,", "type: the SDL mapping goes to the profile");
    check(profile->appearance == "Sony/dualshock" && profile->hotkey_mode == InputHotkeyMode::one_hotkey,
          "type: appearance and hotkey mode");
    check(rig.input->controllers[rig.pad].hotkey_mode == InputHotkeyMode::one_hotkey,
          "type: its controller's hotkey mode");
    check(rig.input->controllers[rig.other].hotkey_mode == InputHotkeyMode::hold, "type: another pad's stays");
    check(find_profile(&rig, "other-guid") == nullptr, "type: no other profile made");
    check(profile->overrides.empty() && profile->button_labels[static_cast<uint32_t>(InputButton::misc5)].empty(),
          "type: no roles, no labels");

    // STEP 1 skipped: the type stays; SDL's mapping stays when none was made.
    MapChoices skipped;
    skipped.guid = rig.guid;
    skipped.skip_type = true;
    skipped.layout = "Xbox/xbox";
    skipped.hotkey_mode = InputHotkeyMode::stays_on;
    map_result_apply(&skipped, rig.input);
    profile = find_profile(&rig, rig.guid);
    check(profile->appearance == "Sony/dualshock" && profile->hotkey_mode == InputHotkeyMode::one_hotkey &&
              rig.input->controllers[rig.pad].hotkey_mode == InputHotkeyMode::one_hotkey,
          "type: skipped keeps what was there");
    check(profile->sdl_mapping == "pad-guid,Pad,a:b0,", "type: no new mapping keeps the old one");
    rig_destroy(&rig);
}

static void test_roles()
{
    Rig rig;
    rig_create(&rig);
    MapChoices choices;
    choices_for(&rig, &choices);
    choices.roles_done = true;
    // UP, DOWN, LEFT, RIGHT, (page left skipped), (page right: south), ACCEPT, BACK, MENU, MODIFIER, QUICK MENU (skipped)
    choices.role_sources[0] = button(InputButton::dpad_up);
    choices.role_sources[1] = button(InputButton::dpad_down);
    choices.role_sources[2] = button(InputButton::dpad_left);
    choices.role_sources[3] = button(InputButton::dpad_right);
    choices.role_sources[5] = button(InputButton::south);
    choices.role_sources[6] = button(InputButton::east);
    choices.role_sources[7] = button(InputButton::west);
    choices.role_sources[8] = button(InputButton::start);
    choices.role_sources[9] = button(InputButton::back);
    InputSource default_quick = first_source(&rig, rig.pad, InputAction::hotkey_quick_menu);
    map_result_apply(&choices, rig.input);

    const InputProfile* profile = find_profile(&rig, rig.guid);
    const InputBindingOverride* up = find_override(profile, InputAction::ui_up);
    check(up != nullptr && is_button(&up->sources[0], InputButton::dpad_up) && up->sources[1].type == InputSourceType::none,
          "roles: UP's button, nothing else, in the profile");
    InputSource up_source = first_source(&rig, rig.pad, InputAction::ui_up);
    check(is_button(&up_source, InputButton::dpad_up), "roles: and on its controller");
    InputSource accept = first_source(&rig, rig.pad, InputAction::ui_accept);
    check(is_button(&accept, InputButton::east), "roles: ACCEPT");
    InputSource back = first_source(&rig, rig.pad, InputAction::ui_back);
    check(is_button(&back, InputButton::west), "roles: BACK");
    InputSource page_right = first_source(&rig, rig.pad, InputAction::ui_page_right);
    check(is_button(&page_right, InputButton::south), "roles: an optional role's button");
    check(first_source(&rig, rig.pad, InputAction::ui_page_right).type == InputSourceType::button &&
              rig.input->controllers[rig.pad].bindings.sources[static_cast<uint32_t>(InputAction::ui_page_right)][1].type ==
                  InputSourceType::none,
          "roles: only that button");
    const InputBindingOverride* page_left = find_override(profile, InputAction::ui_page_left);
    check(page_left != nullptr && page_left->sources[0].type == InputSourceType::none,
          "roles: a skipped optional role is unbound in the profile");
    check(first_source(&rig, rig.pad, InputAction::ui_page_left).type == InputSourceType::none,
          "roles: and on its controller");
    check(find_override(profile, InputAction::hotkey_quick_menu) == nullptr &&
              first_source(&rig, rig.pad, InputAction::hotkey_quick_menu).code == default_quick.code &&
              first_source(&rig, rig.pad, InputAction::hotkey_quick_menu).type == default_quick.type,
          "roles: a skipped required role keeps its default");
    InputSource menu = first_source(&rig, rig.pad, InputAction::ui_alternate);
    InputSource hotkey_menu = first_source(&rig, rig.pad, InputAction::hotkey_menu);
    check(is_button(&menu, InputButton::start) && is_button(&hotkey_menu, InputButton::start) &&
              find_override(profile, InputAction::ui_alternate) != nullptr &&
              find_override(profile, InputAction::hotkey_menu) != nullptr,
          "roles: the main menu's button goes to both its actions");
    InputSource modifier = first_source(&rig, rig.pad, InputAction::hotkey_enable);
    check(is_button(&modifier, InputButton::back), "roles: the modifier");

    // Another pad's controller is left alone (its default UP is the d-pad's, so ACCEPT tells).
    InputBindingSet defaults = {};
    input_default_bindings_for(input_devices_find_const(&rig.input->devices, rig.input->controllers[rig.other].device_id),
                               &defaults);
    InputSource other_accept = first_source(&rig, rig.other, InputAction::ui_accept);
    InputSource default_accept = defaults.sources[static_cast<uint32_t>(InputAction::ui_accept)][0];
    check(other_accept.type == default_accept.type && other_accept.code == default_accept.code,
          "roles: another controller's bindings are untouched");
    check(find_profile(&rig, "other-guid") == nullptr, "roles: no profile made for another");

    // A second FINISH replaces the override, it doesn't pile up.
    size_t count = profile->overrides.size();
    choices.role_sources[0] = button(InputButton::north);
    map_result_apply(&choices, rig.input);
    profile = find_profile(&rig, rig.guid);
    up = find_override(profile, InputAction::ui_up);
    check(profile->overrides.size() == count && up != nullptr && is_button(&up->sources[0], InputButton::north),
          "roles: again replaces the override");
    up_source = first_source(&rig, rig.pad, InputAction::ui_up);
    check(is_button(&up_source, InputButton::north), "roles: and the controller's binding");

    // STEP 3 skipped: nothing is written.
    Rig other;
    rig_create(&other);
    MapChoices none;
    choices_for(&other, &none);
    none.role_sources[0] = button(InputButton::north);   // (a stale choice from a restart)
    map_result_apply(&none, other.input);
    check(find_profile(&other, other.guid)->overrides.empty(), "roles: not done, nothing written");
    rig_destroy(&other);
    rig_destroy(&rig);
}

static void test_labels()
{
    Rig rig;
    rig_create(&rig);
    MapChoices choices;
    choices_for(&rig, &choices);
    choices.l4_label = "L4";
    choices.r4_label = "R4";
    map_result_apply(&choices, rig.input);
    const InputProfile* profile = find_profile(&rig, rig.guid);
    check(profile->button_labels[static_cast<uint32_t>(InputButton::misc5)].empty(), "labels: not mapped, not named");
    choices.shoulders_mapped = true;
    map_result_apply(&choices, rig.input);
    profile = find_profile(&rig, rig.guid);
    check(profile->button_labels[static_cast<uint32_t>(InputButton::misc5)] == "L4" &&
              profile->button_labels[static_cast<uint32_t>(InputButton::misc6)] == "R4",
          "labels: misc5 / misc6 named L4 / R4");
    InputProfile* edit = input_profile_for(rig.input, rig.guid);
    edit->button_labels[static_cast<uint32_t>(InputButton::misc5)] = "LB2";
    choices.l4_label = "L4 again";
    map_result_apply(&choices, rig.input);
    profile = find_profile(&rig, rig.guid);
    check(profile->button_labels[static_cast<uint32_t>(InputButton::misc5)] == "LB2", "labels: a name already given stays");
    check(profile->button_labels[static_cast<uint32_t>(InputButton::misc6)] == "R4", "labels: the other one as it was");
    rig_destroy(&rig);
}

static void test_not_now()
{
    Rig rig;
    rig_create(&rig);
    check(map_result_not_now(rig.guid, rig.input), "not now: the controller is marked, input.cfg to be saved");
    check(find_profile(&rig, rig.guid)->appearance == "none", "not now: appearance none = asked");
    check(!map_result_not_now(rig.guid, rig.input), "not now: once");
    input_profile_for(rig.input, "mapped")->appearance = "Sony/dualshock";
    check(!map_result_not_now("mapped", rig.input) && find_profile(&rig, "mapped")->appearance == "Sony/dualshock",
          "not now: a controller already typed is left as it was");
    rig_destroy(&rig);
}

int main()
{
    test_roles_table();
    test_type_and_mapping();
    test_roles();
    test_labels();
    test_not_now();
    if (g_failures == 0)
    {
        std::printf("map result: all checks passed\n");
        return 0;
    }
    std::printf("map result: %d checks failed\n", g_failures);
    return 1;
}

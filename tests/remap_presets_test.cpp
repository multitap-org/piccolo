// Checks the remapper's PRESETS (remap_presets.h): the file's format, which
// device each fits, and that applying one changes only what it names, over
// the remap there was. With layouts/ as the argument, the shipped file too.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstring>
#include <string>
#include <vector>

#include "input_bindings.h"
#include "input_devices.h"
#include "remap_edit.h"
#include "remap_presets.h"
#include "test_check.h"

constexpr uint32_t JOYPAD = 1;

static const std::vector<InputAction> DPAD_ONLY = {InputAction::pad_up, InputAction::pad_down, InputAction::pad_left,
                                                   InputAction::pad_right, InputAction::pad_a, InputAction::pad_b};

static InputSource source(const char* text)
{
    InputSource made = {};
    check(input_source_parse(text, &made), text);
    return made;
}

static bool has(const InputSystem* input, uint32_t controller, InputAction action, const char* text, uint32_t count)
{
    InputBindingSet effective = {};
    input_effective_bindings(input, controller, 0, &effective);
    const InputSource* sources = effective.sources[static_cast<uint32_t>(action)];
    bool found = count == 0;
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION && !found; s++)
    {
        found = input_source_equal(sources[s], source(text));
    }
    return found && input_sources_count(sources) == count;
}

static bool in_use(const RemapPreset* preset, const InputSystem* input, uint32_t controller)
{
    InputBindingSet effective = {};
    input_effective_bindings(input, controller, 0, &effective);
    return remap_preset_in_use(preset, &effective);
}

int main(int argc, char** argv)
{
    const char* text =
        "[stick]\nname = STICK\nname.es = PALANCA\nhelp = LINE\n"
        "pad.up = button:dpad_up axis:left_y-\npad.left_y- = none\n"
        "[wrong]\nname = WRONG\npad.up = button:nothing_like_it\n"
        "[hotkey]\nname = HOTKEY\nhotkey.menu = button:south\n"
        "[empty]\nname = EMPTY\n";
    RemapPresets small;
    check(remap_presets_parse(&small, text, std::strlen(text), "test") == 1, "parse: only the one understood that writes something");
    if (small.list.size() != 1)
    {
        return test_result("remap presets");
    }
    const RemapPreset* stick = &small.list[0];
    check(std::strcmp(text_by_language(&stick->name, "es"), "PALANCA") == 0 &&
              std::strcmp(text_by_language(&stick->name, "en"), "STICK") == 0 &&
              std::strcmp(text_by_language(&stick->help, "es"), "LINE") == 0,
          "parse: the name and the line, by language");
    check(remap_preset_fits(stick, &DPAD_ONLY), "fits: what it only unbinds may be missing");
    std::vector<InputAction> buttons = {InputAction::pad_a};
    check(!remap_preset_fits(stick, &buttons), "fits: not a device without a control it binds");

    // Over a remap of the player's: A and B swapped.
    InputSystem* input = new InputSystem{};
    input->core_name = "core";
    input->port_devices[0] = JOYPAD;
    uint32_t device = input_devices_add(&input->devices, InputDeviceKind::gamepad, "pad-guid", "Pad");
    InputBindingSet set = {};
    input_default_bindings_for(input_devices_find_const(&input->devices, device), &set);
    uint32_t controller = input_add_controller(input, device, "Pad", &set);
    input_port_add(input, 0, controller);
    remap_edit_bind_only(input, controller, 0, InputAction::pad_a, source("button:south"));
    remap_edit_bind_only(input, controller, 0, InputAction::pad_b, source("button:east"));
    check(!in_use(stick, input, controller), "in use: not before");
    remap_preset_apply(stick, input, controller, 0);
    check(in_use(stick, input, controller), "in use: after applying it");
    check(has(input, controller, InputAction::pad_up, "axis:left_y-", 2) && has(input, controller, InputAction::pad_left_y_minus, "", 0),
          "apply: what it names");
    check(has(input, controller, InputAction::pad_a, "button:south", 1) && has(input, controller, InputAction::pad_b, "button:east", 1) &&
              has(input, controller, InputAction::pad_down, "button:dpad_down", 1),
          "apply: the rest of the remap stays");
    check(!remap_edit_game_scope(input, controller, 0), "apply: in the remap being edited, the core's");

    if (argc > 1)
    {
        RemapPresets shipped;
        std::string path = std::string(argv[1]) + "/remap_presets.cfg";
        check(remap_presets_load(&shipped, path.c_str()) && shipped.list.size() == 6, "shipped: the six load");
        uint32_t fit = 0;
        for (size_t i = 0; i < shipped.list.size(); i++)
        {
            const RemapPreset* preset = &shipped.list[i];
            check(!preset->name.text.empty() && !preset->name.others.empty() && !preset->help.text.empty() && !preset->help.others.empty(),
                  "shipped: a name and a line, in Spanish too");
            fit += remap_preset_fits(preset, &DPAD_ONLY) ? 1u : 0u;
            remap_preset_apply(preset, input, controller, 0);
            check(in_use(preset, input, controller), "shipped: in use once applied");
        }
        check(fit == 2, "shipped: a pad with no sticks gets the two that make a stick its d-pad");
    }
    delete input;
    return test_result("remap presets");
}

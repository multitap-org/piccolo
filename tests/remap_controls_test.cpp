// Checks what a remap lists and REMAP ALL walks for the core's device on a
// port (remap_controls.h), with no window: a described device (any: a
// joypad, a mouse, a lightgun) gives exactly its parts by the core's names;
// nothing described gives the RetroPad, or a mouse's movement and buttons
// (REMAP ALL only movement, LEFT, RIGHT), or a lightgun's aim and buttons
// (REMAP ALL only aim and TRIGGER).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "piccolo_text.h"
#include "remap_controls.h"
#include "test_check.h"

static void describe(LibretroInputInfo* info, unsigned port, unsigned device, unsigned id, const char* text)
{
    LibretroInputDescriptor* descriptor = &info->descriptors[info->descriptor_count];
    descriptor->port = port;
    descriptor->device = device;
    descriptor->id = id;
    std::snprintf(descriptor->description, sizeof(descriptor->description), "%s", text);
    info->descriptor_count++;
}

static bool has(const std::vector<RemapControl>& controls, InputAction action)
{
    for (size_t i = 0; i < controls.size(); i++)
    {
        if (controls[i].action == action)
        {
            return true;
        }
    }
    return false;
}

int main()
{
    Localization strings;
    check(localization_init(&strings, piccolo_strings_table(), text_id(Str::count)), "the English texts");
    LibretroInputInfo* info = new LibretroInputInfo{};
    std::vector<RemapControl> controls;

    // Nothing described.
    remap_controls_list(info, RETRO_DEVICE_JOYPAD, 0, &strings, &controls);
    check(controls.size() == 24, "joypad, nothing described: the whole RetroPad (16 buttons, 8 stick directions)");
    unsigned snes_mouse = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_MOUSE, 0);
    remap_controls_list(info, snes_mouse, 1, &strings, &controls);
    check(controls.size() == 9 && has(controls, InputAction::mouse_wheel_up) && has(controls, InputAction::mouse_middle),
          "mouse, nothing described: EDIT MAPPING has movement, LEFT, RIGHT, MIDDLE, the wheel");
    remap_controls_walk(info, snes_mouse, 1, &strings, &controls);
    check(controls.size() == 6 && has(controls, InputAction::cursor_left) && has(controls, InputAction::mouse_right) &&
              !has(controls, InputAction::mouse_wheel_up) && !has(controls, InputAction::mouse_middle),
          "mouse, nothing described: REMAP ALL walks movement, LEFT, RIGHT only");
    unsigned scope = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_LIGHTGUN, 0);
    remap_controls_list(info, scope, 1, &strings, &controls);
    check(controls.size() == 11 && has(controls, InputAction::gun_reload), "lightgun, nothing described: aim and seven buttons");
    remap_controls_walk(info, scope, 1, &strings, &controls);
    check(controls.size() == 5 && has(controls, InputAction::mouse_left) && !has(controls, InputAction::gun_start),
          "lightgun, nothing described: REMAP ALL walks aim and TRIGGER");

    // The core describes the SNES Mouse on port 2 (and the joypad on port 1).
    describe(info, 0, RETRO_DEVICE_JOYPAD, RETRO_DEVICE_ID_JOYPAD_B, "B");
    describe(info, 0, RETRO_DEVICE_JOYPAD, RETRO_DEVICE_ID_JOYPAD_Y, "Y");
    describe(info, 1, snes_mouse, RETRO_DEVICE_ID_MOUSE_X, "MOVE");
    describe(info, 1, snes_mouse, RETRO_DEVICE_ID_MOUSE_Y, "MOVE");
    describe(info, 1, snes_mouse, RETRO_DEVICE_ID_MOUSE_LEFT, "LEFT BUTTON");
    describe(info, 1, snes_mouse, RETRO_DEVICE_ID_MOUSE_RIGHT, "RIGHT BUTTON");
    check(remap_controls_described(info, snes_mouse, 1) && !remap_controls_described(info, scope, 2), "described: by port and device");
    remap_controls_list(info, snes_mouse, 1, &strings, &controls);
    check(controls.size() == 6 && !has(controls, InputAction::mouse_wheel_up) && !has(controls, InputAction::mouse_middle),
          "mouse described: exactly its parts (no wheel, no middle)");
    bool named = false;
    for (size_t i = 0; i < controls.size(); i++)
    {
        named = named || (controls[i].action == InputAction::mouse_left && controls[i].label == "LEFT BUTTON");
    }
    check(named, "mouse described: by the core's names");
    std::vector<RemapControl> walked;
    remap_controls_walk(info, snes_mouse, 1, &strings, &walked);
    check(walked.size() == controls.size(), "mouse described: REMAP ALL walks the same parts");
    remap_controls_list(info, RETRO_DEVICE_JOYPAD, 0, &strings, &controls);
    check(controls.size() == 2 && controls[0].label == "B", "joypad described: exactly its buttons, by its names");

    check(remap_controls_mouse_plays(info, snes_mouse, 1) && remap_controls_mouse_plays(info, scope, 1) &&
              !remap_controls_mouse_plays(info, RETRO_DEVICE_JOYPAD, 0),
          "a mouse alone plays the SNES Mouse and a lightgun, not a joypad");

    // A console with a touch screen besides its buttons (the DS).
    describe(info, 0, RETRO_DEVICE_POINTER, RETRO_DEVICE_ID_POINTER_X, "AIM");
    describe(info, 0, RETRO_DEVICE_POINTER, RETRO_DEVICE_ID_POINTER_Y, "AIM");
    describe(info, 0, RETRO_DEVICE_POINTER, RETRO_DEVICE_ID_POINTER_PRESSED, "TOUCH");
    remap_controls_list(info, RETRO_DEVICE_JOYPAD, 0, &strings, &controls);
    check(controls.size() == 7 && has(controls, InputAction::cursor_left) && has(controls, InputAction::cursor_down) &&
              has(controls, InputAction::mouse_left),
          "joypad and pointer described: its buttons, the aim and the touch");

    check(remap_controls_mouse_plays(info, RETRO_DEVICE_JOYPAD, 0) && !remap_controls_mouse_plays(info, RETRO_DEVICE_JOYPAD, 1),
          "... and a mouse alone plays that port");

    delete info;
    return test_result("remap controls");
}

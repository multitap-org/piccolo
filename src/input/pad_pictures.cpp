#include "pad_pictures.h"

#include <cctype>
#include <cstring>

struct PadPictureRow
{
    const char* core;     // the core's short name ("" any)
    const char* device;   // the device on the port as the core names it ("" any joypad); case doesn't matter
    const char* layout;   // layouts/<id>.cfg
};

// The table (docs/pad-pictures.md): first match wins. Confirmed rows first,
// then the safe defaults still "to try".
static const PadPictureRow PAD_PICTURES[] = {
    {"snes9x", "SNES Joypad", "Nintendo/snes"},   // Andrés, 2026-12-04 (X1)
    // To try: two-button pads (d-pad, B, A, SELECT, START).
    {"fceumm", "", "Nintendo/nes"},
    {"nestopia", "", "Nintendo/nes"},
    {"mesen", "", "Nintendo/nes"},
    {"gambatte", "", "Nintendo/nes"},
    {"sameboy", "", "Nintendo/nes"},
    // To try: the six-button pad (Genesis Plus GX names it so; its 3-button pad keeps the RetroPad: no layout yet).
    {"genesis plus gx", "MD Joypad 6 Button", "Sega/genesis6"},
    {"genesis plus gx wide", "MD Joypad 6 Button", "Sega/genesis6"},
};

static bool same_text(const char* a, const char* b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++)
    {
        if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b)))
        {
            return false;
        }
    }
    return *a == *b;
}

const char* pad_picture_layout(const char* core, const char* device_name, bool joypad)
{
    core = core != nullptr ? core : "";
    device_name = device_name != nullptr ? device_name : "";
    for (size_t i = 0; i < sizeof(PAD_PICTURES) / sizeof(PAD_PICTURES[0]); i++)
    {
        const PadPictureRow& row = PAD_PICTURES[i];
        bool core_ok = row.core[0] == '\0' || same_text(row.core, core);
        bool device_ok = row.device[0] == '\0' ? joypad : same_text(row.device, device_name);
        if (core_ok && device_ok)
        {
            return row.layout;
        }
    }
    return nullptr;
}

InputMapControl pad_picture_control(InputAction action, bool* minus)
{
    *minus = false;
    switch (action)
    {
        case InputAction::pad_b:            return InputMapControl::south;
        case InputAction::pad_a:            return InputMapControl::east;
        case InputAction::pad_y:            return InputMapControl::west;
        case InputAction::pad_x:            return InputMapControl::north;
        case InputAction::pad_up:           return InputMapControl::dpad_up;
        case InputAction::pad_down:         return InputMapControl::dpad_down;
        case InputAction::pad_left:         return InputMapControl::dpad_left;
        case InputAction::pad_right:        return InputMapControl::dpad_right;
        case InputAction::pad_l:            return InputMapControl::left_shoulder;
        case InputAction::pad_r:            return InputMapControl::right_shoulder;
        case InputAction::pad_l2:           return InputMapControl::left_trigger;
        case InputAction::pad_r2:           return InputMapControl::right_trigger;
        case InputAction::pad_l3:           return InputMapControl::left_stick;
        case InputAction::pad_r3:           return InputMapControl::right_stick;
        case InputAction::pad_select:       return InputMapControl::back;
        case InputAction::pad_start:        return InputMapControl::start;
        case InputAction::pad_left_x_plus:  return InputMapControl::left_x;
        case InputAction::pad_left_y_plus:  return InputMapControl::left_y;
        case InputAction::pad_right_x_plus: return InputMapControl::right_x;
        case InputAction::pad_right_y_plus: return InputMapControl::right_y;
        case InputAction::pad_left_x_minus:
            *minus = true;
            return InputMapControl::left_x;
        case InputAction::pad_left_y_minus:
            *minus = true;
            return InputMapControl::left_y;
        case InputAction::pad_right_x_minus:
            *minus = true;
            return InputMapControl::right_x;
        case InputAction::pad_right_y_minus:
            *minus = true;
            return InputMapControl::right_y;
        default:
            return InputMapControl::count;
    }
}

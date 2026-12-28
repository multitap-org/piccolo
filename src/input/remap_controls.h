#pragma once

// What a remap lists for the core's device on a port (CONTROLS, the
// remapper's EDIT MAPPING) and what REMAP ALL walks, by the core's own names.
// No GUI.
//
//   - The core describes the device (SET_INPUT_DESCRIPTORS, any device:
//     the joypad and its analog sticks, a mouse, a lightgun, a pointer, their
//     subclasses): exactly those parts, by its names (Andrés, 2026-12-04: the
//     SNES Mouse has no wheel). Both lists are the same. A joypad's has the
//     pointer described on its port too (the DS's touch screen).
//   - It describes nothing: a joypad, the whole RetroPad (buttons and both
//     sticks); a mouse, movement, LEFT, RIGHT, MIDDLE and the wheel, REMAP
//     ALL walking only movement, LEFT and RIGHT; a lightgun, aim and its
//     seven buttons, REMAP ALL walking aim and TRIGGER; a pointer, aim and
//     touch.
//
// A cursor device's movement or aim is the four cursor directions (a stick
// or keys move it); its buttons are the router's mouse and gun actions.

#include <cstdint>
#include <string>
#include <vector>

#include "input_bindings.h"
#include "libretro_input.h"
#include "localization.h"

struct RemapControl
{
    InputAction action;
    std::string label;   // the game's name for it (a direction with its word), or the RetroPad's
};

// The core describes the device on the port (`device`: its id, subclass included).
bool remap_controls_described(const LibretroInputInfo* info, unsigned device, uint32_t port);

// A mouse alone plays it: a mouse, a lightgun or a pointer (the SNES Mouse), or
// a console with a touch screen (the DS). Any other control needs buttons.
bool remap_controls_mouse_plays(const LibretroInputInfo* info, unsigned device, uint32_t port);

// What a remap lists (CONTROLS, EDIT MAPPING).
void remap_controls_list(const LibretroInputInfo* info, unsigned device, uint32_t port, const Localization* strings,
                         std::vector<RemapControl>* controls);

// What REMAP ALL walks, in order.
void remap_controls_walk(const LibretroInputInfo* info, unsigned device, uint32_t port, const Localization* strings,
                         std::vector<RemapControl>* controls);

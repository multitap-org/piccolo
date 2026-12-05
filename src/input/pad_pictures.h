#pragma once

// Which drawing shows a core's emulated controller (piccolo-agents
// docs/pad-pictures.md; Andrés, 2026-12-04: "poco a poco, con lo que vamos
// probando, vamos haciendo una tabla de qué control mostrar para qué control
// de cores"). One table, PAD_PICTURES in pad_pictures.cpp: a core (its short
// name, "" any) and the device it has on the port (as SET_CONTROLLER_INFO
// names it, "" any joypad) give a layout from layouts/ (its parts only: the
// SNES pad has no sticks or triggers). Not listed: the RetroPad drawing.
// Adding a row is the only change a new pairing needs. No GUI.

#include <cstdint>

#include "input_bindings.h"
#include "input_sdl_mapping.h"

// The layout id ("Nintendo/snes") for that core's device, or nullptr (the
// RetroPad drawing: every part). `joypad`: the device is a joypad (rows that
// name no device take only those).
const char* pad_picture_layout(const char* core, const char* device_name, bool joypad);

// Where a RetroPad action is on the drawing (B: the bottom face button, L:
// the left shoulder...), and for a stick direction whether it's pushed left
// or up (*minus). InputMapControl::count: not a RetroPad button or stick.
InputMapControl pad_picture_control(InputAction action, bool* minus);

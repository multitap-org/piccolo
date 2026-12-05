#pragma once

// What the three core_config_*.cpp files share: the includes, the RetroPad
// button names and the remap view's list of controls.

#include "core_config_window.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "input_window.h"
#include "pad_picture.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "remap_edit.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"
#include "settings_view.h"
#include "ui_toolkit.h"

// RetroPad button names when the core gives none (RETRO_DEVICE_ID_JOYPAD order).
static const Str PAD_LABELS[INPUT_PAD_BUTTON_COUNT] = {
    Str::input_action_pad_b, Str::input_action_pad_y, Str::input_action_pad_select, Str::input_action_pad_start,
    Str::input_action_pad_up, Str::input_action_pad_down, Str::input_action_pad_left, Str::input_action_pad_right,
    Str::input_action_pad_a, Str::input_action_pad_x, Str::input_action_pad_l, Str::input_action_pad_r,
    Str::input_action_pad_l2, Str::input_action_pad_r2, Str::input_action_pad_l3, Str::input_action_pad_r3,
};

struct RemapControl
{
    InputAction action;
    std::string label;   // the game's name for it (a stick's with the direction), or the RetroPad's
};

// Where a row's buttons at the right start (core_config_window.cpp; each
// function's comment is at its definition).
void core_config_right_align_at(float x);
void core_config_right_align(float width);

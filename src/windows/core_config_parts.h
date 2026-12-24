#pragma once

// What the three core_config_*.cpp files share: the includes, and where a
// row's buttons go.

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
#include "remap_controls.h"
#include "remap_edit.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"
#include "settings_view.h"
#include "ui_toolkit.h"


// Where a row's buttons at the right start (core_config_window.cpp; each
// function's comment is at its definition).
void core_config_right_align_at(float x);
void core_config_right_align(float width);

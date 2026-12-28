#pragma once

// The core's combos and macros: their names, what the creators edit
// (remapper_widget.h draws them), and saving what they made.
// (core_config_editors.cpp; each function's comment is at its definition.)

#include "core_config_window.h"
#include "remap_controls.h"

// Names as shown
std::string core_config_combo_label(const InputCombo* combo, const std::vector<RemapControl>* controls, const Localization* strings);
std::string core_config_macro_label(const InputMacro* macro, const Localization* strings);

// What a creator edits
void core_config_open_combo_editor(CoreConfigWindow* config, const InputCombo* combo);
void core_config_open_macro_editor(CoreConfigWindow* config, const InputMacro* macro);

// Saving
void core_config_save_combo(CoreConfigWindow* config, InputSystem* input);
void core_config_save_macro(CoreConfigWindow* config, InputSystem* input);

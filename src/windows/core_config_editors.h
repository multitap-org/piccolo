#pragma once

// The combos and macros of CONTROLS' remap view: the combo editor, the macro
// editor (its RECORD is macro_recorder.h's), and saving what they made.
// (core_config_editors.cpp; each function's comment is at its definition.)

#include "core_config_parts.h"

// Names as shown
std::string combo_label(const InputCombo* combo, const std::vector<RemapControl>& controls, const Localization* strings);
std::string macro_label(const InputMacro* macro, const Localization* strings);

// The combo editor
void open_combo_editor(CoreConfigWindow* config, const InputCombo* combo);
// The editors' contents alone (the remapper widget's COMBO / MACRO CREATOR pages).
void draw_combo_editor(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                       float label_width, CoreConfigWindowAction* action);
void draw_macro_editor(CoreConfigWindow* config, const MacroRecorder* recorder, const CoreConfigWindowState* state,
                       const std::vector<RemapControl>& controls, float label_width, CoreConfigWindowAction* action);
void draw_combo_modal(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                      float label_width, CoreConfigWindowAction* action);

// The macro editor
void open_macro_editor(CoreConfigWindow* config, const InputMacro* macro);
void draw_macro_modal(CoreConfigWindow* config, const MacroRecorder* recorder, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                      float label_width, CoreConfigWindowAction* action);

// Saving
void save_combo(CoreConfigWindow* config, InputSystem* input);
void save_macro(CoreConfigWindow* config, InputSystem* input);

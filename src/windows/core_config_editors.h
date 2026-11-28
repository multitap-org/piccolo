#pragma once

// The combos and macros of CONTROLS' remap view: the macro recorder (GET
// READY, then the RetroPad changes as steps), the combo editor, the macro
// editor, and saving what they made.
// (core_config_editors.cpp; each function's comment is at its definition.)

#include "core_config_parts.h"

// The macro recorder
void macro_record_finish(CoreConfigWindow* config, InputSystem* input, const LibretroHost* host, uint64_t now_ms);
void macro_record_cancel(CoreConfigWindow* config, InputSystem* input);
void macro_record_run(CoreConfigWindow* config, InputSystem* input, const LibretroHost* host, uint64_t now_ms);

// Names as shown
std::string combo_label(const InputCombo* combo, const std::vector<RemapControl>& controls, const Localization* strings);
std::string macro_label(const InputMacro* macro, const Localization* strings);

// The combo editor
void open_combo_editor(CoreConfigWindow* config, const InputCombo* combo);
void draw_combo_modal(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                      float label_width, CoreConfigWindowAction* action);

// The macro editor
void open_macro_editor(CoreConfigWindow* config, const InputMacro* macro);
void draw_macro_modal(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                      float label_width, CoreConfigWindowAction* action);

// Saving
void save_combo(CoreConfigWindow* config, InputSystem* input);
void save_macro(CoreConfigWindow* config, InputSystem* input);

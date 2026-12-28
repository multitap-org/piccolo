// The core's combos and macros: their names, what the creators edit, and
// saving what they made.

#include "core_config_editors.h"

#include <cstdio>

#include "piccolo_text.h"

// --- Names as shown ---------------------------------------------------------

// RetroPad button names when the core gives none (RETRO_DEVICE_ID_JOYPAD order).
static const Str PAD_LABELS[INPUT_PAD_BUTTON_COUNT] = {
    Str::input_action_pad_b, Str::input_action_pad_y, Str::input_action_pad_select, Str::input_action_pad_start,
    Str::input_action_pad_up, Str::input_action_pad_down, Str::input_action_pad_left, Str::input_action_pad_right,
    Str::input_action_pad_a, Str::input_action_pad_x, Str::input_action_pad_l, Str::input_action_pad_r,
    Str::input_action_pad_l2, Str::input_action_pad_r2, Str::input_action_pad_l3, Str::input_action_pad_r3,
};

// The name of a RetroPad button in this game (its descriptor), else the RetroPad's.
static std::string button_label(uint32_t button, const std::vector<RemapControl>* controls, const Localization* strings)
{
    for (size_t i = 0; i < controls->size(); i++)
    {
        if (static_cast<uint32_t>((*controls)[i].action) == button)
        {
            return (*controls)[i].label;
        }
    }
    return piccolo_text(strings, PAD_LABELS[button]);
}

// RetroPad buttons as text ("A + B"): the names of this game's controls, or
// the RetroPad's own when `controls` is nullptr. Nothing pressed is "".
static std::string buttons_text(uint32_t buttons, const std::vector<RemapControl>* controls, const Localization* strings)
{
    std::string text;
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        if ((buttons & (1u << b)) != 0)
        {
            text += text.empty() ? "" : " + ";
            text += controls != nullptr ? button_label(b, controls, strings) : std::string(piccolo_text(strings, PAD_LABELS[b]));
        }
    }
    return text;
}

// A combo as shown: its name, else its buttons ("A + B").
std::string core_config_combo_label(const InputCombo* combo, const std::vector<RemapControl>* controls, const Localization* strings)
{
    if (!combo->name.empty())
    {
        return combo->name;
    }
    return buttons_text(combo->buttons, controls, strings);
}

// A macro as shown: its name, else its steps ("DOWN, DOWN + RIGHT, RIGHT + A").
std::string core_config_macro_label(const InputMacro* macro, const Localization* strings)
{
    if (!macro->name.empty())
    {
        return macro->name;
    }
    std::string text;
    for (size_t s = 0; s < macro->steps.size(); s++)
    {
        if (macro->steps[s].buttons == 0)
        {
            continue;
        }
        text += text.empty() ? "" : ", ";
        text += buttons_text(macro->steps[s].buttons, nullptr, strings);
    }
    return text;
}

// --- The combo editor -------------------------------------------------------

// Opens the combo editor over `combo`'s name and buttons (nullptr: a new
// one, empty). From a combo's EDIT and from NEW COMBO.
void core_config_open_combo_editor(CoreConfigWindow* config, const InputCombo* combo)
{
    config->combo_editing = true;
    config->combo_edit_id = combo != nullptr ? combo->id : std::string();
    std::snprintf(config->combo_edit_name, sizeof(config->combo_edit_name), "%s", combo != nullptr ? combo->name.c_str() : "");
    config->combo_edit_buttons = combo != nullptr ? combo->buttons : 0;
}

// --- The macro editor -------------------------------------------------------

// Opens the macro editor over `macro`'s name, steps and REPEAT (nullptr: a
// new one, empty). From a macro's EDIT and from NEW MACRO.
void core_config_open_macro_editor(CoreConfigWindow* config, const InputMacro* macro)
{
    config->macro_editing = true;
    config->macro_edit_id = macro != nullptr ? macro->id : std::string();
    std::snprintf(config->macro_edit_name, sizeof(config->macro_edit_name), "%s", macro != nullptr ? macro->name.c_str() : "");
    config->macro_edit_steps = macro != nullptr ? macro->steps : std::vector<InputMacroStep>();
    config->macro_edit_repeat = macro != nullptr && macro->repeat;
    config->macro_edit_selected = -1;
}

// --- Saving -----------------------------------------------------------------

// A name as typed, without the spaces around it.
static std::string trimmed(const char* text)
{
    std::string name = text;
    size_t first = name.find_first_not_of(' ');
    size_t last = name.find_last_not_of(' ');
    return first != std::string::npos ? name.substr(first, last - first + 1) : std::string();
}

// The combo editor's SAVE: the combo it edits (or a new one) gets its name
// and buttons.
void core_config_save_combo(CoreConfigWindow* config, InputSystem* input)
{
    std::string name = trimmed(config->combo_edit_name);
    InputCombo* combo = nullptr;
    for (size_t c = 0; c < input->combos.size() && !config->combo_edit_id.empty(); c++)
    {
        if (input->combos[c].core == input->core_name && input->combos[c].id == config->combo_edit_id)
        {
            combo = &input->combos[c];
        }
    }
    if (combo == nullptr)
    {
        combo = input_combo_add(input, input->core_name.c_str(), name.c_str(), config->combo_edit_buttons);
    }
    combo->name = name;
    combo->buttons = config->combo_edit_buttons;
    config->input_dirty = true;
}

// The macro editor's SAVE: the macro it edits (or a new one) gets its name,
// steps and REPEAT WHILE HELD.
void core_config_save_macro(CoreConfigWindow* config, InputSystem* input)
{
    std::string name = trimmed(config->macro_edit_name);
    InputMacro* macro = nullptr;
    for (size_t m = 0; m < input->macros.size() && !config->macro_edit_id.empty(); m++)
    {
        if (input->macros[m].core == input->core_name && input->macros[m].id == config->macro_edit_id)
        {
            macro = &input->macros[m];
        }
    }
    if (macro == nullptr)
    {
        macro = input_macro_add(input, input->core_name.c_str(), name.c_str());
    }
    macro->name = name;
    macro->steps = config->macro_edit_steps;
    macro->repeat = config->macro_edit_repeat;
    config->input_dirty = true;
}

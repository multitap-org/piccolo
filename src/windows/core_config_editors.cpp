// The combos and macros of CONTROLS' remap view: the combo editor, the macro
// editor (its RECORD is macro_recorder.h's), and saving what they made.

#include "core_config_editors.h"

#include "macro_steps.h"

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

// The buttons the core takes on the port (its descriptors, each once), else
// the whole RetroPad: what the creators offer (Andrés, 2026-12-04).
static bool offered(uint32_t button, const std::vector<RemapControl>* controls)
{
    bool any = false;
    for (size_t i = 0; i < controls->size(); i++)
    {
        any = any || static_cast<uint32_t>((*controls)[i].action) < INPUT_PAD_BUTTON_COUNT;
    }
    if (!any)
    {
        return true;
    }
    for (size_t i = 0; i < controls->size(); i++)
    {
        if (static_cast<uint32_t>((*controls)[i].action) == button)
        {
            return true;
        }
    }
    return false;
}

// --- What both editors have ---------------------------------------------------

// The NAME line: its label, and the field (in `buffer`, `size` bytes) at `label_width`.
static void draw_name_field(const char* id, char* buffer, size_t size, float label_width, const Localization* strings)
{
    retro_ui_label(piccolo_text(strings, Str::remap_combo_name));
    retro_ui_same_line_at(label_width);
    RetroUiEditField name_field = {};
    name_field.hint = piccolo_text(strings, Str::remap_combo_name_hint);
    retro_ui_edit_field(id, buffer, size, &name_field);
}

// The row under an editor: SAVE (when `can_save`), DELETE (only when `can_delete`:
// the item exists) and CANCEL. SAVE and DELETE set `save` / `remove` and close the
// editor (`*editing`); `delete_help` is DELETE's tooltip.
static void draw_editor_buttons(bool can_save, bool can_delete, CoreConfigPress save, CoreConfigPress remove, Str delete_help,
                                bool* editing, const Localization* strings, CoreConfigWindowAction* action)
{
    retro_ui_begin_disabled(!can_save);
    if (retro_ui_button(piccolo_text(strings, Str::remap_combo_save)))
    {
        action->press = save;
        *editing = false;
    }
    retro_ui_end_disabled();
    if (can_delete)
    {
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::remap_combo_delete)))
        {
            action->press = remove;
            *editing = false;
        }
        retro_ui_item_tooltip(piccolo_text(strings, delete_help));
    }
    retro_ui_same_line();
    if (retro_ui_button(piccolo_text(strings, Str::map_cancel)))
    {
        *editing = false;
    }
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

// Making or changing a combo (in its modal): its NAME (optional) and its
// buttons. SAVE and DELETE close it here and are done by
// core_config_window_apply (what it edits stays in the window).
static void draw_combo_editor(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>* controls,
                       float label_width, CoreConfigWindowAction* action)
{
    const Localization* strings = state->strings;
    draw_name_field("combo_name", config->combo_edit_name, sizeof(config->combo_edit_name), label_width, strings);
    // The buttons this game has (each once), else the whole RetroPad.
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        if (!offered(b, controls))
        {
            continue;
        }
        retro_ui_push_index(b);
        bool on = (config->combo_edit_buttons & (1u << b)) != 0;
        if (retro_ui_checkbox(button_label(b, controls, strings).c_str(), &on))
        {
            config->combo_edit_buttons = static_cast<uint16_t>(on ? (config->combo_edit_buttons | (1u << b))
                                                                : (config->combo_edit_buttons & ~(1u << b)));
        }
        retro_ui_pop_id();
    }
    draw_editor_buttons(config->combo_edit_buttons != 0, !config->combo_edit_id.empty(), CoreConfigPress::combo_save,
                        CoreConfigPress::combo_delete, Str::remap_combo_delete_help, &config->combo_editing, strings, action);
}

// The combo editor as a modal over the quick config (B / Escape = CANCEL).
void core_config_draw_combo_modal(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>* controls,
                      float label_width, CoreConfigWindowAction* action)
{
    RetroUiModal modal = {};
    modal.id = "combo_editor";
    modal.title = piccolo_text(state->strings, Str::remap_combos);
    modal.width_share = 0.45f;
    if (retro_ui_begin_modal(&modal, config->combo_editing))
    {
        if (retro_ui_modal_escape_pressed())
        {
            config->combo_editing = false;   // (a pad's CANCEL sends Escape while a popup is up)
        }
        else
        {
            draw_combo_editor(config, state, controls, label_width, action);
        }
        if (!config->combo_editing)
        {
            retro_ui_close_modal();
        }
        retro_ui_end_modal();
    }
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

// A frame count field (1 .. 9999).
static bool frames_field(const char* id, int32_t* value, float width)
{
    retro_ui_next_width(width);
    bool changed = retro_ui_number_field_steps(id, value, 1, 10);
    *value = *value < 1 ? 1 : (*value > MACRO_FRAMES_MAX ? MACRO_FRAMES_MAX : *value);
    return changed;
}

// Making or changing a macro (in its modal): NAME, REPEAT WHILE HELD, its
// steps (frames, EDIT for its buttons, move, remove), + STEP, + PAUSE,
// RECORD, CHANGE STEPS / PAUSES TO. The steps being edited are the window's
// own; RECORD, STOP, SAVE and DELETE are done by core_config_window_apply.
static void draw_macro_editor(CoreConfigWindow* config, const MacroRecorder* recorder, const CoreConfigWindowState* state,
                       const std::vector<RemapControl>* controls, float label_width, CoreConfigWindowAction* action)
{
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    std::vector<InputMacroStep>* steps = &config->macro_edit_steps;
    float frames_width = retro_ui_number_field_width("9999");
    if (recorder->state != MacroRecording::off)
    {
        // Recording: only what it's doing, and STOP.
        char text[160] = {};
        if (recorder->state == MacroRecording::getting_ready)
        {
            uint64_t left = macro_recorder_seconds_left(recorder, state->now_ms);
            std::snprintf(text, sizeof(text), "%s %u", piccolo_text(strings, Str::remap_macro_get_ready), static_cast<unsigned>(left));
        }
        else
        {
            std::snprintf(text, sizeof(text), "%s (%s)", piccolo_text(strings, Str::remap_macro_recording),
                          input_controller_label(input, config->remap_controller).c_str());
        }
        retro_ui_push_section_text();
        retro_ui_text(text);
        retro_ui_pop_section_text();
        if (retro_ui_button(piccolo_text(strings, Str::remap_macro_stop)))
        {
            action->press = CoreConfigPress::macro_stop;
        }
        return;
    }
    draw_name_field("macro_name", config->macro_edit_name, sizeof(config->macro_edit_name), label_width, strings);
    retro_ui_checkbox(piccolo_text(strings, Str::remap_macro_repeat), &config->macro_edit_repeat);
    retro_ui_item_tooltip(piccolo_text(strings, Str::remap_macro_repeat_help));

    retro_ui_separator_text(piccolo_text(strings, Str::remap_macro_steps));
    // Each step (Andrés, 2026-12-04): EDIT (its buttons, the core's), its
    // FRAMES, + STEP and + PAUSE right after it, DELETE, MOVE up / down.
    const char* edit = piccolo_text(strings, Str::remap_combo_edit);
    const char* add_step = piccolo_text(strings, Str::remap_macro_add_step);
    const char* add_pause = piccolo_text(strings, Str::remap_macro_add_pause);
    const char* remove_text = piccolo_text(strings, Str::remap_macro_delete_step);
    float spacing = retro_ui_item_spacing();
    float row_buttons = frames_width + retro_ui_button_width(edit) + retro_ui_button_width(add_step) +
                        retro_ui_button_width(add_pause) + retro_ui_button_width(remove_text) + retro_ui_line_height() * 2.0f +
                        spacing * 6.0f;
    int32_t remove = -1;
    int32_t move_from = -1;
    bool move_up = false;
    int32_t add_after = -1;
    bool add_is_pause = false;
    for (size_t i = 0; i < steps->size(); i++)
    {
        InputMacroStep* step = &(*steps)[i];
        retro_ui_push_index(static_cast<uint32_t>(i));
        std::string text = buttons_text(step->buttons, controls, strings);
        bool selected = config->macro_edit_selected == static_cast<int32_t>(i);
        if (selected)
        {
            retro_ui_push_section_text();
        }
        char line[300] = {};
        std::snprintf(line, sizeof(line), "%u  %s", static_cast<unsigned>(i + 1),
                      text.empty() ? piccolo_text(strings, Str::remap_macro_pause) : text.c_str());
        retro_ui_label(line);
        if (selected)
        {
            retro_ui_pop_section_text();
        }
        core_config_right_align(row_buttons);
        if (retro_ui_button(edit))
        {
            config->macro_edit_selected = selected ? -1 : static_cast<int32_t>(i);
        }
        retro_ui_same_line();
        int32_t frames = step->frames;
        frames_field("frames", &frames, frames_width);
        retro_ui_item_tooltip(piccolo_text(strings, Str::remap_macro_frames_help));
        macro_steps_set_frames(steps, static_cast<uint32_t>(i), frames, MACRO_FRAMES_MAX);
        retro_ui_same_line();
        if (retro_ui_button(add_step))
        {
            add_after = static_cast<int32_t>(i);
            add_is_pause = false;
        }
        retro_ui_same_line();
        if (retro_ui_button(add_pause))
        {
            add_after = static_cast<int32_t>(i);
            add_is_pause = true;
        }
        retro_ui_same_line();
        if (retro_ui_button(remove_text))
        {
            remove = static_cast<int32_t>(i);
        }
        retro_ui_same_line();
        retro_ui_begin_disabled(i == 0);
        if (retro_ui_move_button("up", true))
        {
            move_from = static_cast<int32_t>(i);
            move_up = true;
        }
        retro_ui_end_disabled();
        retro_ui_same_line();
        retro_ui_begin_disabled(i + 1 >= steps->size());
        if (retro_ui_move_button("down", false))
        {
            move_from = static_cast<int32_t>(i);
            move_up = false;
        }
        retro_ui_end_disabled();
        if (selected)
        {
            // Its buttons (only the core's, by the game's names), indented under it.
            retro_ui_indent_by(label_width * 0.5f);
            for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
            {
                if (!offered(b, controls))
                {
                    continue;
                }
                retro_ui_push_index(100 + b);
                bool on = (step->buttons & (1u << b)) != 0;
                if (retro_ui_checkbox(button_label(b, controls, strings).c_str(), &on))
                {
                    step->buttons = static_cast<uint16_t>(on ? (step->buttons | (1u << b)) : (step->buttons & ~(1u << b)));
                }
                retro_ui_pop_id();
            }
            retro_ui_unindent_by(label_width * 0.5f);
        }
        retro_ui_pop_id();
    }
    if (move_from >= 0)
    {
        uint32_t to = macro_steps_move(steps, static_cast<uint32_t>(move_from), move_up);
        if (config->macro_edit_selected == move_from)
        {
            config->macro_edit_selected = static_cast<int32_t>(to);
        }
        else if (config->macro_edit_selected == static_cast<int32_t>(to))
        {
            config->macro_edit_selected = move_from;
        }
    }
    if (remove >= 0)
    {
        macro_steps_delete(steps, static_cast<uint32_t>(remove));
        config->macro_edit_selected = macro_steps_after_delete(config->macro_edit_selected, static_cast<uint32_t>(remove));
    }
    if (add_after >= 0)
    {
        uint16_t frames = static_cast<uint16_t>(add_is_pause ? config->macro_change_pauses : config->macro_change_steps);
        uint32_t added = macro_steps_add(steps, add_after, frames);
        if (!add_is_pause)
        {
            config->macro_edit_selected = static_cast<int32_t>(added);   // its buttons next
        }
        else if (config->macro_edit_selected > add_after)
        {
            config->macro_edit_selected++;
        }
    }
    if (retro_ui_button(piccolo_text(strings, Str::remap_macro_add_step)))
    {
        InputMacroStep step = {};
        step.frames = static_cast<uint16_t>(config->macro_change_steps);
        steps->push_back(step);
        config->macro_edit_selected = static_cast<int32_t>(steps->size() - 1);   // its buttons next
    }
    retro_ui_same_line();
    if (retro_ui_button(piccolo_text(strings, Str::remap_macro_add_pause)))
    {
        InputMacroStep pause = {};
        pause.frames = static_cast<uint16_t>(config->macro_change_pauses);
        steps->push_back(pause);
    }
    retro_ui_same_line();
    if (retro_ui_button(piccolo_text(strings, Str::remap_macro_record)))
    {
        action->press = CoreConfigPress::macro_record;
    }
    retro_ui_item_tooltip(piccolo_text(strings, Str::remap_macro_record_help));

    // Every step, or every pause, to one length.
    const char* apply = piccolo_text(strings, Str::remap_macro_apply);
    for (int kind = 0; kind < 2; kind++)
    {
        retro_ui_push_index(static_cast<uint32_t>(200 + kind));
        retro_ui_label(piccolo_text(strings, kind == 0 ? Str::remap_macro_change_steps : Str::remap_macro_change_pauses));
        // (Its field under the steps' frames.)
        core_config_right_align(row_buttons);
        int32_t* value = kind == 0 ? &config->macro_change_steps : &config->macro_change_pauses;
        frames_field("to", value, frames_width);
        retro_ui_same_line();
        if (retro_ui_button(apply))
        {
            for (size_t i = 0; i < steps->size(); i++)
            {
                bool pause = (*steps)[i].buttons == 0;
                if (pause == (kind == 1))
                {
                    (*steps)[i].frames = static_cast<uint16_t>(*value);
                }
            }
        }
        retro_ui_pop_id();
    }

    retro_ui_spacing();
    bool playable = false;
    for (size_t i = 0; i < steps->size(); i++)
    {
        playable = playable || (*steps)[i].buttons != 0;
    }
    draw_editor_buttons(playable, !config->macro_edit_id.empty(), CoreConfigPress::macro_save, CoreConfigPress::macro_delete,
                        Str::remap_macro_delete_help, &config->macro_editing, strings, action);
}

// The macro editor as a modal (B / Escape = CANCEL; while recording, it
// stops that only). A recording left when it closes is cancelled by
// core_config_window_apply.
void core_config_draw_macro_modal(CoreConfigWindow* config, const MacroRecorder* recorder, const CoreConfigWindowState* state, const std::vector<RemapControl>* controls,
                      float label_width, CoreConfigWindowAction* action)
{
    RetroUiModal modal = {};
    modal.id = "macro_editor";
    modal.title = piccolo_text(state->strings, Str::remap_macros);
    modal.width_share = 0.55f;
    if (retro_ui_begin_modal(&modal, config->macro_editing))
    {
        if (retro_ui_modal_escape_pressed())
        {
            if (recorder->state != MacroRecording::off)
            {
                action->press = CoreConfigPress::macro_cancel_record;
            }
            else
            {
                config->macro_editing = false;
            }
        }
        else
        {
            draw_macro_editor(config, recorder, state, controls, label_width, action);
        }
        if (!config->macro_editing)
        {
            retro_ui_close_modal();
        }
        retro_ui_end_modal();
    }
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

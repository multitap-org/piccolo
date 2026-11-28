// The combos and macros of CONTROLS' remap view: the macro recorder (GET
// READY, then the RetroPad changes as steps), the combo editor, the macro
// editor, and saving what they made.

#include "core_config_editors.h"

constexpr uint64_t MACRO_GET_READY_MS = 3000;
constexpr uint64_t MACRO_IDLE_STOP_MS = 1000;   // nothing held this long after a press: done
constexpr uint64_t MACRO_RECORD_MAX_MS = 10000;
constexpr uint16_t MACRO_FRAMES_MAX = 9999;

// --- The macro recorder -----------------------------------------------------

// The recording as steps (frames at the core's rate), replacing the macro's.
void macro_record_finish(CoreConfigWindow* config, InputSystem* input, const LibretroHost* host, uint64_t now_ms)
{
    config->macro_record = 0;
    input->suspended = false;
    std::vector<uint64_t>* times = &config->macro_record_times;
    std::vector<uint16_t>* buttons = &config->macro_record_buttons;
    if (times->empty())
    {
        return;   // nothing was pressed
    }
    times->push_back(now_ms);   // the end of the last change
    buttons->push_back(0);
    double fps = host != nullptr && host->av_info.timing.fps > 1.0 ? host->av_info.timing.fps : 60.0;
    std::vector<InputMacroStep> steps;
    for (size_t i = 0; i + 1 < times->size(); i++)
    {
        uint64_t from = static_cast<uint64_t>(static_cast<double>((*times)[i] - (*times)[0]) * fps / 1000.0 + 0.5);
        uint64_t to = static_cast<uint64_t>(static_cast<double>((*times)[i + 1] - (*times)[0]) * fps / 1000.0 + 0.5);
        if (to <= from)
        {
            continue;   // shorter than a frame
        }
        uint64_t frames = to - from;
        if (!steps.empty() && steps.back().buttons == (*buttons)[i])
        {
            frames += steps.back().frames;
            steps.pop_back();
        }
        InputMacroStep step = {};
        step.buttons = (*buttons)[i];
        step.frames = static_cast<uint16_t>(frames < MACRO_FRAMES_MAX ? frames : MACRO_FRAMES_MAX);
        steps.push_back(step);
    }
    while (!steps.empty() && steps.back().buttons == 0)
    {
        steps.pop_back();   // the wait at the end
    }
    config->macro_edit_steps = steps;
    config->macro_edit_selected = -1;
}

void macro_record_cancel(CoreConfigWindow* config, InputSystem* input)
{
    if (config->macro_record != 0)
    {
        config->macro_record = 0;
        input->suspended = false;
    }
}

// The recorder, a frame: GET READY (the router suspended, so the presses
// only go here), then the controller's RetroPad changes until it rests.
void macro_record_run(CoreConfigWindow* config, InputSystem* input, const LibretroHost* host, uint64_t now_ms)
{
    if (config->macro_record == 0)
    {
        return;
    }
    uint64_t now = now_ms;
    if (config->macro_record == 1)
    {
        if (now - config->macro_record_ms >= MACRO_GET_READY_MS)
        {
            config->macro_record = 2;
            config->macro_record_ms = now;
        }
        return;
    }
    uint16_t held = input_controller_pad_buttons(input, config->remap_controller, config->remap_port);
    uint16_t last = config->macro_record_buttons.empty() ? 0 : config->macro_record_buttons.back();
    if (held != last)
    {
        config->macro_record_times.push_back(now);   // (the first press starts it)
        config->macro_record_buttons.push_back(held);
        config->macro_record_ms = now;
    }
    bool started = !config->macro_record_times.empty();
    if ((started && held == 0 && now - config->macro_record_ms >= MACRO_IDLE_STOP_MS) ||
        (started && now - config->macro_record_times[0] >= MACRO_RECORD_MAX_MS) ||
        (!started && now - config->macro_record_ms >= MACRO_RECORD_MAX_MS))
    {
        macro_record_finish(config, input, host, held == 0 ? config->macro_record_ms : now);
    }
}

// --- Names as shown ---------------------------------------------------------

// The name of a RetroPad button in this game (its descriptor), else the RetroPad's.
static std::string button_label(uint32_t button, const std::vector<RemapControl>& controls, const Localization* strings)
{
    for (size_t i = 0; i < controls.size(); i++)
    {
        if (static_cast<uint32_t>(controls[i].action) == button)
        {
            return controls[i].label;
        }
    }
    return piccolo_text(strings, PAD_LABELS[button]);
}

// A combo as shown: its name, else its buttons ("A + B").
std::string combo_label(const InputCombo* combo, const std::vector<RemapControl>& controls, const Localization* strings)
{
    if (!combo->name.empty())
    {
        return combo->name;
    }
    std::string text;
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        if ((combo->buttons & (1u << b)) != 0)
        {
            text += text.empty() ? "" : " + ";
            text += button_label(b, controls, strings);
        }
    }
    return text;
}

// A macro as shown: its name, else its steps ("DOWN, DOWN + RIGHT, RIGHT + A").
std::string macro_label(const InputMacro* macro, const Localization* strings)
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
        std::string step;
        for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
        {
            if ((macro->steps[s].buttons & (1u << b)) != 0)
            {
                step += step.empty() ? "" : " + ";
                step += piccolo_text(strings, PAD_LABELS[b]);
            }
        }
        text += text.empty() ? "" : ", ";
        text += step;
    }
    return text;
}

// --- The combo editor -------------------------------------------------------

void open_combo_editor(CoreConfigWindow* config, const InputCombo* combo)
{
    config->combo_editing = true;
    config->combo_edit_id = combo != nullptr ? combo->id : std::string();
    std::snprintf(config->combo_edit_name, sizeof(config->combo_edit_name), "%s", combo != nullptr ? combo->name.c_str() : "");
    config->combo_edit_buttons = combo != nullptr ? combo->buttons : 0;
}

// Making or changing a combo (in its modal): its NAME (optional) and its
// buttons. SAVE and DELETE close it here and are done by
// core_config_window_apply (what it edits stays in the window).
static void draw_combo_editor(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                              float label_width, CoreConfigWindowAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_label(piccolo_text(strings, Str::remap_combo_name));
    retro_ui_same_line_at(label_width);
    RetroUiEditField name_field = {};
    name_field.hint = piccolo_text(strings, Str::remap_combo_name_hint);
    retro_ui_edit_field("combo_name", config->combo_edit_name, sizeof(config->combo_edit_name), &name_field);
    // The buttons this game has (each once), else the whole RetroPad.
    bool any = false;
    for (size_t i = 0; i < controls.size(); i++)
    {
        any = any || static_cast<uint32_t>(controls[i].action) < INPUT_PAD_BUTTON_COUNT;
    }
    for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
    {
        bool listed = !any;
        for (size_t i = 0; !listed && i < controls.size(); i++)
        {
            listed = static_cast<uint32_t>(controls[i].action) == b;
        }
        if (!listed)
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
    retro_ui_begin_disabled(config->combo_edit_buttons == 0);
    if (retro_ui_button(piccolo_text(strings, Str::remap_combo_save)))
    {
        action->press = CoreConfigPress::combo_save;
        config->combo_editing = false;
    }
    retro_ui_end_disabled();
    if (!config->combo_edit_id.empty())
    {
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::remap_combo_delete)))
        {
            action->press = CoreConfigPress::combo_delete;
            config->combo_editing = false;
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::remap_combo_delete_help));
    }
    retro_ui_same_line();
    if (retro_ui_button(piccolo_text(strings, Str::map_cancel)))
    {
        config->combo_editing = false;
    }
}

// The combo editor as a modal over the quick config (B / Escape = CANCEL).
void draw_combo_modal(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                      float label_width, CoreConfigWindowAction* action)
{
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiModal modal = {};
    modal.id = "combo_editor";
    modal.title = piccolo_text(state->strings, Str::remap_combos);
    modal.width = static_cast<float>(static_cast<int>(screen_width * 0.45f));
    if (retro_ui_begin_modal(&modal, config->combo_editing))
    {
        if (retro_ui_key_pressed(RetroUiKey::escape, true))
        {
            config->combo_editing = false;   // (B on a gamepad sends Escape while a popup is up)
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

void open_macro_editor(CoreConfigWindow* config, const InputMacro* macro)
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
static void draw_macro_editor(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                              float label_width, CoreConfigWindowAction* action)
{
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    std::vector<InputMacroStep>* steps = &config->macro_edit_steps;
    float frames_width = retro_ui_number_field_width("9999");
    if (config->macro_record != 0)
    {
        config->macro_record_seen = true;
        // Recording: only what it's doing, and STOP.
        char text[160] = {};
        if (config->macro_record == 1)
        {
            uint64_t left = (MACRO_GET_READY_MS - (state->now_ms - config->macro_record_ms) + 999) / 1000;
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
    retro_ui_label(piccolo_text(strings, Str::remap_combo_name));
    retro_ui_same_line_at(label_width);
    RetroUiEditField name_field = {};
    name_field.hint = piccolo_text(strings, Str::remap_combo_name_hint);
    retro_ui_edit_field("macro_name", config->macro_edit_name, sizeof(config->macro_edit_name), &name_field);
    retro_ui_checkbox(piccolo_text(strings, Str::remap_macro_repeat), &config->macro_edit_repeat);
    retro_ui_item_tooltip(piccolo_text(strings, Str::remap_macro_repeat_help));

    retro_ui_separator_text(piccolo_text(strings, Str::remap_macro_steps));
    const char* edit = piccolo_text(strings, Str::remap_combo_edit);
    float spacing = retro_ui_item_spacing();
    // The frames, EDIT, the two arrows (a control's height square each) and X.
    float row_buttons = frames_width + retro_ui_button_width(edit) + retro_ui_button_width("X") +
                        retro_ui_line_height() * 2.0f + spacing * 4.0f;
    int32_t remove = -1;
    int32_t move_from = -1;
    int32_t move_to = -1;
    for (size_t i = 0; i < steps->size(); i++)
    {
        InputMacroStep* step = &(*steps)[i];
        retro_ui_push_index(static_cast<uint32_t>(i));
        std::string text;
        for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
        {
            if ((step->buttons & (1u << b)) != 0)
            {
                text += text.empty() ? "" : " + ";
                text += piccolo_text(strings, PAD_LABELS[b]);
            }
        }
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
        float x = retro_ui_right_edge() - row_buttons;
        retro_ui_same_line_at(x > retro_ui_cursor_x() ? x : 0.0f);
        int32_t frames = step->frames;
        frames_field("frames", &frames, frames_width);
        retro_ui_item_tooltip(piccolo_text(strings, Str::remap_macro_frames_help));
        step->frames = static_cast<uint16_t>(frames);
        retro_ui_same_line();
        if (retro_ui_button(edit))
        {
            config->macro_edit_selected = selected ? -1 : static_cast<int32_t>(i);
        }
        retro_ui_same_line();
        retro_ui_begin_disabled(i == 0);
        if (retro_ui_move_button("up", true))
        {
            move_from = static_cast<int32_t>(i);
            move_to = static_cast<int32_t>(i) - 1;
        }
        retro_ui_end_disabled();
        retro_ui_same_line();
        retro_ui_begin_disabled(i + 1 >= steps->size());
        if (retro_ui_move_button("down", false))
        {
            move_from = static_cast<int32_t>(i);
            move_to = static_cast<int32_t>(i) + 1;
        }
        retro_ui_end_disabled();
        retro_ui_same_line();
        if (retro_ui_button("X"))
        {
            remove = static_cast<int32_t>(i);
        }
        if (selected)
        {
            // Its buttons (the game's names), indented under it.
            retro_ui_indent_by(label_width * 0.5f);
            for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
            {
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
        InputMacroStep moved = (*steps)[static_cast<size_t>(move_from)];
        (*steps)[static_cast<size_t>(move_from)] = (*steps)[static_cast<size_t>(move_to)];
        (*steps)[static_cast<size_t>(move_to)] = moved;
        if (config->macro_edit_selected == move_from)
        {
            config->macro_edit_selected = move_to;
        }
        else if (config->macro_edit_selected == move_to)
        {
            config->macro_edit_selected = move_from;
        }
    }
    if (remove >= 0)
    {
        steps->erase(steps->begin() + remove);
        config->macro_edit_selected = config->macro_edit_selected == remove ? -1
                                    : config->macro_edit_selected > remove ? config->macro_edit_selected - 1
                                                                          : config->macro_edit_selected;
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
        float field_x = retro_ui_right_edge() - row_buttons;
        retro_ui_same_line_at(field_x > retro_ui_cursor_x() ? field_x : 0.0f);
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
    retro_ui_begin_disabled(!playable);
    if (retro_ui_button(piccolo_text(strings, Str::remap_combo_save)))
    {
        action->press = CoreConfigPress::macro_save;
        config->macro_editing = false;
    }
    retro_ui_end_disabled();
    if (!config->macro_edit_id.empty())
    {
        retro_ui_same_line();
        if (retro_ui_button(piccolo_text(strings, Str::remap_combo_delete)))
        {
            action->press = CoreConfigPress::macro_delete;
            config->macro_editing = false;
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::remap_macro_delete_help));
    }
    retro_ui_same_line();
    if (retro_ui_button(piccolo_text(strings, Str::map_cancel)))
    {
        config->macro_editing = false;
    }
}

// The macro editor as a modal (B / Escape = CANCEL; while recording, it
// stops that only). A recording left when it closes is cancelled by
// core_config_window_apply.
void draw_macro_modal(CoreConfigWindow* config, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                      float label_width, CoreConfigWindowAction* action)
{
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiModal modal = {};
    modal.id = "macro_editor";
    modal.title = piccolo_text(state->strings, Str::remap_macros);
    modal.width = static_cast<float>(static_cast<int>(screen_width * 0.55f));
    if (retro_ui_begin_modal(&modal, config->macro_editing))
    {
        if (retro_ui_key_pressed(RetroUiKey::escape, true))
        {
            if (config->macro_record != 0)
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
            draw_macro_editor(config, state, controls, label_width, action);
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
void save_combo(CoreConfigWindow* config, InputSystem* input)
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
        combo = input_combo_add(input, input->core_name.c_str(), name, config->combo_edit_buttons);
    }
    combo->name = name;
    combo->buttons = config->combo_edit_buttons;
    config->input_dirty = true;
}

// The macro editor's SAVE: the macro it edits (or a new one) gets its name,
// steps and REPEAT WHILE HELD.
void save_macro(CoreConfigWindow* config, InputSystem* input)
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
        macro = input_macro_add(input, input->core_name.c_str(), name);
    }
    macro->name = name;
    macro->steps = config->macro_edit_steps;
    macro->repeat = config->macro_edit_repeat;
    config->input_dirty = true;
}

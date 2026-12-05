// CONTROLS' remap view of one port's controller: the controls it lists, the
// remap being edited, the SET and BIND ALL it runs (bind_capture.h's process;
// the target and what it writes are here), and the rows it draws (controls,
// turbo, combos, macros).

#include "core_config_remap.h"

#include "core_config_editors.h"

// --- The controls the remap lists -------------------------------------------

// The RetroPad's stick directions, from pad_left_x_plus on.
static const Str STICK_LABELS[8] = {
    Str::input_action_left_x_plus,  Str::input_action_left_x_minus,  Str::input_action_left_y_plus,
    Str::input_action_left_y_minus, Str::input_action_right_x_plus, Str::input_action_right_x_minus,
    Str::input_action_right_y_plus, Str::input_action_right_y_minus,
};

// The controls of the port's device, by the game's names: its joypad
// descriptors (each button once) and analog ones (each stick axis as its two
// directions: libretro's +Y is down), or the whole RetroPad if it sends none.
static void remap_controls(const LibretroHost* host, const Localization* strings, uint32_t port,
                           std::vector<RemapControl>* controls)
{
    controls->clear();
    bool seen[INPUT_PAD_BUTTON_COUNT] = {};
    bool seen_axis[2][2] = {};   // [left / right stick][x / y]
    uint32_t first_stick = static_cast<uint32_t>(InputAction::pad_left_x_plus);
    for (uint32_t d = 0; host != nullptr && d < host->input_info.descriptor_count; d++)
    {
        const LibretroInputDescriptor* descriptor = &host->input_info.descriptors[d];
        if (descriptor->port != port)
        {
            continue;
        }
        unsigned device = descriptor->device & RETRO_DEVICE_MASK;
        if (device == RETRO_DEVICE_JOYPAD && descriptor->id < INPUT_PAD_BUTTON_COUNT && !seen[descriptor->id])
        {
            seen[descriptor->id] = true;
            RemapControl control = {static_cast<InputAction>(descriptor->id), descriptor->description};
            controls->push_back(control);
        }
        else if (device == RETRO_DEVICE_ANALOG && descriptor->index <= RETRO_DEVICE_INDEX_ANALOG_RIGHT &&
                 descriptor->id <= RETRO_DEVICE_ID_ANALOG_Y && !seen_axis[descriptor->index][descriptor->id])
        {
            seen_axis[descriptor->index][descriptor->id] = true;
            bool x = descriptor->id == RETRO_DEVICE_ID_ANALOG_X;
            uint32_t plus = first_stick + descriptor->index * 4 + descriptor->id * 2;
            RemapControl positive = {static_cast<InputAction>(plus),
                                     std::string(descriptor->description) + " " +
                                         piccolo_text(strings, x ? Str::input_action_pad_right : Str::input_action_pad_down)};
            RemapControl negative = {static_cast<InputAction>(plus + 1),
                                     std::string(descriptor->description) + " " +
                                         piccolo_text(strings, x ? Str::input_action_pad_left : Str::input_action_pad_up)};
            controls->push_back(positive);
            controls->push_back(negative);
        }
    }
    if (controls->empty())
    {
        for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
        {
            RemapControl control = {static_cast<InputAction>(b), piccolo_text(strings, PAD_LABELS[b])};
            controls->push_back(control);
        }
        for (uint32_t s = 0; s < 8; s++)
        {
            RemapControl control = {static_cast<InputAction>(first_stick + s), piccolo_text(strings, STICK_LABELS[s])};
            controls->push_back(control);
        }
    }
}

// The core's name for a lightgun button on the port (its descriptor), or `fallback`.
static std::string lightgun_label(const LibretroHost* host, uint32_t port, unsigned id, const char* fallback)
{
    for (uint32_t d = 0; host != nullptr && d < host->input_info.descriptor_count; d++)
    {
        const LibretroInputDescriptor* descriptor = &host->input_info.descriptors[d];
        if (descriptor->port == port && (descriptor->device & RETRO_DEVICE_MASK) == RETRO_DEVICE_LIGHTGUN &&
            descriptor->id == id && descriptor->description[0] != '\0')
        {
            return descriptor->description;
        }
    }
    return fallback;
}

// A mouse or lightgun port's controls (its own buttons, not the RetroPad's).
static void device_controls(const LibretroHost* host, const Localization* strings, uint32_t port, bool lightgun,
                            std::vector<RemapControl>* controls)
{
    controls->clear();
    static const InputAction AIM[4] = {InputAction::cursor_up, InputAction::cursor_down, InputAction::cursor_left,
                                       InputAction::cursor_right};
    static const Str AIM_LABELS[4] = {Str::input_action_cursor_up, Str::input_action_cursor_down, Str::input_action_cursor_left,
                                      Str::input_action_cursor_right};
    for (uint32_t a = 0; a < 4; a++)
    {
        RemapControl control = {AIM[a], piccolo_text(strings, AIM_LABELS[a])};
        controls->push_back(control);
    }
    if (lightgun)
    {
        struct Gun { InputAction action; unsigned id; Str label; };
        static const Gun GUN[7] = {
            {InputAction::mouse_left, RETRO_DEVICE_ID_LIGHTGUN_TRIGGER, Str::input_action_mouse_left},
            {InputAction::gun_reload, RETRO_DEVICE_ID_LIGHTGUN_RELOAD, Str::input_action_gun_reload},
            {InputAction::gun_aux_a, RETRO_DEVICE_ID_LIGHTGUN_AUX_A, Str::input_action_gun_aux_a},
            {InputAction::gun_aux_b, RETRO_DEVICE_ID_LIGHTGUN_AUX_B, Str::input_action_gun_aux_b},
            {InputAction::gun_aux_c, RETRO_DEVICE_ID_LIGHTGUN_AUX_C, Str::input_action_gun_aux_c},
            {InputAction::gun_start, RETRO_DEVICE_ID_LIGHTGUN_START, Str::input_action_gun_start},
            {InputAction::gun_select, RETRO_DEVICE_ID_LIGHTGUN_SELECT, Str::input_action_gun_select},
        };
        for (uint32_t g = 0; g < 7; g++)
        {
            RemapControl control = {GUN[g].action, lightgun_label(host, port, GUN[g].id, piccolo_text(strings, GUN[g].label))};
            controls->push_back(control);
        }
        return;
    }
    static const InputAction MOUSE[5] = {InputAction::mouse_left, InputAction::mouse_right, InputAction::mouse_middle,
                                         InputAction::mouse_wheel_up, InputAction::mouse_wheel_down};
    static const Str MOUSE_LABELS[5] = {Str::input_action_mouse_left, Str::input_action_mouse_right,
                                        Str::input_action_mouse_middle, Str::input_action_mouse_wheel_up,
                                        Str::input_action_mouse_wheel_down};
    for (uint32_t m = 0; m < 5; m++)
    {
        RemapControl control = {MOUSE[m], piccolo_text(strings, MOUSE_LABELS[m])};
        controls->push_back(control);
    }
}

// What the remap view lists: MAPPING's controls (BIND ALL goes through
// these), or a mouse or lightgun port's own.
void remap_view_controls(const CoreConfigWindow* config, const LibretroHost* host, const Localization* strings,
                         std::vector<RemapControl>* controls)
{
    remap_port_controls(host, strings, config->remap_port, controls);
}

// The same for any port (the remapper's wizard).
void remap_port_controls(const LibretroHost* host, const Localization* strings, uint32_t port,
                         std::vector<RemapControl>* controls)
{
    unsigned base = host->port_devices[port] & RETRO_DEVICE_MASK;
    if (base == RETRO_DEVICE_MOUSE || base == RETRO_DEVICE_LIGHTGUN)
    {
        device_controls(host, strings, port, base == RETRO_DEVICE_LIGHTGUN, controls);
    }
    else
    {
        remap_controls(host, strings, port, controls);
    }
}

// --- The remap being edited -------------------------------------------------

// The remap view can show: a game runs, and its controller and port exist.
bool remap_valid(const CoreConfigWindow* config, const InputSystem* input, const LibretroHost* host)
{
    return host != nullptr && host->game_loaded && config->remap_controller < input->controllers.size() &&
           config->remap_port < INPUT_PORT_COUNT;
}

// A combo's binding in what plays now, or nullptr.
static const InputComboBinding* combo_binding_of(const InputCoreProfile* profile, const std::string& combo)
{
    for (size_t k = 0; profile != nullptr && k < profile->combos.size(); k++)
    {
        if (profile->combos[k].combo == combo)
        {
            return &profile->combos[k];
        }
    }
    return nullptr;
}

// The remap being edited: the game's when it has its own, else the core's.
InputCoreProfile* remap_profile(CoreConfigWindow* config, InputSystem* input)
{
    return remap_edit_profile(input, config->remap_controller, config->remap_port);
}

// A combo's binding in the remap being edited (made if it has none).
static InputComboBinding* remap_combo_binding(CoreConfigWindow* config, InputSystem* input, const std::string& combo)
{
    InputCoreProfile* profile = remap_profile(config, input);
    profile->decided = true;
    config->input_dirty = true;
    for (size_t k = 0; k < profile->combos.size(); k++)
    {
        if (profile->combos[k].combo == combo)
        {
            return &profile->combos[k];
        }
    }
    InputComboBinding binding = {};
    binding.combo = combo;
    profile->combos.push_back(binding);
    return &profile->combos.back();
}

// This action's change for the core and device, made from what plays now
// when it has none (switching to custom keeps the rest as it was).
InputBindingOverride* remap_override(CoreConfigWindow* config, InputSystem* input, InputAction action)
{
    config->input_dirty = true;
    return remap_edit_override(input, config->remap_controller, config->remap_port, action);
}

// SCOPE: THIS CORE drops the game's own remap; THIS GAME starts as a copy of
// the core's.
void set_remap_scope(CoreConfigWindow* config, InputSystem* input, bool game_scope)
{
    if (remap_edit_set_scope(input, config->remap_controller, config->remap_port, game_scope))
    {
        config->input_dirty = true;
    }
}

// CLEAR on a combo's row; nothing on it any more: unbound.
void clear_combo_row(CoreConfigWindow* config, InputSystem* input, const std::string& id, uint32_t row)
{
    InputComboBinding* changed = remap_combo_binding(config, input, id);
    input_sources_remove(changed->sources, row);
    if (input_sources_count(changed->sources) == 0)
    {
        // Nothing on it any more: unbound.
        InputCoreProfile* profile = remap_profile(config, input);
        for (size_t k = 0; k < profile->combos.size(); k++)
        {
            if (profile->combos[k].combo == id)
            {
                profile->combos.erase(profile->combos.begin() + static_cast<long>(k));
                break;
            }
        }
    }
}

// --- SET and BIND ALL -------------------------------------------------------

// The captured source becomes this action's binding for the core and device.
// The captured source on `row` (BIND ALL: alone).
static void remap_set(CoreConfigWindow* config, const BindCapture* capture, InputSystem* input, InputAction action,
                      uint32_t row, InputSource source)
{
    if (!config->capture_combo.empty())
    {
        input_sources_set(remap_combo_binding(config, input, config->capture_combo)->sources, row, source);
        return;
    }
    if (config->capture_turbo)
    {
        // TURBO's dedicated input: at the frequency it had (a new one: the default).
        InputSource before = remap_edit_turbo_source(input, config->remap_controller, config->remap_port, action);
        remap_edit_set_turbo(input, config->remap_controller, config->remap_port, action, source, before.turbo);
        config->input_dirty = true;
        return;
    }
    InputBindingOverride* change = remap_override(config, input, action);
    if (capture->all)
    {
        for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
        {
            change->sources[s] = InputSource{};
        }
        row = 0;
    }
    else if (row < INPUT_SOURCES_PER_ACTION)
    {
        source.turbo = change->sources[row].turbo;   // SET again keeps the row's turbo
    }
    input_sources_set(change->sources, row, source);
}

// What BIND ALL goes through, in the list's order: from the first control up
// to (not including) TURBO's.
void remap_bind_all_actions(const std::vector<RemapControl>& controls, std::vector<InputAction>* actions)
{
    actions->clear();
    for (size_t i = 0; i < controls.size() && (i == 0 || controls[i].action != InputAction::pad_turbo); i++)
    {
        actions->push_back(controls[i].action);
    }
}

// SET / + (BIND ALL: see remap_start_bind_all).
void remap_start_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                         InputAction action, uint32_t row)
{
    if (!capture->active)
    {
        config->capture_backup = *remap_profile(config, input);   // a new pass: CANCEL goes back to this
    }
    config->capture_combo.clear();
    config->capture_turbo = false;
    bind_capture_start(capture, input, input->controllers[config->remap_controller].device_id, action, row, now_ms);
}

// SET on TURBO's dedicated row: the next control is the action's turbo input.
void remap_start_turbo_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               InputAction action)
{
    remap_start_capture(config, capture, input, now_ms, action, 0);
    config->capture_turbo = true;
}

// SET / + on a combo's row.
void remap_start_combo_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms,
                               const std::string& combo, uint32_t row)
{
    remap_start_capture(config, capture, input, now_ms, InputAction::count, row);
    config->capture_combo = combo;
}

// Every frame while a SET / BIND ALL waits for a press: when the device
// gives a control, binds it to the action and row waiting, then goes on to
// the next of a BIND ALL (or ends). Called by core_config_window_apply.
void remap_run_capture(CoreConfigWindow* config, BindCapture* capture, InputSystem* input, uint64_t now_ms)
{
    InputSource source = {};
    if (bind_capture_update(capture, input, now_ms, &source) != BindCaptured::source)
    {
        return;
    }
    remap_set(config, capture, input, bind_capture_action(capture), capture->row, source);
    bind_capture_next(capture, input, now_ms);
}

// --- Drawing: SCOPE and CORE DEVICE -----------------------------------------

// CORE DEVICE n [ SNES Joypad v ]: what the core has on the port, from its
// own list (just its name when it lists one). Applied at once and kept per
// core (core_config_window_apply).
void draw_device_combo(const CoreConfigWindowState* state, uint32_t p, float label_width, CoreConfigWindowAction* action)
{
    const LibretroHost* host = state->host;
    const Localization* strings = state->strings;
    if (host == nullptr || !host->game_loaded || p >= host->input_info.port_count)
    {
        return;
    }
    const LibretroPortControllers* types = &host->input_info.ports[p];
    retro_ui_push_index(100 + p);
    char label[96] = {};
    std::snprintf(label, sizeof(label), "%s %u", piccolo_text(strings, Str::quick_menu_device), static_cast<unsigned>(p + 1));
    float start = retro_ui_cursor_x();   // (indented in a section)
    retro_ui_label(label);
    // At least `label_width`, wider if the label (in this language) needs it.
    float needed = start + retro_ui_text_width(label) + retro_ui_item_spacing() * 2.0f;
    retro_ui_same_line_at(needed > label_width ? needed : label_width);
    const char* current = libretro_input_controller_name(&host->input_info, p, host->port_devices[p]);
    if (types->count < 2)
    {
        retro_ui_text(current != nullptr ? current : "RETROPAD");   // nothing to choose
        retro_ui_pop_id();
        return;
    }
    if (retro_ui_begin_choice("device", current != nullptr ? current : "?"))
    {
        for (uint32_t t = 0; t < types->count; t++)
        {
            if (retro_ui_choice_item_repick(t, types->types[t].description, types->types[t].id == host->port_devices[p]))
            {
                action->press = CoreConfigPress::port_device;
                action->port = p;
                action->device = types->types[t].id;
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_pop_id();
}

// SCOPE [ THIS CORE (fbneo) v ]: the remap is the core's, or the game's own
// (THIS GAME starts as a copy of the core's; back to THIS CORE drops it).
static void draw_remap_scope(const CoreConfigWindowState* state, float label_width, CoreConfigWindowAction* action)
{
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    if (input->game_name.empty())
    {
        return;
    }
    const InputCoreProfile* game = state->remap_game;
    char core_label[300] = {};
    char game_label[600] = {};
    std::snprintf(core_label, sizeof(core_label), "%s", piccolo_text(strings, Str::scope_core));
    std::snprintf(game_label, sizeof(game_label), "%s", piccolo_text(strings, Str::scope_game));
    retro_ui_label(piccolo_text(strings, Str::scope));
    retro_ui_item_tooltip(piccolo_text(strings, Str::remap_scope_help));
    retro_ui_same_line_at(label_width);
    if (retro_ui_begin_choice("remap_scope", game != nullptr ? game_label : core_label))
    {
        if (retro_ui_choice_item(0, core_label, game == nullptr) && game != nullptr)
        {
            action->press = CoreConfigPress::remap_scope_core;
        }
        if (retro_ui_choice_item(1, game_label, game != nullptr) && game == nullptr)
        {
            action->press = CoreConfigPress::remap_scope_game;
        }
        retro_ui_end_choice();
    }
}

// --- Drawing: the rows ------------------------------------------------------

// The characters of a UTF-8 text (its bytes that are not continuation bytes).
static uint32_t utf8_chars(const char* text)
{
    uint32_t chars = 0;
    for (const char* c = text; *c != '\0'; c++)
    {
        chars += (static_cast<unsigned char>(*c) & 0xC0u) != 0x80u ? 1u : 0u;
    }
    return chars;
}

// One of the remap's sections: a header that opens it, closing the one
// open before (one at a time). True while it is open.
static bool remap_section(CoreConfigWindow* config, int32_t index, const char* label, const char* summary, Str help,
                          const Localization* strings, uint32_t label_chars)
{
    // The label padded to `label_chars` characters (a fixed-width font), so
    // the counts after the labels line up.
    std::string padded = label;
    uint32_t chars = utf8_chars(label);
    for (; chars < label_chars; chars++)
    {
        padded += ' ';
    }
    char text[256] = {};
    std::snprintf(text, sizeof(text), summary[0] != '\0' ? "%s (%s)" : "%s%s", padded.c_str(), summary);
    char id[32] = {};
    std::snprintf(id, sizeof(id), "section%d", static_cast<int>(index));
    bool open = retro_ui_section_header_open(id, text, config->remap_section == index);
    retro_ui_item_tooltip(piccolo_text(strings, help));
    if (open && config->remap_section != index)
    {
        config->remap_section = index;
    }
    else if (!open && config->remap_section == index)
    {
        config->remap_section = -1;
    }
    return open;
}

// Rows of controls: each with its inputs (one a row), + / SET / CLEAR, and
// for a stick direction the percent of a key or button on it. A row with
// turbo says so.
static void draw_action_rows(CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                             float label_width, CoreConfigWindowAction* action)
{
    const Localization* strings = state->strings;
    const InputDevice* pad = state->remap_pad;
    const char* set = piccolo_text(strings, Str::input_set);
    const char* clear = piccolo_text(strings, Str::input_clear);
    const char* reset = piccolo_text(strings, Str::remap_reset_row);
    const char* add = "+";
    float spacing = retro_ui_item_spacing();
    float row_buttons = retro_ui_button_width(set) + retro_ui_button_width(clear) + spacing;
    float first_buttons = row_buttons + retro_ui_button_width(add) + retro_ui_button_width(reset) + spacing * 2.0f;
    float percent_width = retro_ui_button_width("100%") + retro_ui_line_height();   // the text and the arrow
    for (size_t i = 0; i < controls.size(); i++)
    {
        InputAction input_action = controls[i].action;
        uint32_t index = static_cast<uint32_t>(input_action);
        // Its own inputs (MAPPING's): the turbo ones are TURBO's dedicated rows.
        const InputSource* all = state->remap_effective.sources[index];
        uint32_t total = input_sources_count(all);
        InputSource sources[INPUT_SOURCES_PER_ACTION] = {};
        uint32_t where[INPUT_SOURCES_PER_ACTION] = {};   // each one's place among all of them (SET, CLEAR)
        uint32_t own = 0;
        for (uint32_t s = 0; s < total; s++)
        {
            if (all[s].turbo == 0 || input_action == InputAction::pad_turbo)
            {
                sources[own] = all[s];
                where[own] = s;
                own++;
            }
        }
        bool waiting = capture->active && config->capture_combo.empty() && !config->capture_turbo &&
                       bind_capture_action(capture) == input_action;
        // A stick direction: a key or button on it pushes it a set amount (the percent).
        bool analog = index >= static_cast<uint32_t>(InputAction::pad_left_x_plus) &&
                      index <= static_cast<uint32_t>(InputAction::pad_right_y_minus);
        uint32_t count = own;
        uint32_t rows = count > 0 ? count : 1;
        uint32_t waiting_row = rows;   // the row a SET waits on, among these
        for (uint32_t r = 0; waiting && r < count; r++)
        {
            waiting_row = where[r] == capture->row ? r : waiting_row;
        }
        if (waiting && waiting_row >= rows)
        {
            waiting_row = count;
            rows = count + 1;   // + : the new row, waiting
        }
        retro_ui_push_index(index);
        for (uint32_t r = 0; r < rows; r++)
        {
            retro_ui_push_index(r);
            if (r == 0)
            {
                if (waiting)
                {
                    retro_ui_push_section_text();   // the one being bound stands out
                }
                retro_ui_label_fit(controls[i].label.c_str(), label_width - spacing);
                if (waiting)
                {
                    retro_ui_pop_section_text();
                }
            }
            else
            {
                retro_ui_label("");   // more sources of the same control: no label
            }
            float buttons_x = retro_ui_right_edge() - (r == 0 ? first_buttons : row_buttons);
            InputSource source = r < count ? sources[r] : InputSource{};
            bool digital = source.type == InputSourceType::key || source.type == InputSourceType::button ||
                           source.type == InputSourceType::mouse;
            bool being_set = waiting && waiting_row == r;
            bool show_percent = analog && digital && !being_set;
            float text_end = buttons_x - spacing - (show_percent ? percent_width + spacing : 0.0f);
            retro_ui_same_line_at(label_width);
            if (being_set)
            {
                uint64_t left = bind_capture_seconds_left(capture, state->input, state->now_ms);
                input_window_draw_waiting(pad != nullptr && pad->kind == InputDeviceKind::keyboard, left,
                                          state->hold_progress, strings);
                retro_ui_scroll_here();   // BIND ALL: keep it in view
            }
            else
            {
                InputSource one[INPUT_SOURCES_PER_ACTION] = {};
                one[0] = source;
                input_window_draw_sources(state->sdl, pad, state->remap_layout, state->remap_profile, one,
                                          text_end - retro_ui_cursor_x(), strings);
            }
            if (show_percent)
            {
                // How far it pushes the stick (D-pad right at 20 %: walking, not running).
                char current[16] = {};
                std::snprintf(current, sizeof(current), "%u%%", static_cast<unsigned>(source.percent));
                retro_ui_same_line_at(buttons_x - spacing - percent_width);
                retro_ui_next_width(percent_width);
                retro_ui_begin_disabled(capture->active);
                if (retro_ui_begin_choice("percent", current))
                {
                    for (uint32_t p = 10; p <= 100; p += 10)
                    {
                        char item[16] = {};
                        std::snprintf(item, sizeof(item), "%u%%", static_cast<unsigned>(p));
                        if (retro_ui_choice_item_repick(p, item, source.percent == p))
                        {
                            action->press = CoreConfigPress::percent;
                            action->input_action = input_action;
                            action->row = where[r];
                            action->percent = static_cast<uint8_t>(p);
                        }
                    }
                    retro_ui_end_choice();
                }
                retro_ui_item_tooltip(piccolo_text(strings, Str::remap_percent_help));
                retro_ui_end_disabled();
            }
            core_config_right_align_at(buttons_x);
            retro_ui_begin_disabled(capture->active);
            if (r == 0)
            {
                retro_ui_begin_disabled(count == 0 || count >= INPUT_SOURCES_PER_ACTION);
                if (retro_ui_button(add))
                {
                    action->press = CoreConfigPress::set;   // a new row
                    action->input_action = input_action;
                    action->row = total;
                }
                retro_ui_item_tooltip(piccolo_text(strings, Str::input_add_help));
                retro_ui_end_disabled();
                retro_ui_same_line();
            }
            if (retro_ui_button(set))
            {
                action->press = CoreConfigPress::set;
                action->input_action = input_action;
                action->row = r < count ? where[r] : total;
            }
            // The pad shows the row under the mouse, or the one in focus while
            // navigating with a gamepad or keys (a click also focuses, but that
            // focus shouldn't keep the row lit once its SET is over).
            if (retro_ui_item_pointed())
            {
                config->pad_action = input_action;   // the pad shows it on the next frame
                config->pad_row = r < count ? where[r] : 0;
            }
            if (r == 0)
            {
                // RESET: the controller's own binding for it (the remap's change gone).
                retro_ui_same_line();
                if (retro_ui_button(reset))
                {
                    action->press = CoreConfigPress::reset_row;
                    action->input_action = input_action;
                }
                retro_ui_item_tooltip(piccolo_text(strings, Str::remap_reset_row_help));
            }
            retro_ui_same_line();
            retro_ui_begin_disabled(r >= count);
            if (retro_ui_button(clear))
            {
                action->press = CoreConfigPress::clear;
                action->input_action = input_action;
                action->row = r < count ? where[r] : 0;
            }
            retro_ui_end_disabled();
            retro_ui_end_disabled();
            retro_ui_pop_id();
        }
        retro_ui_pop_id();
    }
}

// TURBO (Andrés, 2026-12-04; the remapper widget and CONTROLS): the TURBO
// BUTTON (held with a button, that button's turbo goes on or off until the
// game closes; a double tap makes it faster, a triple tap slower), then each
// RetroPad button's DEDICATED turbo input: empty until SET (R's own inputs
// stay in MAPPING), its frequency 1 / 2 / 3, CLEAR.
static void draw_turbo_rows(CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state, const std::vector<RemapControl>& controls,
                            float label_width, CoreConfigWindowAction* action)
{
    const Localization* strings = state->strings;
    std::vector<RemapControl> turbo_button;
    RemapControl button = {InputAction::pad_turbo, piccolo_text(strings, Str::input_action_pad_turbo)};
    turbo_button.push_back(button);
    draw_action_rows(config, capture, state, turbo_button, label_width, action);
    retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::remap_turbo_button_help), 0.0f);
    retro_ui_separator_text(piccolo_text(strings, Str::remap_turbo_dedicated));
    const char* set = piccolo_text(strings, Str::input_set);
    const char* clear = piccolo_text(strings, Str::input_clear);
    float spacing = retro_ui_item_spacing();
    float frequency_width = retro_ui_button_width("3") + retro_ui_line_height();   // the number and the arrow
    float buttons_width = retro_ui_button_width(set) + retro_ui_button_width(clear) + spacing;
    for (size_t i = 0; i < controls.size(); i++)
    {
        InputAction input_action = controls[i].action;
        uint32_t index = static_cast<uint32_t>(input_action);
        if (index >= INPUT_PAD_BUTTON_COUNT)
        {
            continue;   // sticks: no turbo
        }
        const InputSource* sources = state->remap_effective.sources[index];
        InputSource turbo = {};
        for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION && turbo.type == InputSourceType::none; s++)
        {
            turbo = sources[s].type != InputSourceType::none && sources[s].turbo > 0 ? sources[s] : InputSource{};
        }
        bool waiting = capture->active && config->capture_turbo && bind_capture_action(capture) == input_action;
        retro_ui_push_index(1000 + index);
        if (waiting)
        {
            retro_ui_push_section_text();
        }
        retro_ui_label_fit(controls[i].label.c_str(), label_width - spacing);
        if (waiting)
        {
            retro_ui_pop_section_text();
        }
        float buttons_x = retro_ui_right_edge() - buttons_width;
        float frequency_x = buttons_x - spacing - frequency_width;
        retro_ui_same_line_at(label_width);
        if (waiting)
        {
            uint64_t left = bind_capture_seconds_left(capture, state->input, state->now_ms);
            input_window_draw_waiting(state->remap_pad != nullptr && state->remap_pad->kind == InputDeviceKind::keyboard, left,
                                      state->hold_progress, strings);
        }
        else if (turbo.type == InputSourceType::none)
        {
            retro_ui_dim_text(piccolo_text(strings, Str::remap_turbo_none), nullptr);
        }
        else
        {
            InputSource one[INPUT_SOURCES_PER_ACTION] = {};
            one[0] = turbo;
            input_window_draw_sources(state->sdl, state->remap_pad, state->remap_layout, state->remap_profile, one,
                                      frequency_x - spacing - retro_ui_cursor_x(), strings);
        }
        // Its frequency (the frames pressed and let go: 1 the fastest).
        retro_ui_same_line_at(frequency_x);
        retro_ui_next_width(frequency_width);
        retro_ui_begin_disabled(capture->active || turbo.type == InputSourceType::none);
        char current[8] = {};
        std::snprintf(current, sizeof(current), turbo.type == InputSourceType::none ? "-" : "%u", static_cast<unsigned>(turbo.turbo));
        if (retro_ui_begin_choice("frequency", current))
        {
            for (uint32_t f = 1; f <= REMAP_TURBO_FREQUENCIES; f++)
            {
                char item[8] = {};
                std::snprintf(item, sizeof(item), "%u", static_cast<unsigned>(f));
                if (retro_ui_choice_item_repick(f, item, turbo.turbo == f))
                {
                    action->press = CoreConfigPress::turbo_frequency;
                    action->input_action = input_action;
                    action->percent = static_cast<uint8_t>(f);
                }
            }
            retro_ui_end_choice();
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::remap_turbo_frequency_help));
        retro_ui_end_disabled();
        core_config_right_align_at(buttons_x);
        retro_ui_begin_disabled(capture->active);
        if (retro_ui_button(set))
        {
            action->press = CoreConfigPress::turbo_set;
            action->input_action = input_action;
        }
        retro_ui_item_tooltip(piccolo_text(strings, Str::remap_turbo_help));
        if (retro_ui_item_pointed())
        {
            config->pad_action = input_action;
            config->pad_row = 0;
        }
        retro_ui_same_line();
        retro_ui_begin_disabled(turbo.type == InputSourceType::none);
        if (retro_ui_button(clear))
        {
            action->press = CoreConfigPress::turbo_clear;
            action->input_action = input_action;
        }
        retro_ui_end_disabled();
        retro_ui_end_disabled();
        retro_ui_pop_id();
    }
}

// COMBOS / MACROS (`macros`): the core's, each bound to inputs in this
// remap like a control (+ / SET / CLEAR), EDIT to change it; + NEW.
static void draw_combo_rows(CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state, bool macros,
                            const std::vector<RemapControl>& controls, float label_width, CoreConfigWindowAction* action)
{
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    const InputDevice* pad = state->remap_pad;
    const InputCoreProfile* active = state->remap_active;
    const char* set = piccolo_text(strings, Str::input_set);
    const char* clear = piccolo_text(strings, Str::input_clear);
    const char* edit = piccolo_text(strings, Str::remap_combo_edit);
    const char* add = "+";
    float spacing = retro_ui_item_spacing();
    float row_buttons = retro_ui_button_width(set) + retro_ui_button_width(clear) + spacing;
    float first_buttons = row_buttons + retro_ui_button_width(add) + retro_ui_button_width(edit) + spacing * 2.0f;
    size_t total = macros ? input->macros.size() : input->combos.size();
    for (size_t c = 0; c < total; c++)
    {
        const InputCombo* combo = macros ? nullptr : &input->combos[c];
        const InputMacro* macro = macros ? &input->macros[c] : nullptr;
        const std::string& core = macros ? macro->core : combo->core;
        if (core != input->core_name)
        {
            continue;
        }
        const std::string id = macros ? macro->id : combo->id;
        const InputComboBinding* binding = combo_binding_of(active, id);
        InputSource none[INPUT_SOURCES_PER_ACTION] = {};
        const InputSource* sources = binding != nullptr ? binding->sources : none;
        bool waiting = capture->active && config->capture_combo == id;
        uint32_t count = input_sources_count(sources);
        uint32_t rows = count > 0 ? count : 1;
        if (waiting && capture->row >= rows)
        {
            rows = capture->row + 1;
        }
        std::string label = combo != nullptr ? combo_label(combo, controls, strings) : macro_label(macro, strings);
        retro_ui_push_id(("combo/" + id).c_str());
        for (uint32_t r = 0; r < rows; r++)
        {
            retro_ui_push_index(r);
            if (waiting && r == 0)
            {
                retro_ui_push_section_text();
            }
            retro_ui_label_fit(r == 0 ? label.c_str() : "", label_width - retro_ui_item_spacing());
            if (waiting && r == 0)
            {
                retro_ui_pop_section_text();
            }
            float buttons_x = retro_ui_right_edge() - (r == 0 ? first_buttons : row_buttons);
            retro_ui_same_line_at(label_width);
            if (waiting && capture->row == r)
            {
                uint64_t left = bind_capture_seconds_left(capture, state->input, state->now_ms);
                input_window_draw_waiting(pad != nullptr && pad->kind == InputDeviceKind::keyboard, left,
                                          state->hold_progress, strings);
                retro_ui_scroll_here();
            }
            else
            {
                InputSource one[INPUT_SOURCES_PER_ACTION] = {};
                one[0] = r < count ? sources[r] : InputSource{};
                input_window_draw_sources(state->sdl, pad, state->remap_layout, state->remap_profile, one,
                                          buttons_x - spacing - retro_ui_cursor_x(), strings);
            }
            core_config_right_align_at(buttons_x);
            retro_ui_begin_disabled(capture->active);
            if (r == 0)
            {
                if (retro_ui_button(edit))
                {
                    if (combo != nullptr)
                    {
                        open_combo_editor(config, combo);
                    }
                    else
                    {
                        open_macro_editor(config, macro);
                    }
                }
                retro_ui_same_line();
                retro_ui_begin_disabled(count == 0 || count >= INPUT_SOURCES_PER_ACTION);
                if (retro_ui_button(add))
                {
                    action->press = CoreConfigPress::combo_set;
                    action->combo = id;
                    action->row = count;
                }
                retro_ui_item_tooltip(piccolo_text(strings, Str::input_add_help));
                retro_ui_end_disabled();
                retro_ui_same_line();
            }
            if (retro_ui_button(set))
            {
                action->press = CoreConfigPress::combo_set;
                action->combo = id;
                action->row = r < count ? r : count;
            }
            if (retro_ui_item_pointed())
            {
                config->pad_combo = id;
                config->pad_row = r;
            }
            retro_ui_same_line();
            retro_ui_begin_disabled(r >= count);
            if (retro_ui_button(clear))
            {
                action->press = CoreConfigPress::combo_clear;
                action->combo = id;
                action->row = r;
            }
            retro_ui_end_disabled();
            retro_ui_end_disabled();
            retro_ui_pop_id();
        }
        retro_ui_pop_id();
    }
    retro_ui_begin_disabled(capture->active);
    if (retro_ui_button(piccolo_text(strings, macros ? Str::remap_macro_new : Str::remap_combo_new)))
    {
        if (macros)
        {
            open_macro_editor(config, nullptr);
        }
        else
        {
            open_combo_editor(config, nullptr);
        }
    }
    retro_ui_end_disabled();
}

// --- Shared with the remapper widget's EDIT MAPPING --------------------------

// What the pads light: the control being held to be bound, else the row in
// focus or under the mouse (its source on the controller in the hands), and
// the RetroPad action it is for (the emulated pad lights that; while a SET
// waits, only that one).
RemapPadLit remap_pad_lit(const CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state)
{
    RemapPadLit shown;
    InputAction action = capture->active ? bind_capture_action(capture) : config->pad_action;
    std::string combo = capture->active ? config->capture_combo : config->pad_combo;
    uint32_t row = capture->active ? capture->row : config->pad_row;
    shown.action = combo.empty() ? action : InputAction::count;
    if (capture->active)
    {
        shown.waiting = true;
        if (state->holding)
        {
            shown.physical = input_map_control_for_source(state->held);   // being held to be bound (let go sooner: not taken)
            shown.minus = state->held.type == InputSourceType::axis_minus;
        }
        return shown;
    }
    if (!combo.empty() && row < INPUT_SOURCES_PER_ACTION)
    {
        const InputComboBinding* binding = combo_binding_of(state->remap_active, combo);
        if (binding != nullptr)
        {
            shown.physical = input_map_control_for_source(binding->sources[row]);
            shown.minus = binding->sources[row].type == InputSourceType::axis_minus;
        }
    }
    else if (static_cast<uint32_t>(action) < INPUT_ACTION_COUNT && row < INPUT_SOURCES_PER_ACTION)
    {
        InputSource source = state->remap_effective.sources[static_cast<uint32_t>(action)][row];
        shown.physical = input_map_control_for_source(source);
        shown.minus = source.type == InputSourceType::axis_minus;
    }
    return shown;
}

// One part of the remap: MAPPING (BIND ALL, DEFAULT ALL, CANCEL and the
// rows), TURBO (TURBO BUTTON and the dedicated rows), COMBOS, MACROS.
void draw_remap_section(CoreConfigWindow* config, const BindCapture* capture, const CoreConfigWindowState* state,
                        const std::vector<RemapControl>& controls, RemapSection section, float label_width,
                        CoreConfigWindowAction* action)
{
    const Localization* strings = state->strings;
    switch (section)
    {
        case RemapSection::mapping:
            retro_ui_begin_disabled(capture->active);
            if (retro_ui_button(piccolo_text(strings, Str::input_bind_all)) && !controls.empty())
            {
                action->press = CoreConfigPress::bind_all;
                remap_bind_all_actions(controls, &action->bind_all_actions);
            }
            retro_ui_item_tooltip(piccolo_text(strings, Str::input_bind_all_help));
            retro_ui_same_line();
            if (retro_ui_button(piccolo_text(strings, Str::remap_use_retropad)))
            {
                action->press = CoreConfigPress::use_retropad;
            }
            retro_ui_item_tooltip(piccolo_text(strings, Str::remap_use_retropad_help));
            retro_ui_end_disabled();
            // CANCEL: stops a SET / BIND ALL and puts back what it changed.
            retro_ui_same_line();
            retro_ui_begin_disabled(!capture->active);
            if (retro_ui_button(piccolo_text(strings, Str::input_cancel_binding)))
            {
                action->press = CoreConfigPress::cancel_capture;
            }
            retro_ui_item_tooltip(piccolo_text(strings, Str::input_cancel_binding_help));
            retro_ui_end_disabled();
            draw_action_rows(config, capture, state, controls, label_width, action);
            break;
        case RemapSection::turbo:
            draw_turbo_rows(config, capture, state, controls, label_width, action);
            break;
        case RemapSection::combos:
            draw_combo_rows(config, capture, state, false, controls, label_width, action);
            break;
        case RemapSection::macros:
            draw_combo_rows(config, capture, state, true, controls, label_width, action);
            break;
    }
}

// --- Drawing: the remap view ------------------------------------------------

// The remap of one port's controller for the core and the port's device:
// BACK (keeps it, not asked again), SCOPE, CORE DEVICE, then sections, one
// open at a time. A joypad port: MAPPING (BIND ALL, DEFAULT ALL, CANCEL and
// its controls), TURBO, COMBOS, MACROS. A mouse or lightgun port: only its
// own controls.
void draw_remap(CoreConfigWindow* config, const BindCapture* capture, const MacroRecorder* recorder,
                const CoreConfigWindowState* state, float block, CoreConfigWindowAction* action)
{
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    const LibretroHost* host = state->host;
    if (!state->remap_valid)
    {
        config->remap = false;
        return;
    }
    unsigned base = host->port_devices[config->remap_port] & RETRO_DEVICE_MASK;
    bool mouse_port = base == RETRO_DEVICE_MOUSE;
    bool lightgun_port = base == RETRO_DEVICE_LIGHTGUN;
    std::vector<RemapControl> controls;   // MAPPING's (BIND ALL goes through these), or the device's
    remap_view_controls(config, host, strings, &controls);

    // <controller> -> <core device> MAPPING: what the controller is mapped to, not what it is.
    const char* device = libretro_input_controller_name(&host->input_info, config->remap_port, host->port_devices[config->remap_port]);
    char title[300] = {};
    std::snprintf(title, sizeof(title), piccolo_text(strings, Str::remap_title),
                  input_controller_label(input, config->remap_controller).c_str(), device != nullptr ? device : "RETROPAD");
    retro_ui_begin_disabled(capture->active);
    bool back = retro_ui_button(piccolo_text(strings, Str::map_back));
    retro_ui_item_tooltip(piccolo_text(strings, Str::remap_back_help));
    retro_ui_end_disabled();
    if (back)
    {
        // Kept as it is, and seen: not asked again (core_config_window_apply).
        action->press = CoreConfigPress::remap_back;
        config->remap = false;   // back to the ports (a pad's CANCEL does the same)
        config->combo_editing = false;
        config->macro_editing = false;
        return;
    }
    retro_ui_separator_text(title);
    retro_ui_begin_disabled(capture->active || config->combo_editing);
    draw_remap_scope(state, 100.0f * block, action);
    draw_device_combo(state, config->remap_port, 100.0f * block, action);
    retro_ui_end_disabled();

    const InputBindingSet* effective = &state->remap_effective;
    const InputDevice* pad = state->remap_pad;
    float label_width = 110.0f * block;
    // A gamepad's pad, floating in the screen's corner (the rows keep the
    // window's width), with where the control being bound (or the row in
    // focus) is now.
    bool show_pad = pad != nullptr && pad->kind == InputDeviceKind::gamepad;
    RemapPadLit shown = remap_pad_lit(config, capture, state);
    config->pad_action = InputAction::count;
    config->pad_combo.clear();

    retro_ui_begin_scroll_area("remap_rows", 0.0f, 0.0f);
    if (mouse_port || lightgun_port)
    {
        if (remap_section(config, 0, piccolo_text(strings, lightgun_port ? Str::remap_lightgun : Str::remap_mouse), "",
                          Str::remap_cursor_help, strings, 0))
        {
            draw_action_rows(config, capture, state, controls, label_width, action);
        }
    }
    else
    {
        // (The sections' labels as long as the longest, so their counts line up.)
        uint32_t section_chars = 0;
        static const Str SECTIONS[4] = {Str::remap_mapping, Str::remap_turbo, Str::remap_combos, Str::remap_macros};
        for (uint32_t t = 0; t < 4; t++)
        {
            const char* text = piccolo_text(strings, SECTIONS[t]);
            uint32_t chars = utf8_chars(text);
            section_chars = chars > section_chars ? chars : section_chars;
        }
        if (remap_section(config, 0, piccolo_text(strings, Str::remap_mapping), "", Str::input_bind_all_help, strings, section_chars))
        {
            draw_remap_section(config, capture, state, controls, RemapSection::mapping, label_width, action);
        }
        // TURBO: how many buttons have a dedicated turbo input.
        uint32_t turbo_rows = 0;
        for (uint32_t b = 0; b < INPUT_PAD_BUTTON_COUNT; b++)
        {
            for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
            {
                turbo_rows += effective->sources[b][s].turbo > 0 ? 1u : 0u;
            }
        }
        char summary[64] = {};
        if (turbo_rows > 0)
        {
            std::snprintf(summary, sizeof(summary), "%u", static_cast<unsigned>(turbo_rows));
        }
        if (remap_section(config, 1, piccolo_text(strings, Str::remap_turbo), summary, Str::remap_turbo_button_help, strings,
                          section_chars))
        {
            draw_remap_section(config, capture, state, controls, RemapSection::turbo, label_width, action);
        }
        uint32_t combos = 0;
        uint32_t macros = 0;
        for (size_t c = 0; c < input->combos.size(); c++)
        {
            combos += input->combos[c].core == input->core_name ? 1u : 0u;
        }
        for (size_t m = 0; m < input->macros.size(); m++)
        {
            macros += input->macros[m].core == input->core_name ? 1u : 0u;
        }
        std::snprintf(summary, sizeof(summary), "%u", static_cast<unsigned>(combos));
        if (remap_section(config, 2, piccolo_text(strings, Str::remap_combos), combos > 0 ? summary : "", Str::remap_combos_help,
                          strings, section_chars))
        {
            draw_remap_section(config, capture, state, controls, RemapSection::combos, label_width, action);
        }
        std::snprintf(summary, sizeof(summary), "%u", static_cast<unsigned>(macros));
        if (remap_section(config, 3, piccolo_text(strings, Str::remap_macros), macros > 0 ? summary : "", Str::remap_macros_help,
                          strings, section_chars))
        {
            draw_remap_section(config, capture, state, controls, RemapSection::macros, label_width, action);
        }
    }
    retro_ui_end_scroll_area();
    draw_combo_modal(config, state, controls, 60.0f * block, action);
    draw_macro_modal(config, recorder, state, controls, 60.0f * block, action);
    if (show_pad)
    {
        pad_picture_draw_floating(state->remap_layout, shown.physical, shown.minus, 1.25f * block);
    }
}

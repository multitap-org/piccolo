// The CORE CONFIGURATION window itself: opening and closing, what each
// frame runs and gathers, the SHADER and CONTROLS (ports, devices) tabs,
// the window's drawing, and applying what was pressed.

#include "core_config_window.h"

#include "core_config_editors.h"
#include "core_config_remap.h"

// --- Opening and closing ----------------------------------------------------

void core_config_window_open(CoreConfigWindow* config)
{
    config->select_tab = true;   // back on the tab it was closed on
    config->shader_choose_scope = true;
    config->remap = false;
    // A SET / BIND ALL waiting stays: it is not ours to clear here (the input
    // capture would stay on and pause every controller). The remap view is
    // closed, so the app ends the capture (ui_follow_grabs).
    config->pad_action = InputAction::count;
    config->combo_editing = false;
    config->macro_editing = false;
    config->open = true;
}

void core_config_window_open_controls(CoreConfigWindow* config)
{
    core_config_window_open(config);
    config->tab = CoreConfigTab::controls;
}

void core_config_window_open_remap(CoreConfigWindow* config, uint32_t port, uint32_t controller)
{
    core_config_window_open_controls(config);
    config->remap_section = -1;   // every section closed at first (testing round 2)
    config->remap = true;
    config->remap_port = port;
    config->remap_controller = controller;
}

bool core_config_window_shows_remap(const CoreConfigWindow* config)
{
    return config->open && config->tab == CoreConfigTab::controls && config->remap;
}

bool core_config_window_shows_macro_editor(const CoreConfigWindow* config)
{
    return core_config_window_shows_remap(config) && config->macro_editing;
}

bool core_config_window_sub_view(const CoreConfigWindow* config, const BindCapture* capture)
{
    return core_config_window_shows_remap(config) && !capture->active;
}

void core_config_window_close_sub_view(CoreConfigWindow* config)
{
    config->remap = false;
}

// --- Every frame: update and state ------------------------------------------

void core_config_window_update(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                               InputSystem* input, const LibretroHost* host, const Settings* settings,
                               const char* core_name, const char* game_name, uint64_t now_ms)
{
    if (!config->open)
    {
        return;   // (a SET or a recording left is dropped by core_config_window_apply)
    }
    // SHADER's scope, as its SCOPE row did while drawn.
    if (config->tab == CoreConfigTab::shader && settings != nullptr)
    {
        bool has_core = core_name[0] != '\0';
        bool has_game = has_core && game_name[0] != '\0';
        settings_view_scope(settings, has_core, has_game, &config->shader_scope, &config->shader_choose_scope);
    }
    // The rest only while the remap view shows (as when its drawing ran them).
    if (config->tab != CoreConfigTab::controls || !config->remap || input == nullptr)
    {
        return;
    }
    if (!remap_valid(config, input, host))
    {
        config->remap = false;
        return;
    }
    if (capture->active)
    {
        remap_run_capture(config, capture, input, now_ms);
    }
    if (config->macro_editing)
    {
        // The steps recorded replace the macro's.
        if (macro_recorder_update(recorder, input, config->remap_controller, config->remap_port,
                                  macro_recorder_fps(host != nullptr ? host->av_info.timing.fps : 0.0), now_ms,
                                  &config->macro_edit_steps))
        {
            config->macro_edit_selected = -1;
        }
    }
}

void core_config_window_state(CoreConfigWindowState* state, const CoreConfigWindow* config,
                              const Localization* strings, const CoreOptionsUiState* options, const InputSystem* input,
                              const LibretroHost* host, const Settings* settings, const InputSdl* sdl,
                              const InputLayouts* layouts, const char* core_name, const char* game_name,
                              bool shaders_available, uint64_t now_ms)
{
    state->strings = strings;
    state->core_name = core_name;
    state->game_name = game_name;
    state->now_ms = now_ms;
    state->shaders_available = shaders_available;
    state->options = *options;
    state->input = input;
    state->host = host;
    state->settings = settings;
    state->sdl = sdl;
    state->layouts = layouts;
    state->game_loaded = host != nullptr && host->game_loaded;
    // The core's ports, as many as SETTINGS > INPUT > PORTS says (4, or per
    // core). Controllers on ports not shown stay there, unseen.
    state->ports = INPUT_PORT_COUNT;
    if (settings != nullptr)
    {
        uint32_t core_ports = state->game_loaded ? host->input_info.port_count : 0;
        state->ports = piccolo_settings_ports(settings, core_ports);
    }
    if (input == nullptr)
    {
        return;
    }
    state->holding = input_capture_candidate(input, &state->held);
    state->hold_progress = input_capture_hold_progress(input, now_ms);
    state->remap_valid = config->remap && remap_valid(config, input, host);
    if (!state->remap_valid)
    {
        return;
    }
    uint32_t controller = config->remap_controller;
    uint32_t port = config->remap_port;
    input_effective_bindings(input, controller, port, &state->remap_effective);
    state->remap_active = input_active_core_profile(input, controller, port);
    std::string id = input_controller_profile_id(input, controller);
    if (!input->game_name.empty())
    {
        state->remap_game = input_core_profile(input, input->core_name.c_str(), input->game_name.c_str(),
                                               input->port_devices[port], id);
    }
    state->remap_pad = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
    state->remap_layout = input_window_layout(input, layouts, state->remap_pad);
    state->remap_profile = input_profile(input, id);
}

// --- The SHADER tab ---------------------------------------------------------

// The SHADER tab: the scope, the preset (CHOOSE opens the shader picker,
// through piccolo) and FILTER, which applies when there's no preset. The
// same rows as SETTINGS > PICTURE, for changing the look without leaving the
// game.
static void draw_shader_tab(CoreConfigWindow* config, const CoreConfigWindowState* state, CoreConfigWindowAction* action)
{
    settings_ui_scope(state->settings, state->strings, state->core_name, state->game_name, &config->shader_scope,
                      &config->shader_choose_scope);
    retro_ui_spacing();
    SettingsUiContext ui = {};
    ui.settings = state->settings;
    ui.edit = &action->setting;
    ui.strings = state->strings;
    ui.scope = config->shader_scope;
    ui.label_width = settings_ui_label_width(state->settings, state->strings);
    bool choose = false;
    settings_ui_path_row_with_button(&ui, PICCOLO_VIDEO_SHADER_PRESET, piccolo_text(state->strings, Str::shader_preset_none),
                                     piccolo_text(state->strings, Str::shader_choose), &choose);
    if (choose)
    {
        action->choose_shader = true;
    }
    settings_ui_row(&ui, PICCOLO_VIDEO_FILTER, nullptr);
    if (!state->shaders_available)
    {
        retro_ui_dim_text(piccolo_text(state->strings, Str::shader_unavailable), nullptr);
    }
}

// --- The CONTROLS tab: ports and devices ------------------------------------

// The buttons at the right of a row start at `x`: on this line, unless the
// row's own content already reaches past it (then where the toolkit puts it).
void core_config_right_align_at(float x)
{
    retro_ui_same_line_at(x > retro_ui_cursor_x() ? x : 0.0f);
}

// The buttons at the right of a row, `width` wide: where they start.
void core_config_right_align(float width)
{
    core_config_right_align_at(retro_ui_right_edge() - width);
}

// CONTROLS: the core's ports, each a section (one open at a time; its header
// says who is on it): its CORE DEVICE, its controllers (N:N) with REMAP and
// UNASSIGN (that port only), ADD (any connected controller not on it), MOVE
// UP / MOVE DOWN (the whole port). START on a controller joins it.
static void draw_controls_tab(CoreConfigWindow* config, const BindCapture* capture, const MacroRecorder* recorder,
                              const CoreConfigWindowState* state, float block, CoreConfigWindowAction* action)
{
    if (config->remap)
    {
        draw_remap(config, capture, recorder, state, block, action);
        return;
    }
    const InputSystem* input = state->input;
    const Localization* strings = state->strings;
    float spacing = retro_ui_item_spacing();
    bool can_remap = state->game_loaded;
    const char* unassign = piccolo_text(strings, Str::input_leave);
    const char* up = piccolo_text(strings, Str::input_move_up);
    const char* down = piccolo_text(strings, Str::input_move_down);
    const char* remap = piccolo_text(strings, Str::quick_menu_remap);
    uint32_t ports = state->ports;
    float label_width = 60.0f * block;
    bool anybody = false;
    // One port open at a time: its CORE DEVICE, its controllers, ADD, MOVE UP / DOWN.
    for (uint32_t p = 0; p < ports; p++)
    {
        anybody = anybody || !input->ports[p].empty();
        // The header: PORT n and who is on it.
        std::string who;
        for (size_t m = 0; m < input->ports[p].size(); m++)
        {
            who += m == 0 ? "" : ", ";
            who += input_controller_label(input, input->ports[p][m]);
        }
        char header[400] = {};
        std::snprintf(header, sizeof(header), "%s %u   %s", piccolo_text(strings, Str::input_port), static_cast<unsigned>(p + 1),
                      who.empty() ? piccolo_text(strings, Str::input_port_empty) : who.c_str());
        char id[32] = {};
        std::snprintf(id, sizeof(id), "port%u", static_cast<unsigned>(p));
        bool open = retro_ui_section_header_open(id, header, config->ports_selected == p);
        if (open && config->ports_selected != p)
        {
            config->ports_selected = p;
        }
        else if (!open && config->ports_selected == p)
        {
            config->ports_selected = UINT32_MAX;
        }
        if (!open)
        {
            continue;
        }
        retro_ui_push_index(p);
        retro_ui_indent();
        draw_device_combo(state, p, label_width, action);
        const std::vector<uint32_t>* members = &input->ports[p];
        for (size_t m = 0; m < members->size(); m++)
        {
            uint32_t controller = (*members)[m];
            if (controller >= input->controllers.size())
            {
                continue;
            }
            retro_ui_push_index(controller);
            retro_ui_label(input_controller_label(input, controller).c_str());
            core_config_right_align(retro_ui_button_width(unassign) + (can_remap ? retro_ui_button_width(remap) + spacing : 0.0f));
            if (can_remap)
            {
                if (retro_ui_button(remap))
                {
                    config->remap = true;
                    config->remap_port = p;
                    config->remap_controller = controller;
                    config->remap_section = -1;   // every section closed at first (testing round 2)
                }
                retro_ui_same_line();
            }
            if (retro_ui_button(unassign))
            {
                action->press = CoreConfigPress::unassign;
                action->port = p;
                action->controller = controller;
            }
            retro_ui_item_tooltip(piccolo_text(strings, Str::input_leave_help));
            retro_ui_pop_id();
        }
        // ADD: a connected controller that isn't on this port (it may be on others).
        std::vector<uint32_t> others;
        for (uint32_t c = 0; c < input->controllers.size(); c++)
        {
            const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[c].device_id);
            if (device != nullptr && device->connected && !input_devices_ignored(device) && !input_port_has(input, p, c))
            {
                others.push_back(c);
            }
        }
        if (!others.empty())
        {
            if (retro_ui_begin_choice("add", piccolo_text(strings, Str::input_port_add)))
            {
                for (size_t o = 0; o < others.size(); o++)
                {
                    if (retro_ui_choice_item(others[o], input_controller_label(input, others[o]).c_str(), false))
                    {
                        action->press = CoreConfigPress::add;
                        action->port = p;
                        action->controller = others[o];
                    }
                }
                retro_ui_end_choice();
            }
        }
        // MOVE UP / MOVE DOWN: the whole port (its controllers) swaps with the
        // port next to it, which stays open (core_config_window_apply swaps).
        int32_t above = p > 0 ? static_cast<int32_t>(p) - 1 : -1;
        int32_t below = p + 1 < ports ? static_cast<int32_t>(p) + 1 : -1;
        // At the right, like REMAP / UNASSIGN.
        float move_width = retro_ui_button_width(up) + retro_ui_button_width(down) + spacing;
        float move_x = retro_ui_right_edge() - move_width;
        retro_ui_set_cursor_x(move_x > retro_ui_cursor_x() ? move_x : retro_ui_cursor_x());
        retro_ui_begin_disabled(above < 0);
        if (retro_ui_button(up))
        {
            action->press = CoreConfigPress::move_port;
            action->port = p;
            action->other_port = static_cast<uint32_t>(above);
            config->ports_selected = static_cast<uint32_t>(above);
        }
        retro_ui_end_disabled();
        retro_ui_same_line();
        retro_ui_begin_disabled(below < 0);
        if (retro_ui_button(down))
        {
            action->press = CoreConfigPress::move_port;
            action->port = p;
            action->other_port = static_cast<uint32_t>(below);
            config->ports_selected = static_cast<uint32_t>(below);
        }
        retro_ui_end_disabled();
        retro_ui_unindent();
        retro_ui_pop_id();
    }
    if (!anybody)
    {
        retro_ui_spacing();
        retro_ui_dim_text(piccolo_text(strings, Str::quick_menu_no_ports), nullptr);
    }
}

// --- Drawing the window -----------------------------------------------------

// The tabs' content scrolls under the fixed title line and tab bar.
static void begin_tab_content()
{
    retro_ui_begin_scroll_area("content", 0.0f, 0.0f);
}

static void end_tab_content()
{
    retro_ui_end_scroll_area();
}

// One tab: selected when asked to be, and current while it's the one shown.
static bool begin_tab(CoreConfigWindow* config, CoreConfigTab tab, const char* label, const char* id)
{
    if (!retro_ui_begin_tab(id, label, config->select_tab && config->tab == tab))
    {
        return false;
    }
    if (!config->select_tab)
    {
        config->tab = tab;
    }
    begin_tab_content();
    return true;
}

static void end_tab()
{
    end_tab_content();
    retro_ui_end_tab();
}

void core_config_window_draw(CoreConfigWindow* config, const BindCapture* capture, const MacroRecorder* recorder,
                             CoreOptionsUi* options_ui, const CoreConfigWindowState* state, RetroUiFont* pixel_font,
                             int32_t scale, CoreConfigWindowAction* action)
{
    if (!config->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    retro_ui_push_theme(pixel_font, scale);
    // 420 x 280 retro pixels (the remap view's drawn pad needs the room),
    // never bigger than the window.
    float width = 420.0f * block;
    float height = 280.0f * block;
    width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    height = height < screen_height - 24.0f * block ? height : screen_height - 24.0f * block;
    // The window itself never scrolls: each tab's contents do.
    RetroUiWindow frame = {};
    frame.id = "core_config";
    frame.title = piccolo_text(strings, Str::core_config_title);
    frame.width = width;
    frame.height = height;
    frame.centered_on_open = true;
    frame.scrolls = false;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        if (closed)
        {
            config->open = false;
        }
        // What runs (the pixel font draws it in capitals).
        if (state->game_name[0] != '\0')
        {
            char running[600] = {};
            std::snprintf(running, sizeof(running), "%s - %s", state->game_name, state->core_name);
            retro_ui_dim_text(running, nullptr);
        }
        else
        {
            retro_ui_dim_text(state->core_name, nullptr);
        }
        if (retro_ui_begin_tabs("tabs"))
        {
            int target = retro_ui_tab_switch(static_cast<int>(config->tab), static_cast<int>(CoreConfigTab::count));
            if (target >= 0)
            {
                config->tab = static_cast<CoreConfigTab>(target);
                config->select_tab = true;
            }
            bool selecting = config->select_tab;
            if (begin_tab(config, CoreConfigTab::options, piccolo_text(strings, Str::quick_menu_tab_options), "options"))
            {
                if (options_ui != nullptr)
                {
                    // SAVE TO / SECTION; the options size their own column.
                    core_options_ui_draw_running(options_ui, &state->options, 80.0f * block, &action->options);
                }
                end_tab();
            }
            if (begin_tab(config, CoreConfigTab::controls, piccolo_text(strings, Str::quick_menu_tab_controls), "controls"))
            {
                if (state->input != nullptr)
                {
                    draw_controls_tab(config, capture, recorder, state, block, action);
                }
                end_tab();
            }
            if (begin_tab(config, CoreConfigTab::shader, piccolo_text(strings, Str::quick_menu_tab_shader), "shader"))
            {
                if (state->settings != nullptr)
                {
                    draw_shader_tab(config, state, action);
                }
                end_tab();
            }
            if (selecting)
            {
                config->select_tab = false;   // (asked once)
            }
            retro_ui_end_tabs();
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

// --- Applying a press -------------------------------------------------------

// What the press changes: the ports (any time) and the remap (while its
// controller and port exist).
static void apply_press(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                        const CoreConfigWindowAction* action, InputSystem* input, LibretroHost* host, Settings* settings,
                        uint64_t now_ms)
{
    bool remap_ok = config->remap_controller < input->controllers.size() && config->remap_port < INPUT_PORT_COUNT;
    switch (action->press)
    {
        case CoreConfigPress::none:
            break;
        case CoreConfigPress::port_device:
            if (host != nullptr)
            {
                libretro_host_set_port_device(host, action->port, action->device);
                if (settings != nullptr)
                {
                    settings_set_int(settings, SettingLayer::core, PICCOLO_INPUT_PORT_DEVICES[action->port],
                                     static_cast<int32_t>(action->device));
                }
            }
            break;
        case CoreConfigPress::unassign:
            input_port_remove(input, action->port, action->controller);
            break;
        case CoreConfigPress::add:
            input_port_add(input, action->port, action->controller);
            break;
        case CoreConfigPress::move_port:
            input_swap_ports(input, action->port, action->other_port);
            break;
        case CoreConfigPress::remap_back:
            if (remap_ok)
            {
                remap_profile(config, input)->decided = true;
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::remap_scope_core:
        case CoreConfigPress::remap_scope_game:
            if (remap_ok && !input->game_name.empty())
            {
                set_remap_scope(config, input, action->press == CoreConfigPress::remap_scope_game);
            }
            break;
        case CoreConfigPress::bind_all:
            break;   // the remapper's wizard (core_config_window_apply's request)
        case CoreConfigPress::use_retropad:
            if (remap_ok)
            {
                InputCoreProfile* profile = remap_profile(config, input);
                profile->decided = true;
                profile->custom = false;
                profile->overrides.clear();
                profile->combos.clear();
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::cancel_capture:
            if (remap_ok)
            {
                *remap_profile(config, input) = config->capture_backup;
                bind_capture_end(capture, input);
            }
            break;
        case CoreConfigPress::set:
            if (remap_ok)
            {
                remap_start_capture(config, capture, input, now_ms, action->input_action, action->row);
            }
            break;
        case CoreConfigPress::clear:
            if (remap_ok)
            {
                input_sources_remove(remap_override(config, input, action->input_action)->sources, action->row);
            }
            break;
        case CoreConfigPress::percent:
            if (remap_ok)
            {
                remap_override(config, input, action->input_action)->sources[action->row].percent = action->percent;
            }
            break;
        case CoreConfigPress::turbo:
            if (remap_ok)
            {
                remap_override(config, input, action->input_action)->sources[action->row].turbo =
                    action->turbo ? INPUT_TURBO_DEFAULT : 0;
            }
            break;
        case CoreConfigPress::reset_row:
            if (remap_ok)
            {
                remap_edit_default(input, config->remap_controller, config->remap_port, action->input_action);
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::turbo_set:
            if (remap_ok)
            {
                remap_start_turbo_capture(config, capture, input, now_ms, action->input_action);
            }
            break;
        case CoreConfigPress::turbo_clear:
            if (remap_ok)
            {
                remap_edit_clear_turbo(input, config->remap_controller, config->remap_port, action->input_action);
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::turbo_frequency:
            if (remap_ok)
            {
                remap_edit_turbo_frequency(input, config->remap_controller, config->remap_port, action->input_action,
                                           action->percent);
                config->input_dirty = true;
            }
            break;
        case CoreConfigPress::combo_set:
            if (remap_ok)
            {
                remap_start_combo_capture(config, capture, input, now_ms, action->combo, action->row);
            }
            break;
        case CoreConfigPress::combo_clear:
            if (remap_ok)
            {
                clear_combo_row(config, input, action->combo, action->row);
            }
            break;
        case CoreConfigPress::combo_save:
            save_combo(config, input);
            break;
        case CoreConfigPress::combo_delete:
            input_combo_remove(input, input->core_name.c_str(), config->combo_edit_id);
            config->input_dirty = true;
            break;
        case CoreConfigPress::macro_save:
            save_macro(config, input);
            break;
        case CoreConfigPress::macro_delete:
            input_macro_remove(input, input->core_name.c_str(), config->macro_edit_id);
            config->input_dirty = true;
            break;
        case CoreConfigPress::macro_record:
            macro_recorder_start(recorder, input, now_ms);
            break;
        case CoreConfigPress::macro_stop:
            // Recording: the steps replace the macro's; getting ready: cancelled.
            if (macro_recorder_stop(recorder, input, macro_recorder_fps(host != nullptr ? host->av_info.timing.fps : 0.0),
                                    now_ms, &config->macro_edit_steps))
            {
                config->macro_edit_selected = -1;
            }
            break;
        case CoreConfigPress::macro_cancel_record:
            macro_recorder_cancel(recorder, input);
            break;
    }
}

CoreConfigRequest core_config_window_apply(CoreConfigWindow* config, BindCapture* capture, MacroRecorder* recorder,
                                           const CoreConfigWindowAction* action, InputSystem* input, LibretroHost* host,
                                           Settings* settings, uint64_t now_ms)
{
    if (settings != nullptr)
    {
        SettingsUiEdit edit = action->setting;
        settings_ui_apply_edit(settings, &edit);
    }
    if (input != nullptr)
    {
        apply_press(config, capture, recorder, action, input, host, settings, now_ms);
        if (!config->macro_editing)
        {
            macro_recorder_cancel(recorder, input);   // the macro editor closed while recording
        }
    }
    // BIND ALL: the remapper's wizard for this remap (Andrés, 2026-12-02),
    // instead of a run of its own; a SET still waiting stops.
    if (input != nullptr && action->press == CoreConfigPress::bind_all && remap_valid(config, input, host))
    {
        bind_capture_end(capture, input);
        return CoreConfigRequest::remap_wizard;
    }
    return action->choose_shader ? CoreConfigRequest::choose_shader : CoreConfigRequest::none;
}

// INPUT REMAPPING's glue (app_remapper.h).

#include "app_remapper.h"

#include "app.h"

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "core_config_editors.h"
#include "core_config_window.h"
#include "input_devices.h"
#include "input_hold.h"
#include "input_window.h"
#include "libretro_input.h"
#include "pad_pictures.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "ports_widget.h"
#include "remap_controls.h"
#include "remap_edit.h"
#include "remap_presets.h"
#include "remapper.h"
#include "remapper_widget.h"
#include "touch_device.h"   // an on-screen pad has no remap
#include "ui_mode.h"

#include "app_button_guide.h"
#include "app_game.h"
#include "app_ui_modes.h"

// The controls of the core's device on the remapper's port, by the game's
// names (BIND ALL's list): REMAP ALL's steps. Again when CORE DEVICE changes.
static void set_controls(App* app)
{
    Remapper* remapper = &app->input_state.remapper;
    if (app->session.host == nullptr)
    {
        return;
    }
    // What REMAP ALL walks: the parts the core describes, else the essentials
    // (a mouse's movement and two buttons, a lightgun's aim and trigger).
    std::vector<RemapControl> controls;
    remap_controls_walk(&app->session.host->input_info, app->session.host->port_devices[remapper->port], remapper->port,
                        &app->strings, &controls);
    std::vector<InputAction> actions;
    std::vector<std::string> labels;
    for (size_t i = 0; i < controls.size(); i++)
    {
        actions.push_back(controls[i].action);
        labels.push_back(controls[i].label);
    }
    remapper_set_controls(remapper, &actions, &labels);
}

// The creators' draft, from the remapper's CONTROLS instance (every frame:
// it's kept however the widget closes) and back into it (reopened).
static void keep_draft(App* app)
{
    const CoreConfigWindow* config = &app->input_state.remapper_config;
    RemapperDraft* draft = &app->input_state.remapper.draft;
    draft->combo_editing = config->combo_editing;
    draft->combo_id = config->combo_edit_id;
    draft->combo_name = config->combo_edit_name;
    draft->combo_buttons = config->combo_edit_buttons;
    draft->macro_editing = config->macro_editing;
    draft->macro_id = config->macro_edit_id;
    draft->macro_name = config->macro_edit_name;
    draft->macro_steps = config->macro_edit_steps;
    draft->macro_repeat = config->macro_edit_repeat;
}

static void put_back_draft(CoreConfigWindow* config, const RemapperDraft* draft)
{
    config->combo_editing = draft->combo_editing;
    config->combo_edit_id = draft->combo_id;
    std::snprintf(config->combo_edit_name, sizeof(config->combo_edit_name), "%s", draft->combo_name.c_str());
    config->combo_edit_buttons = draft->combo_buttons;
    config->macro_editing = draft->macro_editing;
    config->macro_edit_id = draft->macro_id;
    std::snprintf(config->macro_edit_name, sizeof(config->macro_edit_name), "%s", draft->macro_name.c_str());
    config->macro_edit_steps = draft->macro_steps;
    config->macro_edit_repeat = draft->macro_repeat;
}

// The remapper widget for a controller on a port (PORT MANAGER's START held,
// HOLD START TO REMAP's REMAP, CONTROLS' BIND ALL with `remap_all`), over
// what is up. Its EDIT MAPPING and creators run on its own
// CONTROLS instance, open on that controller's remap.
void app_open_remapper(App* app, uint32_t port, uint32_t controller, bool remap_all)
{
    Remapper* remapper = &app->input_state.remapper;
    if (!game_running(app) || app->session.host == nullptr || port >= INPUT_PORT_COUNT ||
        !remapper_open(remapper, &app->input, controller, port, app->session.host->port_devices[port]))
    {
        return;
    }
    set_controls(app);
    CoreConfigWindow* config = &app->input_state.remapper_config;
    *config = CoreConfigWindow{};
    config->remap = true;
    config->remap_port = port;
    config->remap_controller = controller;
    // Where it was (Andrés, 2026-12-04): its page, tab, and a creator's draft.
    put_back_draft(config, &remapper->draft);
    if ((remapper->page == RemapperPage::combo && !config->combo_editing) ||
        (remapper->page == RemapperPage::macro && !config->macro_editing))
    {
        remapper->page = RemapperPage::menu;   // (its editor closed meanwhile: nothing to go back to)
    }
    if (remap_all)
    {
        remapper->page = RemapperPage::menu;
        remapper_choose(remapper, &app->input, RemapperItem::remap_all, SDL_GetTicks());
    }
    SDL_Log("Remapper: %s on port %u", input_controller_label(&app->input, controller).c_str(), port + 1);
    ui_open(&app->ui, UiLayer::remapper);
    ui_follow_changes(app);
}

// The remapper closes (any way): its SET and recording stop.
void app_close_remapper(App* app)
{
    remapper_close(&app->input_state.remapper, &app->input);
    bind_capture_end(&app->input_state.remapper_capture, &app->input);
    macro_recorder_cancel(&app->input_state.remapper_recorder, &app->input);
    app->input_state.remapper_config.combo_editing = false;
    app->input_state.remapper_config.macro_editing = false;
}

// --- The widget's frame ------------------------------------------------------

// The remapper's CONTROLLER choices: the controllers connected that have
// buttons (no mouse, none ignored) (Andrés, 2026-12-17).
static bool remappable_controller(const InputSystem* input, uint32_t controller)
{
    const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
    return device != nullptr && device->connected && device->kind != InputDeviceKind::mouse && !input_devices_ignored(device) &&
           !touch_device_screen_pad(device);   // (an on-screen pad has no remap)
}

static uint32_t remappable_count(const InputSystem* input)
{
    uint32_t count = 0;
    for (uint32_t c = 0; c < input->controllers.size(); c++)
    {
        count += remappable_controller(input, c) ? 1u : 0u;
    }
    return count;
}

static std::vector<uint32_t> remappable_controllers(const InputSystem* input)
{
    std::vector<uint32_t> list;
    for (uint32_t c = 0; c < input->controllers.size(); c++)
    {
        if (remappable_controller(input, c))
        {
            list.push_back(c);
        }
    }
    return list;
}

// The remapper widget: the controller and the core's device on the port
// (their names and drawings), who drives the menus, SCOPE and CORE DEVICE,
// REMAP ALL's answers, and CONTROLS' state for EDIT MAPPING and the creators.
void app_remapper_view(App* app, UiView* view)
{
    RemapperWidgetState* state = &view->remapper;
    *state = RemapperWidgetState{};
    state->strings = &app->strings;
    state->touch = app->phone_ui;
    const Remapper* remapper = &app->input_state.remapper;
    const RemapWizard* wizard = &remapper->wizard;
    const InputSystem* input = &app->input;
    const LibretroHost* host = app->session.host;
    if (!remapper_open_now(remapper) || remapper->controller >= input->controllers.size() || host == nullptr)
    {
        return;
    }
    uint32_t controller = remapper->controller;
    uint32_t port = remapper->port;
    std::string id = input_controller_profile_id(input, controller);
    std::snprintf(state->controller, sizeof(state->controller), "%s", input_controller_label(input, controller).c_str());
    state->other_controllers = remappable_count(input) >= 2;
    const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
    state->physical = input_window_layout(input, &app->files.layouts, device);
    state->physical_pad = device != nullptr && device->kind == InputDeviceKind::gamepad;
    // The core's device on the port (QUICK MENU > CONTROLLERS' value, read every frame).
    const char* device_name = nullptr;
    bool joypad = false;
    if (port < host->input_info.port_count)
    {
        unsigned core_device = host->port_devices[port];
        device_name = libretro_input_controller_name(&host->input_info, port, core_device);
        joypad = (core_device & RETRO_DEVICE_MASK) == RETRO_DEVICE_JOYPAD;
        state->devices = &host->input_info.ports[port];
        state->device_id = core_device;
    }
    std::snprintf(state->device, sizeof(state->device), "%s", libretro_input_port_name(&host->input_info, port, host->port_devices[port]));
    // Its drawing: the game's (pad_pictures.h).
    char extension[CONTENT_EXTENSION_MAX] = {};
    content_extension(app, extension, sizeof(extension));
    PadPictureChoice picture = pad_picture_of_game(&app->files.pad_pictures, &app->files.layouts, input->core_name.c_str(), device_name,
                                                   joypad, extension);
    state->emulated = picture.layout;
    state->picture_kind = picture.kind;
    if (picture.row != nullptr)
    {
        // The row's name for the TO: caption, in piccolo's language.
        const char* language = piccolo_language_code(piccolo_settings_language(&app->settings));
        std::snprintf(state->picture_name, sizeof(state->picture_name), "%s", text_by_language(&picture.row->name, language));
    }
    state->has_game = !input->game_name.empty();
    state->game_scope = remapper_game_scope(remapper, input);
    // The override boxes (Andrés, 2026-12-17): a remap of the core's that changes
    // something, and this game's own.
    if (remapper->controller < input->controllers.size() && remapper->port < INPUT_PORT_COUNT)
    {
        const InputCoreProfile* core =
            input_core_profile(input, input->core_name.c_str(), "", input->port_devices[remapper->port], id.c_str());
        state->core_remap = core != nullptr && (core->custom || !core->overrides.empty() || !core->combos.empty());
    }
    state->game_remap = state->game_scope;
    uint32_t namer = controller;
    state->driver = app_remapper_driver(app, &namer);
    const InputSdl* sdl = &app->input_state.input_sdl;
    input_window_action_label(input, sdl, &app->files.layouts, namer, InputAction::ui_accept, state->accept, sizeof(state->accept));
    input_window_action_label(input, sdl, &app->files.layouts, namer, InputAction::ui_back, state->back, sizeof(state->back));
    input_window_action_label(input, sdl, &app->files.layouts, namer, InputAction::ui_page_left, state->tab_left, sizeof(state->tab_left));
    input_window_action_label(input, sdl, &app->files.layouts, namer, InputAction::ui_page_right, state->tab_right, sizeof(state->tab_right));
    // REMAP ALL: the step's button on the core's pad, the answers so far
    // (the button taken as the pad in the hands names it, UNCHANGED, DEFAULT).
    uint64_t now_ms = SDL_GetTicks();
    if (remapper->page == RemapperPage::wizard)
    {
        if (wizard->stage == RemapWizardStage::step && wizard->at < wizard->actions.size())
        {
            state->lit = pad_picture_control_on(state->picture_kind, wizard->actions[wizard->at], &state->minus);
        }
        InputBindingSet effective = {};
        input_effective_bindings(input, controller, port, &effective);
        for (size_t i = 0; i < wizard->actions.size() && state->row_count < REMAPPER_ROWS_MAX; i++)
        {
            uint32_t r = state->row_count;
            state->row_count++;
            std::snprintf(state->row_label[r], sizeof(state->row_label[r]), "%s", wizard->labels[i].c_str());
            switch (wizard->answers[i])
            {
                case RemapWizardAnswer::bound:
                    input_window_source_label(sdl, device, state->physical, input_profile(input, id.c_str()),
                                              effective.sources[static_cast<uint32_t>(wizard->actions[i])][0],
                                              state->row_value[r], sizeof(state->row_value[r]));
                    break;
                case RemapWizardAnswer::skipped:
                    std::snprintf(state->row_value[r], sizeof(state->row_value[r]), "%s",
                                  piccolo_text(&app->strings, Str::remap_wizard_unchanged));
                    break;
                case RemapWizardAnswer::reset:
                    std::snprintf(state->row_value[r], sizeof(state->row_value[r]), "%s",
                                  piccolo_text(&app->strings, Str::remap_wizard_default));
                    break;
                case RemapWizardAnswer::none:
                    break;
            }
        }
        state->seconds_left = remap_wizard_seconds_left(wizard, now_ms);
        state->intro_progress = remap_wizard_intro_progress(wizard, now_ms);
        state->bind_progress = remap_wizard_bind_progress(wizard, input, now_ms);
    }
    // PRESETS: a gamepad's, the ones the core's device has the controls for.
    if ((remapper->page == RemapperPage::menu || remapper->page == RemapperPage::presets) && state->physical_pad)
    {
        InputBindingSet effective = {};
        input_effective_bindings(input, controller, port, &effective);
        const char* language = piccolo_language_code(piccolo_settings_language(&app->settings));
        for (size_t p = 0; p < app->files.remap_presets.list.size(); p++)
        {
            const RemapPreset* preset = &app->files.remap_presets.list[p];
            if (!remap_preset_fits(preset, &remapper->actions))
            {
                continue;
            }
            RemapperPresetRow row;
            row.preset = preset;
            row.name = text_by_language(&preset->name, language);
            row.help = text_by_language(&preset->help, language);
            row.in_use = remap_preset_in_use(preset, &effective);
            state->presets.push_back(row);
        }
    }
    // EDIT MAPPING and the creators: CONTROLS' state of the remapper's instance.
    if (remapper->page == RemapperPage::edit || remapper->page == RemapperPage::combo || remapper->page == RemapperPage::macro)
    {
        CoreOptionsUiState none = {};
        core_config_window_state(&view->remapper_config, &app->input_state.remapper_config, &app->strings, &none, input, host,
                                 &app->settings, sdl, &app->files.layouts, app->game.core_name, app->game.game_name,
                                 app->shaders.library.loaded, now_ms);
        view->remapper_config.scope = &app->settings_state.scope.layer;
        state->config_state = &view->remapper_config;
    }
}

// What the remapper widget recorded: a menu button (a creator opens its
// editor on a new one), SCOPE, CORE DEVICE (the same press as QUICK MENU >
// CONTROLLERS'), INTRO's START NOW / BACK, CLOSE, and EDIT MAPPING's and the
// creators' presses (core_config_window_apply). A creator whose editor closed (SAVE, CANCEL): its
// list when it opened on one, else the menu.
void app_remapper_apply(App* app, RemapperWidgetAction* action, uint64_t now_ms)
{
    Remapper* remapper = &app->input_state.remapper;
    CoreConfigWindow* config = &app->input_state.remapper_config;
    if (!remapper_open_now(remapper))
    {
        return;
    }
    if (action->chosen != RemapperItem::count)
    {
        remapper_choose(remapper, &app->input, action->chosen, now_ms);
        // A creator: the core's saved ones' list when there are some (r2a064), else a new one.
        bool macros = remapper->page == RemapperPage::macro;
        if (remapper->page == RemapperPage::combo || macros)
        {
            remapper->creator_list = remapper_core_has(&app->input, macros);
            if (!remapper->creator_list && macros)
            {
                core_config_open_macro_editor(config, nullptr);
            }
            else if (!remapper->creator_list)
            {
                core_config_open_combo_editor(config, nullptr);
            }
        }
    }
    if (action->preset != nullptr)
    {
        remap_preset_apply(action->preset, &app->input, remapper->controller, remapper->port);
        remapper->dirty = true;
    }
    if (action->set_scope)
    {
        remapper_set_scope(remapper, &app->input, action->scope_game);
    }
    if (action->set_device)
    {
        action->config.press = CoreConfigPress::port_device;
        action->config.port = remapper->port;
        action->config.device = action->device;
    }
    if (action->wizard != RemapWizardPress::none)
    {
        remap_wizard_press(&remapper->wizard, &app->input, action->wizard, now_ms);
    }
    core_config_window_apply(config, &app->input_state.remapper_capture,
                                                         &app->input_state.remapper_recorder, &action->config, &app->input,
                                                         app->session.host, &app->settings, now_ms);
    if (action->set_device)
    {
        set_controls(app);   // the new device's buttons
        remapper_device_changed(remapper, app->session.host->port_devices[remapper->port]);   // (its place goes)
    }
    if (((remapper->page == RemapperPage::combo && !config->combo_editing) ||
         (remapper->page == RemapperPage::macro && !config->macro_editing)) &&
        !remapper->creator_list)
    {
        remapper->page = RemapperPage::menu;   // (with a list, the editor closes to it)
    }
    keep_draft(app);   // (however it closes, the creators' work is kept)
    if (action->back)
    {
        ui_top_page_up(app);   // as the pad's CANCEL: EDIT MAPPING / a creator back to the menu (or the list)
    }
    if (action->controller_step != 0)
    {
        // CONTROLLER: the next one, on its own port (else this one's), where it was.
        std::vector<uint32_t> list = remappable_controllers(&app->input);
        size_t at = 0;
        for (size_t i = 0; i < list.size(); i++)
        {
            at = list[i] == remapper->controller ? i : at;
        }
        if (list.size() >= 2)
        {
            size_t next = action->controller_step > 0 ? (at + 1) % list.size() : (at + list.size() - 1) % list.size();
            uint32_t controller = list[next];
            int32_t port = ports_widget_port_of(&app->input_state.ports_widget, &app->input, controller);
            uint32_t on = port != INPUT_NO_PORT ? static_cast<uint32_t>(port) : remapper->port;
            remapper_close(remapper, &app->input);
            app_open_remapper(app, on, controller, false);
        }
        return;
    }
    if (action->test)
    {
        // TEST: to the game to try it; REMAP held there comes back (Andrés, 2026-12-17).
        app->input_state.remap_trip = true;
        app_enter_game(app);
        return;
    }
    if (action->close)
    {
        app_close(app, UiLayer::remapper);
    }
}

// --- TEST ----------------------------------------------------------------------

// What goes back from the game: a pad's REMAP (START), a keyboard's START
// (it has no REMAP: Andrés, 2026-12-25).
InputAction app_remap_back_action(const App* app, uint32_t controller)
{
    const InputDevice* device = controller < app->input.controllers.size()
                                    ? input_devices_find_const(&app->input.devices, app->input.controllers[controller].device_id)
                                    : nullptr;
    return device != nullptr && device->kind == InputDeviceKind::keyboard ? InputAction::pad_start : InputAction::hotkey_remap;
}

// To the game and back (Andrés, 2026-12-17): REMAP held (a pad's START) by who
// drives the UI, on the remapper's pages that don't read the buttons
// themselves, or its TEST, closes everything to try it; held in the game
// (app_remap_back_action), it opens again where it was. (Watched only then: a
// START in the game is the game's.)
void app_remap_trip(App* app, bool remapper_top)
{
    Remapper* remapper = &app->input_state.remapper;
    InputHold* hold = &app->input_state.remap_trip_hold;
    uint64_t now = SDL_GetTicks();
    bool ui_up = ui_top(&app->ui) != UiLayer::none;
    bool listening = remapper->page == RemapperPage::wizard || app->input_state.remapper_capture.active ||
                     app->input_state.remapper_recorder.state != MacroRecording::off;
    bool held = false;
    for (uint32_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device == nullptr || !device->connected)
        {
            continue;
        }
        bool keyboard = device->kind == InputDeviceKind::keyboard;
        // In the game: the keyboard, a pad driving the UI or the one being
        // remapped (its START: the game gets it too, fine; Andrés, 2026-12-17).
        bool may = remapper_top ? input_controller_drives_ui(&app->input, c)
                                : (!ui_up && (keyboard || input_controller_drives_ui(&app->input, c) || c == remapper->controller));
        InputAction key = remapper_top ? InputAction::hotkey_remap : app_remap_back_action(app, c);
        held = held || (may && input_controller_action_held(&app->input, c, key));
    }
    if (remapper_top)
    {
        app->input_state.remap_trip = false;   // (back in it, however)
    }
    if (remapper_top && !listening)
    {
        if (input_hold_update(hold, held, now, INPUT_LONG_PRESS_MS))
        {
            app->input_state.remap_trip = true;
            app_enter_game(app);   // (the remapper keeps its place)
        }
        return;
    }
    if (!ui_up && app->input_state.remap_trip && game_running(app))
    {
        if (input_hold_update(hold, held, now, INPUT_LONG_PRESS_MS))
        {
            app->input_state.remap_trip = false;
            app_open_remapper(app, remapper->port, remapper->controller, false);
        }
        return;
    }
    // Watching nothing: what is down now (the START that opened it) isn't a hold.
    *hold = InputHold{};
    hold->fired = held;
}

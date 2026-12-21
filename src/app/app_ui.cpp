#include "app_ui.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

#include <SDL3/SDL.h>

#include "ui_toolkit.h"

#include "about_window.h"
#include "continue_window.h"
#include "app_window.h"
#include "continue_panel.h"
#include "core_catalog.h"
#include "core_config_window.h"
#include "core_options_ui.h"
#include "core_update_all.h"
#include "core_updater.h"
#include "cores_window.h"
#include "debug_preview.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "frame_timing.h"
#include "guest_window.h"
#include "button_guide.h"
#include "input_devices.h"
#include "libretro_input.h"
#include "input_layouts.h"
#include "input_sdl_mapping.h"
#include "input_net.h"
#include "input_window.h"
#include "libretro.h"
#include "map_window.h"
#include "menus.h"
#include "mobile_home.h"
#include "net_access.h"
#include "net_guest.h"
#include "net_host.h"
#include "net_service.h"
#include "net_share_link.h"
#include "app_overlay.h"
#include "onscreen_pad.h"
#include "pair_window.h"
#include "pairing.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui_controls.h"   // retro_ui_window_take_closed_all
#include "piccolo_version.h"
#include "ports_widget.h"
#include "pad_pictures.h"
#include "quick_menu.h"
#include "remapper.h"
#include "remapper_widget.h"
#include "core_config_editors.h"
#include "safe_start_window.h"
#include "settings.h"
#include "settings_error_window.h"
#include "settings_window.h"
#include "settings_rail.h"
#include "shader_check_view.h"
#include "share_browser.h"
#include "file_manager_window.h"
#include "text_input.h"
#include "text_input_window.h"
#include "touch_device.h"   // an on-screen pad has no remap
#include "ui_mode.h"
#include "web_pad.h"

#include "app_continue.h"
#include "app_debug.h"
#include "app_files.h"
#include "app_game.h"
#include "app_guest.h"
#include "app_input.h"
#include "app_menus.h"
#include "app_net.h"
#include "app_pair.h"
#include "app_picture.h"
#include "app_screenshots.h"
#include "app_settings.h"
#include "app_web.h"
#include "app_shaders.h"
#include "app_share.h"
#include "app_states.h"
#include "app_ui_modes.h"

// ---------------------------------------------------------------------------
// The frame's UI: updates, view, (ui_draw), apply. None of these draw: a
// different GUI toolkit would leave them as they are.
// ---------------------------------------------------------------------------

// Before the view: what moves on its own each frame (placing the picture and
// the touch gamepad, the windows' polling of jobs and connections), in the
// order the loop always did it.
void app_ui_update(App* app, AppUiFrame* frame, UiView* view)
{
    // Where the touch gamepad goes (under the picture upright, if it fits),
    // before the picture is placed.
    {
        const retro_game_geometry* geometry = &app->session.host->av_info.geometry;
        float aspect = geometry->aspect_ratio > 0.0f ? geometry->aspect_ratio
                     : geometry->base_height > 0 ? static_cast<float>(geometry->base_width) / static_cast<float>(geometry->base_height)
                                                 : 4.0f / 3.0f;
        onscreen_pad_place(&app->input_state.onscreen_pad, &app->input_state.touch_device, app->ui_derived.overlay_active, aspect,
                           view->screen_width, view->screen_height);
        menu_button_place(&app->input_state.menu_button, &app->input_state.onscreen_pad,
                          app->ui_derived.overlay_active && !PICCOLO_BROWSER, view->screen_width, view->screen_height);
    }
    prepare_game_picture(app, view);   // background, behind everything
    continue_card_update(app, view);
    // The browser's page: its strip hides while a game is played, and an
    // upright phone gives the picture only the height its shape needs. The
    // page's own QUICK MENU is over the game: nothing moves under it.
    bool page_menu = quick_menu_up(app) && app->modes.quick_menu.page_draws;
    web_pad_tell_page(game_has_keyboard(app) || page_menu, app->picture.shown_aspect);
    web_pad_set_vibrate(settings_get_bool(&app->settings, PICCOLO_TOUCH_PAD_VIBRATE));
    // The touch gamepad over the game, a GAME-mode device (it takes touches
    // only in GAME), or its EDIT LAYOUT (MAIN MENU's top window, drawn by
    // the overlay). The floating ☰ opens the QUICK MENU, with or without it.
    // STYLE (per core / game): made again only when it changes. AUTO ("",
    // the default) is the game's controller (auto_layout: NES / Game Boy,
    // SUPER NINTENDO in their MINIMAL arrangement), else the RetroPad.
    {
        const char* style = settings_get_text(&app->settings, PICCOLO_TOUCH_PAD_STYLE);
        const InputLayout* layout = style[0] == '\0' ? auto_layout(app) : find_layout_by_name(&app->files.layouts, style);
        std::string made_from = style[0] == '\0' ? "AUTO:" + (layout != nullptr ? layout->id : std::string()) : style;
        if (app->input_state.onscreen_pad.style_name != made_from)
        {
            onscreen_pad_set_style(&app->input_state.onscreen_pad, layout, made_from.c_str());
        }
    }
    // The page pad's burger menu (the browser, no keyboard needed): MAIN MENU
    // like the MAIN MENU hotkey; QUICK MENU like the QUICK MENU hotkey in a
    // game, back from anything else; GAME DVR and DEVICES as the touch
    // pad's own. Taken before drawing, as the hotkeys are (they came right
    // after the touch gamepad's own picks when those were applied in the
    // middle of drawing).
    if (web_pad_take_main_menu())
    {
        app_toggle_main_menu(app);
    }
    if (web_pad_take_quick_menu() && game_running(app))
    {
        app_toggle_widget(app, UiLayer::quick_menu);
    }
    if (web_pad_take_game_dvr() && game_has_keyboard(app))
    {
        open_game_dvr(app);
    }
    // DEVICES from any mode, like the DEVICES hotkey (the page's pad
    // shows in the menus too).
    if (web_pad_take_controllers())
    {
        open_controllers(app);
    }
    // SETTINGS > NETWORK's hosts list (our client side): SHARE's connection
    // knows it, started for it.
    frame->hosts_known = false;
    if (app->settings_state.settings_window.open && app->settings_state.settings_window.page == SettingsPage::network && start_share_link(app))
    {
        net_share_link_status(&app->share.link, &view->settings_hosts);
        net_share_link_set_beacon(&app->share.link, settings_get_text(&app->settings, PICCOLO_NET_BEACON));
        frame->hosts_known = true;
    }
    // The one SCOPE of every settings view: picked again when a game starts or ends.
    settings_view_scope(&app->settings, &app->settings_state.scope);
    app_web_update(app);   // the browser: SETTINGS and the QUICK MENU in the page
    if (quick_menu_drawn_here(app))   // (the page's has GLOBAL too: SETTINGS opens from it)
    {
        settings_view_scope_quick_menu(&app->settings, &app->settings_state.scope);   // it never offers GLOBAL
    }
    settings_window_update(&app->settings_state.settings_window);
    file_picker_update(&app->settings_state.picker, &app->game.catalog);
    // The desktop's window or the panel (quick_menu.h), for the real one and MENU > DEBUG's.
    bool quick_window = quick_menu_window_style(app->phone_ui, ui_toolkit_console(), app->debug.quick_menu_panel);
    app->modes.quick_menu.window = quick_window;
    app->debug.debug_previews.quick.window = quick_window;
    quick_menu_update(&app->modes.quick_menu, &app->session);
    if (quick_menu_up(app))
    {
        app->modes.quick_menu_presets = app->modes.quick_menu.page == QuickMenuPage::picture && app->modes.quick_menu_presets;
        if (app->modes.quick_menu.page == QuickMenuPage::picture && !app->modes.quick_menu_presets)
        {
            app->modes.quick_menu_presets = true;   // once each time the tab opens
            quick_menu_read_presets(&app->modes.quick_menu, &app->shaders.preset_folders, shader_extension(app));
        }
    }
    if (!game_running(app))
    {
        app->modes.core_config.open = false;   // the core it configured is gone
    }
    frame->config_now = SDL_GetTicks();
    core_config_window_update(&app->modes.core_config, &app->modes.remap_capture, &app->modes.macro_recorder, &app->input,
                              app->session.host, frame->config_now);
    // The remapper's CONTROLS instance (EDIT MAPPING's SET, a creator's RECORD).
    RemapperPage remapper_page = app->input_state.remapper.page;
    if (remapper_page == RemapperPage::edit || remapper_page == RemapperPage::combo || remapper_page == RemapperPage::macro)
    {
        core_config_window_update(&app->input_state.remapper_config, &app->input_state.remapper_capture,
                                  &app->input_state.remapper_recorder, &app->input, app->session.host, frame->config_now);
    }
    file_picker_update(&app->shaders.picker, &app->game.catalog);
    frame->dvr_now = SDL_GetTicks();
    dvr_widget_name_keys(&app->game.dvr, &app->input, &app->input_state.input_sdl, &app->files.layouts);
    dvr_widget_prepare(&app->game.dvr, &app->game.rewind, &app->strings, app->input_state.onscreen_pad.touch_screen,
                       app->input_state.button_guide.driver == ButtonGuideDriver::gamepad ||
                           app->input_state.button_guide.driver == ButtonGuideDriver::keyboard,
                       frame->dvr_now);
    // The core downloader: pick up what finished; the catalog sees
    // installed or removed cores right away.
    core_updater_poll(&app->settings_state.core_updater);
    if (app->settings_state.core_updater.cores_changed)
    {
        app->settings_state.core_updater.cores_changed = false;
        core_catalog_scan(&app->game.catalog, game_running(app) ? app->session.host : nullptr);
    }
    cores_window_update(&app->settings_state.cores_window, &app->settings_state.core_updater);
    if (app->settings_state.cores_window.open)
    {
        CoresShow cores_show = cores_window_show(&app->settings);
        core_update_all_step(&app->settings_state.update_all, &app->settings_state.core_updater, &cores_show,
                             app->game.running_core_file);
    }
    // SHARE: this side from our folders, the other from the connection.
    if (app->share.file_manager_window.open)
    {
        share_update(app, &view->share_line);
        const NetShareLinkStatus* share_link = nullptr;   // nullptr: no connection
        if (net_share_link_started(&app->share.link))
        {
            share_link = &app->share.status;
        }
        app->share.file_manager_window.mirror_folders = settings_get_bool(&app->settings, PICCOLO_SHARE_MIRROR_FOLDERS);
        share_browser_update(&app->share.browser, &app->share.folders, share_link);
    }
    // TOOLS > PAIR... (PAIR WITH A HOST on SHARE's connection). Also while
    // closed: a request opens it. However it opened (the menu, SHARE's PAIR,
    // a request, a pairing), FILE TRANSFER's connection starts here, the one
    // place, so PAIR WITH A HOST never finds it missing.
    if (app->share.pair_window.open || app->share.pair_window.panel || quick_menu_pairing_up(&app->modes.quick_menu))
    {
        start_share_link(app);
    }
    pair_update(app);
    {
        const NetShareLinkStatus* pair_link = nullptr;   // nullptr: networking couldn't start
        if (net_share_link_started(&app->share.link))
        {
            pair_link = &app->share.status;
        }
        pair_window_update(&app->share.pair_window, &app->share.pairing, &app->share.link, pair_link,
                           pair_request_in_game(app), SDL_GetTicks());
        quick_menu_follow_pairing(&app->modes.quick_menu, &app->share.pair_window, &app->share.pairing);
    }
    app_web_take_windows(app);   // the browser: those the page draws
    // The debug window's preview of a window ends when the real one opens.
    debug_preview_update(&app->debug.debug_previews, app->share.pair_window.open, app->debug.about_window.open, app->guest.guest_window.open,
                         app->modes.quick_menu.open, app->files.settings_error_open, app->input_state.ports_widget.open, app->game.dvr.open,
                         app->settings_state.cores_window.open, app->share.file_manager_window.open,
                         app_link_ui_open(app), app->views.manager_open);
    frame->input_now = SDL_GetTicks();
    input_window_update(&app->input_state.input_window, &app->input_state.bind_capture, &app->input, frame->input_now);
    frame->map_now = SDL_GetTicks();
    map_window_update(&app->input_state.map_window, &app->input, frame->map_now);
}

// The phone's HOME and ☰ (mobile_home.h). HOME while no game runs; ☰ over
// it when opened, or over a paused game whenever MAIN MENU has nothing open
// (the QUICK MENU's MAIN MENU: Andrés, 2026-11-25, the way back to the game must show).
// The remapper widget: the controller and the core's device on the port
// (their names and drawings), who drives the menus, SCOPE and CORE DEVICE,
// REMAP ALL's answers, and CONTROLS' state for EDIT MAPPING and the creators.
// The remapper's CONTROLLER choices: the controllers connected that have
// buttons (no mouse, none ignored) (Andrés, 2026-12-17).
static std::vector<uint32_t> remappable_controllers(const InputSystem* input)
{
    std::vector<uint32_t> list;
    for (uint32_t c = 0; c < input->controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[c].device_id);
        if (device != nullptr && device->connected && device->kind != InputDeviceKind::mouse && !input_devices_ignored(device) &&
            !touch_device_screen_pad(device))   // (an on-screen pad has no remap)
        {
            list.push_back(c);
        }
    }
    return list;
}

static void remapper_view(App* app, UiView* view)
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
    state->other_controllers = remappable_controllers(input).size() >= 2;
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
    std::snprintf(state->device, sizeof(state->device), "%s", device_name != nullptr ? device_name : "RETROPAD");
    // Its drawing (pad_pictures.h's table, else the RetroPad's).
    const PadPictureRow* picture = pad_picture_find(&app->files.pad_pictures, input->core_name.c_str(), device_name, joypad);
    state->emulated = picture != nullptr ? input_layouts_find(&app->files.layouts, picture->layout.c_str()) : nullptr;
    state->picture_kind = picture != nullptr ? picture->kind : PadPictureKind::pad;
    if (picture != nullptr)
    {
        // The row's name for the TO: caption, in piccolo's language.
        const char* language = piccolo_language_code(piccolo_settings_language(&app->settings));
        std::snprintf(state->picture_name, sizeof(state->picture_name), "%s", pad_picture_name(picture, language));
    }
    state->has_game = !input->game_name.empty();
    state->game_scope = remapper_game_scope(remapper, input);
    // The C / G boxes (Andrés, 2026-12-17): a remap of the core's that changes
    // something, and this game's own.
    if (remapper->controller < input->controllers.size() && remapper->port < INPUT_PORT_COUNT)
    {
        std::string profile_id = input_controller_profile_id(input, remapper->controller);
        const InputCoreProfile* core =
            input_core_profile(input, input->core_name.c_str(), "", input->port_devices[remapper->port], profile_id);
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
            state->lit = pad_picture_control(wizard->actions[wizard->at], &state->minus);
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
                    input_window_source_label(sdl, device, state->physical, input_profile(input, id),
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
        state->seconds_left = remap_wizard_seconds_left(wizard, input, now_ms);
        state->intro_progress = remap_wizard_intro_progress(wizard, input, now_ms);
        state->bind_progress = remap_wizard_bind_progress(wizard, input, now_ms);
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
// creators' presses (CONTROLS' apply on the remapper's instance; BIND ALL
// there is REMAP ALL). A creator whose editor closed (SAVE, CANCEL): its
// list when it opened on one, else the menu.
static void remapper_apply(App* app, RemapperWidgetAction* action, uint64_t now_ms)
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
                open_macro_editor(config, nullptr);
            }
            else if (!remapper->creator_list)
            {
                open_combo_editor(config, nullptr);
            }
        }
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
    CoreConfigRequest request = core_config_window_apply(config, &app->input_state.remapper_capture,
                                                         &app->input_state.remapper_recorder, &action->config, &app->input,
                                                         app->session.host, &app->settings, now_ms);
    if (action->set_device)
    {
        app_remapper_controls(app);   // the new device's buttons
        remapper_device_changed(remapper, app->session.host->port_devices[remapper->port]);   // (its place goes)
    }
    if (request == CoreConfigRequest::remap_wizard && remapper->page == RemapperPage::edit)
    {
        remapper->page = RemapperPage::menu;   // BIND ALL: REMAP ALL
        remapper_choose(remapper, &app->input, RemapperItem::remap_all, now_ms);
    }
    if (((remapper->page == RemapperPage::combo && !config->combo_editing) ||
         (remapper->page == RemapperPage::macro && !config->macro_editing)) &&
        !remapper->creator_list)
    {
        remapper->page = RemapperPage::menu;   // (with a list, the editor closes to it)
    }
    app_remapper_keep_draft(app);   // (however it closes, the creators' work is kept)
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

static void phone_view(const App* app, bool main_menu, MobileHomeState* state)
{
    bool running = game_running(app);
    bool nothing_open = ui_top(&app->ui) == UiLayer::main_menu;
    state->strings = &app->strings;
    state->home_shown = main_menu && !running && !debug_preview_covers_screen(&app->debug.debug_previews);
    state->menu_in_game = main_menu && running && nothing_open;
    state->menu_shown = nothing_open && (state->menu_in_game || (state->home_shown && app->input_state.mobile_home.menu_open));
    // SETTINGS' pages and INPUT's: a level of the one panel, drawn inside it
    // (Andrés, 2026-12-21: "todo es un solo stack"), not windows over it.
    // (IMAGE SETTINGS stays a window of its own.)
    UiLayer top = ui_top(&app->ui);
    const SettingsWindow* settings_window = &app->settings_state.settings_window;
    bool settings_page = top == UiLayer::settings && settings_window->open && !settings_window->image_open;
    bool input_page = top == UiLayer::input && app->input_state.input_window.open;
    state->hosted = settings_page || input_page;
    state->hosted_input = input_page;
    state->hosted_title = piccolo_text(&app->strings, input_page ? Str::input_title : settings_rail_group_title(settings_window->page));
    state->menu_shown = state->menu_shown || state->hosted;
    state->panel_back = state->menu_in_game && ui_is_open(&app->ui, UiLayer::quick_menu);   // ◀: the QUICK MENU under it
    state->panel_was_up = app->modes.panel_last != PanelLevel::none;   // another level of the one panel: no slide
    app_panel_strip(app, &state->strip);   // SETTINGS' list: the QUICK MENU's tabs up the strip
    state->games = app->menus.recent_rows.data();
    state->game_count = static_cast<int32_t>(app->menus.recent_rows.size());
    state->load_game_id = static_cast<int32_t>(MenuAction::load_game);
    state->clear_recents_id = static_cast<int32_t>(MenuAction::clear_recents);
    state->front = state->home_shown && nothing_open && !state->menu_shown && !ui_toolkit_has_popup();
    ButtonGuideDriver driver = app->input_state.button_guide.driver;
    state->keys = driver == ButtonGuideDriver::gamepad || driver == ButtonGuideDriver::keyboard;
    state->menus = app->menus.bar.data();
    state->menu_count = 1 + menus_count();
}

// PARAMETERS: the shader's own, at PICTURE's scope.
static void params_window_state(const App* app, ParamsWindowState* state)
{
    state->strings = &app->strings;
    state->params = shader_preset_params(app);
    state->shader = &app->shaders.params_shader;
    state->scope = app->settings_state.scope.layer;
    state->has_core = app->game.core_name[0] != '\0';
    state->has_folder = !app->settings.folder_section.empty();
    state->has_game = state->has_core && app->game.game_name[0] != '\0';
    adjust_panel_room(app, &state->game_width, &state->game_height);
}

static void params_window_changes(App* app, const ParamsWindowState* state, const ParamsWindowAction* action)
{
    if (params_window_apply(action, state, &app->settings))
    {
        app->modes.quick_menu.config_used = true;   // saved when it closes
    }
    if (action->panel.set_scope)
    {
        app->settings_state.scope.layer = action->panel.scope;   // the app's one SCOPE
    }
}

// QUICK MENU > REMOTE PLAY: PAIRING's devices and process, INVITE's guests.
static void quick_remote_view(App* app, UiView* view)
{
    const QuickMenu* menu = &app->modes.quick_menu;
    if (!menu->open || menu->page != QuickMenuPage::remote)
    {
        return;
    }
    QuickMenuState* quick = &view->quick;
    quick->pair = &view->pair;   // (filled with PAIR's own, below)
    quick->pair_window = &app->share.pair_window;
    quick->pairing = &app->share.pairing;
    quick->session = &app->guest.session;
    const NetShareLinkStatus* link = net_share_link_started(&app->share.link) ? &app->share.status : nullptr;
    NetAccess* access = app->net.running ? &app->net_service.access : nullptr;
    if (access != nullptr)
    {
        net_service_lock(&app->net_service);
    }
    guest_window_state(&quick->guest, access, &app->net.input_net, &app->input, game_running(app), net_enabled_now(app),
                       app->net.port,
                       !app->net.beacon_applied.empty(), &app->strings);
    if (quick_menu_pairing_up(menu) || menu->window)   // (the window lists the paired devices on the tab)
    {
        net_window_state(&view->quick_net, &app->settings, &app->strings, access, link, net_listen_failed_port(app),
                         net_discovery_failed_port(app),
                         app->net.fingerprint, &app->remote.speed_results, net_internet_now(app),
                         net_app_kind_offers(NetAppKind::piccolo), net_app_kind_uses(NetAppKind::piccolo));
        quick->net = &view->quick_net;
    }
    if (access != nullptr)
    {
        net_service_unlock(&app->net_service);
    }
}

// What was done there.
static void quick_remote_apply(App* app, const UiView* view, QuickMenuAction* action)
{
    QuickMenu* menu = &app->modes.quick_menu;
    PairWindow* window = &app->share.pair_window;
    guest_apply(app, &action->guest);
    if (view->quick.net != nullptr)
    {
        bool running = app->net.running;
        if (running)
        {
            net_service_lock(&app->net_service);
        }
        NetShareLink* link = net_share_link_started(&app->share.link) ? &app->share.link : nullptr;
        net_window_apply(&action->net, &app->settings, running ? &app->net_service.access : nullptr, link, &app->share.status);
        if (running)
        {
            net_service_unlock(&app->net_service);
        }
    }
    if (!window->panel)
    {
        menu->pair_cancel = false;
        return;
    }
    if (action->type_digit >= 0)
    {
        quick_menu_type_digit(window, static_cast<uint32_t>(action->type_digit));
    }
    if (action->type_delete)
    {
        quick_menu_type_delete(window);
    }
    if (action->pair.press == PairWindowPress::pair)
    {
        window->enter_selected = action->pair_with_code;
    }
    if (menu->pair_cancel)
    {
        action->pair = PairWindowAction{};
        action->pair.press = PairWindowPress::cancel;
        menu->pair_cancel = false;
    }
    action->pair.mode = window->mode;
    pair_apply(app, &action->pair);
}

// Its pages follow the process; left any other way (the tab, the menu closed), it is closed as PAIR's window is.
static void quick_pairing_follow(App* app)
{
    QuickMenu* menu = &app->modes.quick_menu;
    PairWindow* window = &app->share.pair_window;
    if (window->panel && !app->web.pairing && !quick_menu_pair_process_up(menu))   // (the browser's page follows its own)
    {
        PairWindowAction action;
        pair_window_back_action(window, &app->share.pairing, &action);
        pair_apply(app, &action);
    }
}

constexpr uint64_t STATISTICS_TEST_MS = 8000;

// MENU > DEBUG's card: made-up numbers, all well or with late frames.
static void statistics_preview(bool late, FpsMeter* meter, FpsMeterFacts* facts)
{
    constexpr float PERIOD_MS = 1000.0f / 60.0f;
    meter->has_numbers = true;
    meter->core_fps = late ? 57.2 : 60.0;
    meter->screen_hz = 60.0;
    meter->work_ms = late ? 14.9 : 6.1;
    for (uint32_t i = 0; i < 60; i++)
    {
        float late_ms = i % 23 == 5 ? 2.0f * PERIOD_MS : (i == 40 ? 3.0f * PERIOD_MS : PERIOD_MS);
        meter->times_ms[i] = late ? late_ms : PERIOD_MS;
    }
    meter->times_next = 60;
    meter->times_count = 60;
    meter->caught_up = late ? 3 : 0;
    meter->missed = late ? 4 : 0;
    meter->underruns = late ? 1 : 0;
    facts->target_fps = 60.0;
    facts->period_ms = static_cast<double>(PERIOD_MS);
    facts->audio_queued_ms = late ? 96 : 64;
    facts->audio_target_ms = 64;
    facts->audio_automatic = true;
    facts->frame_delay_ms = late ? 0 : 4;
    facts->frame_delay_automatic = true;
    facts->frame_delay_searching = late;
    facts->frame_delay_can_search = true;
}

bool app_statistics_preview(const App* app)
{
    return app->debug.statistics_test != 0 && SDL_GetTicks() - app->debug.statistics_test_ms < STATISTICS_TEST_MS;
}

// STATISTICS' level; OFF is DETAILED, what PICCOLO_SHOW_FPS=1 shows then.
FpsMeterLevel app_statistics_level(uint32_t statistics)
{
    switch (statistics)
    {
    case PICCOLO_STATISTICS_FPS:
        return FpsMeterLevel::fps;
    case PICCOLO_STATISTICS_TIMING:
        return FpsMeterLevel::timing;
    default:
        return FpsMeterLevel::detailed;
    }
}

// STATISTICS' card (fps_meter.h): the meter's numbers, the timing's and the sound's.
void app_statistics_card(const App* app, bool preview, uint32_t statistics, FpsMeterCard* card)
{
    FpsMeterWords words = {};
    words.core = piccolo_text(&app->strings, Str::hud_core);
    words.screen = piccolo_text(&app->strings, Str::hud_screen);
    words.work = piccolo_text(&app->strings, Str::hud_work);
    words.renderer = piccolo_text(&app->strings, Str::hud_renderer);
    words.last_second = piccolo_text(&app->strings, Str::hud_last_second);
    words.audio = piccolo_text(&app->strings, Str::hud_audio);
    words.frame_delay = piccolo_text(&app->strings, Str::hud_frame_delay);
    words.searching = piccolo_text(&app->strings, Str::hud_searching);
    words.latency = piccolo_text(&app->strings, Str::hud_latency);
    words.optimize = piccolo_text(&app->strings, Str::frame_delay_optimize);
    words.caught_up = piccolo_text(&app->strings, Str::hud_caught_up);
    words.missed = piccolo_text(&app->strings, Str::hud_missed);
    words.underruns = piccolo_text(&app->strings, Str::hud_underruns);
    words.automatic = piccolo_text(&app->strings, Str::value_latency_auto);
    FpsMeterFacts facts = {};
    facts.renderer = app->shell.api == GpuApi::vulkan ? "VULKAN" : (PICCOLO_BROWSER ? "WEBGL" : "OPENGL ES");   // (names: not translated)
    if (!PICCOLO_BROWSER)   // (the browser waits for the screen its own way: no LATENCY settings there)
    {
        uint32_t preset = piccolo_settings_latency_preset(&app->settings, SettingLayer::game);
        facts.latency_preset = piccolo_text(&app->strings, piccolo_settings_latency_preset_name(preset));
    }
    if (preview)
    {
        FpsMeter meter;
        statistics_preview(app->debug.statistics_test == 2, &meter, &facts);
        fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, card);
        return;
    }
    const CoreSession* session = &app->session;
    facts.target_fps = session->host->av_info.timing.fps;
    facts.period_ms = fps_meter_period_ms(session->timing.effective == TimingMode::vsync, facts.target_fps, session->timing.display_hz);
    facts.audio_queued_ms = audio_output_level_ms(&session->audio);
    facts.audio_target_ms = static_cast<uint32_t>(session->audio.rate.target_ms);
    facts.audio_automatic = session->audio.rate.automatic;
    facts.frame_delay_ms = app->picture.frame_delay_ms;
    facts.frame_delay_automatic = settings_get_bool(&app->settings, PICCOLO_LATENCY_FRAME_DELAY_AUTO);
    const AutoFrameDelay* auto_delay = &app->picture.auto_delay;
    facts.frame_delay_can_search = frame_delay_can_search(app);
    facts.frame_delay_searching = facts.frame_delay_can_search && auto_delay->started && !auto_delay->locked;
    fps_meter_card(&app->picture.fps_meter, app_statistics_level(statistics), &facts, &words, card);
}

// Everything the frame shows, as plain data (ui.h), after the updates: no
// GUI calls, nothing changes but what the states themselves fill in.
void app_ui_view(App* app, AppUiFrame* frame, UiView* view)
{
    view->game_alone = rewind_measuring(app);
    onscreen_pad_state(&view->pad, &app->settings, &app->strings);
    view->menu_button = app->input_state.menu_button;
    view->overlay.strings = &app->strings;
    view->overlay.choices = &app->input_state.overlay.choices;
    view->overlay.glyphs = &app->input_state.onscreen_pad.glyphs;
    view->overlay.game_scope = app->input_state.overlay.game_scope;
    view->overlay.game = !app->input_state.overlay.game.empty();
    // ROTATE during play: gone once the time is up, the window matches the
    // device or play stops.
    {
        uint64_t now_ms = SDL_GetTicks();
        rotate_widget_update(&app->input_state.rotate_widget, view->screen_height > view->screen_width,
                             app->phone_ui && game_has_keyboard(app), now_ms);
        view->rotate = app->input_state.rotate_widget.chip;   // a tap hides the copy; actions->rotate the real one
        view->rotate_now_ms = now_ms;
    }
    // (EDIT LAYOUT has the whole screen: no menu bar meanwhile.)
    bool main_menu = ui_menu_shown(&app->ui) && !app->input_state.onscreen_pad.editor.active;
    // The phone has HOME and ☰ instead of the bar.
    float game_width = 0.0f;   // (a panel beside the game: no bar over it)
    float game_height = 0.0f;
    view->menu_shown = main_menu && !app->phone_ui && !adjust_panel_room(app, &game_width, &game_height);
    // These take the controllers themselves: out of sight under anything else.
    view->quick_shown = quick_menu_drawn_here(app);
    view->ports_shown = ui_top(&app->ui) == UiLayer::ports;
    view->dvr_shown = ui_top(&app->ui) == UiLayer::dvr;
    view->remapper_shown = ui_top(&app->ui) == UiLayer::remapper;
    view->phone = app->phone_ui;
    if (app->phone_ui)
    {
        phone_view(app, main_menu, &view->mobile_home);
    }
    app->modes.panel_last = app_panel_level(app);   // what the one panel shows this frame (none: it isn't up)
    ports_widget_state(&view->ports_tabs, &app->strings, view->menu_shown, false, false, SDL_GetTicks());
    view->ports_tabs.front = app->phone_ui && main_menu;   // HOME and the pages are windows over the whole screen
    button_guide_fill(app, &view->guide);
    snow_fill(app, view);
    hud_fill(app, view);
    continue_card_view(app, view);
    view->backdrop = menu_backdrop(app);
    view->menus = app->menus.bar.data();
    view->menu_count = 1 + menus_count();
    view->open_first_menu = app->menus.open_first_menu;

    settings_view(app, view, frame);
    file_picker_state(&view->picker, &app->settings_state.picker, &app->game.catalog, &app->strings);
    app_quick_menu_state(app, &view->quick);
    view->quick.params = shader_preset_params(app);
    params_window_state(app, &view->params);
    params_window_update(&app->modes.params, &view->params, &app->settings);
    quick_remote_view(app, view);
    core_options_state(app, &view->config_options);
    core_config_window_state(&view->config, &app->modes.core_config, &app->strings, &view->config_options, &app->input,
                             app->session.host, &app->settings, &app->input_state.input_sdl, &app->files.layouts, app->game.core_name,
                             app->game.game_name, app->shaders.library.loaded, frame->config_now);
    view->config.scope = &app->settings_state.scope.layer;
    view->quick.config = &view->config;
    file_picker_state(&view->shader_picker, &app->shaders.picker, &app->game.catalog, &app->strings);
    // A phone held upright: DEVICES has a row per port (five columns don't fit).
    bool upright_phone = app->phone_ui && view->screen_height > view->screen_width;
    // (Touch or the mouse used last: REMAP and DONE on the board, r2a049.)
    bool pointer_last = app->input_state.button_guide.driver == ButtonGuideDriver::mouse ||
                        (app->phone_ui && app->input_state.button_guide.driver == ButtonGuideDriver::none);
    ports_widget_state(&view->ports_board, &app->strings, view->menu_shown, upright_phone, pointer_last, SDL_GetTicks());
    float game_aspect = game_running(app) ? static_cast<float>(app->session.host->av_info.geometry.aspect_ratio) : 0.0f;
    app->game.dvr.core_aspect = game_aspect;
    dvr_widget_state(&view->dvr, &app->game.dvr, &app->game.rewind, &app->strings, app->phone_ui, game_aspect);
    remapper_view(app, view);
    core_options_state(app, &view->manager);
    cores_window_state(&view->cores, &app->settings_state.core_updater, &app->game.catalog, &app->settings, &app->strings,
                       app->game.running_core_file);

    view->share_shown = app->share.file_manager_window.open;
    if (view->share_shown)
    {
        const NetShareLinkStatus* share_link = nullptr;   // nullptr: no connection
        if (net_share_link_started(&app->share.link))
        {
            share_link = &app->share.status;
        }
        ButtonGuideDriver driver = app->input_state.button_guide.driver;
        bool by_keys = driver == ButtonGuideDriver::gamepad || driver == ButtonGuideDriver::keyboard;
        file_manager_window_state(&view->share, &app->strings, settings_get_text(&app->settings, PICCOLO_NET_NAME), share_link, &view->share_line, app->share.pad_alternate,
                                  by_keys);
        app->share.pad_alternate = false;
    }
    view->pair_shown = app->share.pair_window.open;
    if (view->pair_shown || app->share.pair_window.panel)
    {
        const NetShareLinkStatus* pair_link = nullptr;   // nullptr: networking couldn't start
        if (net_share_link_started(&app->share.link))
        {
            pair_link = &app->share.status;
        }
        // The paired devices' file unreadable: the NetAccess knows (its last
        // load), read under the network lock; with networking off, FILE
        // TRANSFER's connection does (the same file: review n14). MENU > DEBUG
        // can fake it.
        bool unreadable = app->debug.debug_previews.devices_unreadable;
        if (app->net.running)
        {
            net_service_lock(&app->net_service);
            unreadable = unreadable || !app->net_service.access.trust_readable;
            net_service_unlock(&app->net_service);
        }
        else if (pair_link != nullptr)
        {
            unreadable = unreadable || !pair_link->trust_readable;
        }
        // (A request shows it over anything, the game paused: ui_derive.)
        pair_window_state(&view->pair, &app->strings, pair_link, app->net.running, net_enabled_now(app), app->net.port,
                          net_internet_now(app), unreadable);
    }
    // TOOLS > REMOTE PLAY: reads the NetAccess, so under the lock.
    view->guest_shown = app->guest.guest_window.open;
    if (view->guest_shown)
    {
        NetAccess* access = app->net.running ? &app->net_service.access : nullptr;
        if (access != nullptr)
        {
            net_service_lock(&app->net_service);
        }
        guest_window_state(&view->guest, access, &app->net.input_net, &app->input, game_running(app),
                           net_enabled_now(app), app->net.port, !app->net.beacon_applied.empty(), &app->strings);
        if (access != nullptr)
        {
            net_service_unlock(&app->net_service);
        }
    }
    input_window_state(&view->input, &app->input, &app->input_state.input_sdl, &app->strings, &app->settings, app->game.core_name,
                       app->game.game_name, &app->files.layouts, frame->input_now);
    view->input.scope = &app->settings_state.scope.layer;
    app_panel_strip(app, &view->input.strip);
    frame->input_was_open = app->input_state.input_window.open;
    map_window_state(&view->map, &app->input_state.map_window, &app->strings, &app->files.layouts, frame->map_now);

    view->safe_start_shown = app->files.safe_start_open;
    if (view->safe_start_shown)
    {
        safe_start_window_state(&view->safe_start, &app->strings, app->files.crashed_core.c_str(),
                                app->files.crashed_after_options);
    }
    view->settings_error_shown = app->files.settings_error_open;
    if (view->settings_error_shown)
    {
        settings_error_window_state(&view->settings_error, &app->strings);
        view->settings_error.files = app->files.settings_error_files;   // built once at start
    }
    view->shader_check_shown = shader_check_asking(app);
    if (view->shader_check_shown)
    {
        // The preset's file name without its folder and extension (the
        // pixel font draws it in capitals).
        std::string name = app->shaders.preset_seen;
        size_t slash = name.find_last_of("/\\");
        name = slash == std::string::npos ? name : name.substr(slash + 1);
        size_t dot = name.rfind('.');
        name = dot == std::string::npos ? name : name.substr(0, dot);
        view->shader_check_preset = name;
        const FrameTiming* timing = &app->session.timing;
        view->shader_check_target_fps = timing->effective == TimingMode::vsync ? timing->display_hz : timing->core_fps;
        view->shader_check_measured_fps = 1e9 / app->shaders.check.measured_ns;
        view->shader_check_text.title = piccolo_text(&app->strings, Str::shader_slow_title);
        view->shader_check_text.speed = piccolo_text(&app->strings, Str::shader_slow_text);
        view->shader_check_text.question = piccolo_text(&app->strings, Str::shader_slow_question);
        view->shader_check_text.keep = piccolo_text(&app->strings, Str::shader_slow_keep);
        view->shader_check_text.revert = piccolo_text(&app->strings, Str::shader_slow_revert_n);
        view->shader_check_asked_ms = app->shaders.check_asked_ms;
        view->shader_check_now_ms = SDL_GetTicks();
    }
    view->text_input_shown = text_input_pending(app);
    if (view->text_input_shown)
    {
        text_input_window_state(&view->text_input, &app->session.host->text_input, &app->strings);
        text_input_window_update(&app->game.text_input_window, &view->text_input);
    }
    about_window_state(&view->about, &app->strings, PICCOLO_VERSION);
    app_link_ui_view(app, view);
    app_views_view(app, view);
    view->debug_shown = app->debug.show_debug_window && !view->game_alone && !debug_preview_covers_screen(&app->debug.debug_previews) &&
                        !debug_preview_shows_panel(&app->debug.debug_previews);
    if (view->debug_shown)
    {
        debug_window_state(app, &view->debug);
    }
    debug_preview_state(&view->preview, &app->debug.debug_previews, &app->strings, PICCOLO_VERSION, app->menus.bar.data(),
                        1 + menus_count(), app->phone_ui,
                        app->phone_ui && view->screen_height > view->screen_width, &view->pad);
    adjust_panel_room(app, &view->preview.params.game_width, &view->preview.params.game_height);
    if (debug_preview_shows_image(&app->debug.debug_previews))
    {
        bool on = app->debug.debug_previews.shown == DebugPreview::image_settings;
        image_window_state(&view->preview.image, &app->settings, &app->strings, SettingLayer::global, true, true);
        image_settings_place(app, &view->preview.image);
        view->preview.image.color = on;
        view->preview.image.geometry = on;
        view->preview.image.controls_available = true;
    }
    uint32_t statistics = piccolo_settings_statistics(&app->settings);
    // Only over a game (Andrés, 2026-12-16): the start screen and the menus
    // without one have no frame rate worth showing. Link consoles run beside
    // console 1's game, so this covers them.
    // In the browser the page draws it (web_quick.h, WebQuickHud).
    bool preview = app_statistics_preview(app);
    // Not over the QUICK MENU on a phone, which takes most of the screen
    // (Andrés, 2026-12-20).
    // The one panel at any level (panel_levels.h), as much as the QUICK MENU.
    // Nor over INPUT REMAPPING, nor over any window or page on a phone
    // (Andrés, 2026-12-21): they cover the game.
    bool under_panel = app_panel_level(app) != PanelLevel::none;
    bool covered = under_panel || remapper_open_now(&app->input_state.remapper) ||
                   (app->phone_ui && ui_top(&app->ui) != UiLayer::none);
    view->fps_shown = !PICCOLO_BROWSER && !covered &&
                      (preview || (game_running(app) && (app->picture.fps_from_env || statistics != PICCOLO_STATISTICS_OFF)));
    if (view->fps_shown)
    {
        if (app->picture.fps_drag.moving)
        {
            view->fps_spot = app->picture.fps_drag.spot;
        }
        else
        {
            piccolo_settings_statistics_spot(&app->settings, view->screen_height > view->screen_width, &view->fps_spot.x,
                                             &view->fps_spot.y);
        }
        app_statistics_card(app, preview, statistics, &view->fps_card);
        view->fps_card.button_held = app->picture.fps_search_held;
        view->fps_card.level_held = app->picture.fps_level_held;
    }
    view->cursor_shown = ui_is_up(app);
    app_web_question(app, view);
}

// The windows' own state, which the drawing may change (all the App's).
void app_ui_windows(App* app, UiWindows* windows)
{
    windows->pad = &app->input_state.onscreen_pad;
    windows->mobile_home = &app->input_state.mobile_home;
    windows->ports = &app->input_state.ports_widget;
    windows->settings = &app->settings_state.settings_window;
    windows->network = &app->settings_state.net_window;
    windows->picker = &app->settings_state.picker;
    windows->quick = &app->modes.quick_menu;
    windows->params = &app->modes.params;
    windows->config = &app->modes.core_config;
    windows->remap_capture = &app->modes.remap_capture;
    windows->macro_recorder = &app->modes.macro_recorder;
    windows->options_ui = &app->settings_state.core_options_ui;
    windows->shader_picker = &app->shaders.picker;
    windows->dvr = &app->game.dvr;
    windows->remapper = &app->input_state.remapper;
    windows->remapper_parts.config = &app->input_state.remapper_config;
    windows->remapper_parts.capture = &app->input_state.remapper_capture;
    windows->remapper_parts.recorder = &app->input_state.remapper_recorder;
    windows->manager_open = &app->settings_state.core_options_manager;
    windows->cores = &app->settings_state.cores_window;
    windows->share = &app->share.file_manager_window;
    windows->share_browser = &app->share.browser;
    windows->pair = &app->share.pair_window;
    windows->pairing = &app->share.pairing;
    windows->guest = &app->guest.guest_window;
    windows->guest_session = &app->guest.session;
    windows->input = &app->input_state.input_window;
    windows->bind_capture = &app->input_state.bind_capture;
    windows->map = &app->input_state.map_window;
    windows->text_input = &app->game.text_input_window;
    windows->about = &app->debug.about_window;
    windows->continue_window = &app->continue_window;
    windows->screen_sheet = &app->views.manager_sheet;
    windows->link_cable = &app->link_ui.memory;
    windows->previews = &app->debug.debug_previews;
}

// What the user did this frame, applied in the order the windows are drawn
// (no GUI calls). What a window changes here, windows drawn after it see
// from the next frame.
void app_apply_ui(App* app, const UiView* view, const AppUiFrame* frame, UiActions* actions)
{
    // The pickers as they were drawn: an earlier apply below may open one
    // again (SETTINGS' CHOOSE FOLDER, CORE CONFIGURATION's shader CHOOSE), and
    // what was clicked in the old one must not land in the new one.
    bool picker_drawn = app->settings_state.picker.open;
    FilePickerMode picker_mode = app->settings_state.picker.mode;
    bool shader_picker_drawn = app->shaders.picker.open;

    app_overlay_apply(app, &actions->overlay);
    onscreen_pad_apply(&app->input_state.onscreen_pad, &actions->pad, &app->settings);
    if (actions->pad.edit_done)
    {
        save_settings(app);   // EDIT LAYOUT's FILL / BORDER / LABELS / BACKGROUND
    }
    app->picture.fps_places = actions->fps_places;
    continue_card_press(app, actions->continue_pressed);
    if (actions->continue_tile >= 0)
    {
        continue_card_choose(app, static_cast<uint32_t>(actions->continue_tile));
    }
    continue_panel_page(&app->continue_panel, actions->continue_page);
    if (actions->rotate && game_has_keyboard(app))
    {
        rotate_widget_hide(&app->input_state.rotate_widget);
        app_window_rotate(app->shell.window);   // the phone's ROTATE, as HOME's
    }

    if (view->menu_shown)
    {
        app->menus.open_first_menu = false;
        apply_menu_pick(app, actions->menu_picked);
    }
    if (view->phone)
    {
        const MobileHomeAction* phone = &actions->mobile_home;
        mobile_home_apply(&app->input_state.mobile_home, phone);
        if (phone->rotate)
        {
            app_window_rotate(app->shell.window);
        }
        if (phone->close_menu && (view->mobile_home.menu_in_game || view->mobile_home.hosted))
        {
            app_panel_close_all(app);   // ×, a tap beside it: back to the game (a page's too, or HOME)
        }
        if (phone->page_back)
        {
            ui_do_back(app);   // a page's ◀: one step back, as B's tap (SETTINGS' list again)
        }
        if (phone->panel_back)
        {
            app_close(app, UiLayer::main_menu);   // ◀: the QUICK MENU under it
        }
        app_panel_switch(app, phone->foot);
        if (phone->level_tab >= 0)
        {
            app_panel_quick_page(app, phone->level_tab);   // a QUICK MENU tab up SETTINGS' strip
        }
        apply_menu_pick(app, phone->picked);
        if (phone->chosen >= 0)
        {
            continue_card_choose_position(app, static_cast<size_t>(phone->chosen));
        }
        continue_card_press(app, phone->continue_pressed);
    }

    settings_apply(app, frame, &actions->settings);
    // LOAD GAME, or CHOOSE FOLDER (opened from SETTINGS).
    FilePickerChoice picked;
    bool choosing_folder = picker_mode == FilePickerMode::folder;
    bool picker_same = picker_drawn && app->settings_state.picker.open && app->settings_state.picker.mode == picker_mode;
    if (picker_same && file_picker_apply(&app->settings_state.picker, &actions->picker, &app->game.catalog, &picked))
    {
        if (choosing_folder)
        {
            choose_folder_done(app, &picked);
        }
        else if (app_link_ui_picked(app, &picked))
        {
            // START A DIFFERENT GAME: a link console started with it (the game stays).
        }
        else
        {
            app->game.pending_start = picked;
            app->game.has_pending_start = true;   // see pending_start
        }
    }
    params_window_changes(app, &view->params, &actions->params);
    app_web_press(app, actions);   // what was pressed in the page's
    quick_menu_apply(&app->modes.quick_menu, &actions->quick, &app->session);
    if (actions->quick.closed && game_running(app))
    {
        app_panel_close_all(app);   // its ×: back to the game, as every panel's (Andrés, 2026-12-21)
    }
    if (view->quick_shown)
    {
        app_panel_switch(app, actions->quick.foot);   // the strip's foot: MAIN MENU, SETTINGS, TOOLS
    }
    if (view->quick_shown && app->modes.quick_menu.page == QuickMenuPage::remote)
    {
        quick_remote_apply(app, view, &actions->quick);
    }
    quick_pairing_follow(app);
    if (quick_menu_up(app))
    {
        actions->config = actions->quick.config;   // CORE OPTIONS, CONTROLS and SHADER in the QUICK MENU: the same apply
    }
    CoreConfigRequest config_request = core_config_window_apply(&app->modes.core_config, &app->modes.remap_capture,
                                                                &app->modes.macro_recorder, &actions->config, &app->input,
                                                                app->session.host, &app->settings, frame->config_now);
    core_options_ui_apply(&app->settings_state.core_options_ui, &actions->config.options, &app->session);
    bool shader_picker_same = shader_picker_drawn;
    if (config_request == CoreConfigRequest::remap_wizard)
    {
        app_open_remapper(app, app->modes.core_config.remap_port, app->modes.core_config.remap_controller, true);
    }
    if (config_request == CoreConfigRequest::choose_shader)
    {
        shader_picker_same = false;   // opened again: this frame's clicks were in the old one
        open_shader_picker(app, app->settings_state.scope.layer);
    }
    if (shader_picker_same)
    {
        shader_picker_apply(app, &actions->shader_picker);
    }
    ports_widget_apply(&app->input_state.ports_widget, &actions->ports, &app->input);
    remapper_apply(app, &actions->remapper, frame->config_now);
    uint64_t played_from_ms = dvr_widget_apply(&app->game.dvr, &app->game.rewind, &actions->dvr, frame->dvr_now);
    if (played_from_ms != 0)
    {
        app->game.played_from_ms = played_from_ms;
    }
    // QUICK MENU's presses: the actions it shares with the GAME menu are the
    // same functions; what stays up afterwards is QUICK MENU's own.
    switch (actions->quick.press)
    {
    case QuickMenuPress::save:
    {
        bool saved = save_state_with_thumbnail(app);   // QUICK MENU stays: the slot's new picture shows
        report_session(app, saved, true);
        break;
    }
    case QuickMenuPress::load:
    {
        if (app_second_refuse_time_travel(app))
        {
            break;
        }
        bool loaded = load_state_keeping_undo(app);
        if (loaded)
        {
            app_enter_game(app);   // back to the game
        }
        report_session(app, loaded, true);
        break;
    }
    case QuickMenuPress::undo_save:
    {
        uint32_t slot = app->modes.quick_menu.slot;   // the slot selected there
        report_undo_save(app, undo_save_state(app, slot), slot);   // QUICK MENU stays: the picture shows it
        break;
    }
    case QuickMenuPress::undo_load:
    {
        if (app_second_refuse_time_travel(app))
        {
            break;
        }
        bool undone = undo_load_state(app);
        if (undone)
        {
            app_enter_game(app);   // back to the game, as LOAD
        }
        report_undo_load(app, undone);
        break;
    }
    case QuickMenuPress::quick_save:
        quick_save(app);   // QUICK MENU stays, as SAVE
        break;
    case QuickMenuPress::quick_load:
        if (quick_load(app))
        {
            app_enter_game(app);
        }
        break;
    case QuickMenuPress::screenshot:
        app_enter_game(app);   // back to the game: the shutter plays on it (as GAME > TAKE SCREENSHOT)
        take_screenshot(app);
        break;
    case QuickMenuPress::soft_reset:
        if (soft_reset(app))
        {
            app_enter_game(app);
        }
        break;
    case QuickMenuPress::hard_reset:
        hard_reset(app);   // the game starts again straight into play
        break;
    case QuickMenuPress::close_game:
        close_game(app);
        app_enter_game(app);
        break;
    case QuickMenuPress::resume:
        // Straight back to the game, running: leaving lifts the player's own pause too (B3, ui_mode.cpp).
        app_enter_game(app);
        break;
    case QuickMenuPress::image_settings:
        app->settings_state.settings_window.image_open = true;
        app->settings_state.settings_window.image_in_quick_menu = true;
        break;
    case QuickMenuPress::shader_params:
        app->modes.params.open = true;
        break;
    case QuickMenuPress::screen_manager:
        app_views_open_manager_at(app);
        break;
    // GAME's in-game widgets: the same ways in as their hotkeys (over QUICK MENU).
    case QuickMenuPress::port_manager:
        app_toggle_widget(app, UiLayer::ports);   // (QUICK MENU is on top: it opens)
        break;
    case QuickMenuPress::screen_manager_widget:
        app_views_screen_manager(app);
        break;
    case QuickMenuPress::pair_code:
    case QuickMenuPress::pair_device:
    {
        PairMode mode = actions->quick.press == QuickMenuPress::pair_code ? PairMode::code : PairMode::device;
        if (app->modes.quick_menu.window)
        {
            // The desktop: TOOLS > PAIR in that mode, over QUICK MENU.
            pair_window_open(&app->share.pair_window, &app->share.pairing);
            app->share.pair_window.mode = mode;
        }
        else
        {
            pair_window_open_panel(&app->share.pair_window, &app->share.pairing, mode);
        }
        break;
    }
    case QuickMenuPress::invite:
        guest_prepare(app);   // INVITE opened (the panel's page, the window's tab)
        break;
    case QuickMenuPress::main_menu:
        app_close(app, UiLayer::quick_menu);
        app_enter_main_menu(app);
        break;
    case QuickMenuPress::dvr:
        open_game_dvr(app);
        break;
    case QuickMenuPress::none:
        break;
    }
    core_options_manager_apply(&app->settings_state.core_options_ui, &actions->manager, &app->files.option_store, &app->session,
                               game_running(app) ? app->game.core_name : "");
    if (app->settings_state.core_options_manager_was_open && !app->settings_state.core_options_manager)
    {
        save_core_options(app);   // what was deleted
    }
    app->settings_state.core_options_manager_was_open = app->settings_state.core_options_manager;
    if (cores_window_apply(&actions->cores, &app->settings_state.core_updater,
                           &app->settings_state.update_all, &app->settings, app->game.running_core_file))
    {
        save_settings(app);   // a SHOW switch
    }

    if (view->share_shown)
    {
        FileManagerWindowRequest share_request =
            file_manager_window_apply(&app->share.file_manager_window, &app->share.browser, &actions->share,
                                      &app->share.folders, &app->share.local_ops, &app->share.link,
                                      &app->share.status, settings_get_text(&app->settings, PICCOLO_NET_BEACON));
        if (share_request != FileManagerWindowRequest::none)
        {
            share_pair(app, share_request == FileManagerWindowRequest::pair_internet);
        }
        if (actions->share.mirror_folders_set &&
            settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_SHARE_MIRROR_FOLDERS,
                              actions->share.mirror_folders))
        {
            save_settings(app);   // MIRROR FOLDER STRUCTURE: a global setting shown in FILE TRANSFER
        }
    }
    if (view->pair_shown)
    {
        pair_apply(app, &actions->pair);
    }
    pair_expire(app);
    if (view->guest_shown)
    {
        guest_apply(app, &actions->guest);
    }
    InputWindowRequest input_request =
        input_window_apply(&app->input_state.input_window, &app->input_state.bind_capture, &actions->input, &app->input,
                           &app->settings, frame->input_now);
    // The one panel's foot and × (a phone), from SETTINGS or INPUT.
    PanelLevel foot = actions->settings.foot != PanelLevel::none ? actions->settings.foot : actions->input.foot;
    int32_t level_tab = actions->settings.level_tab >= 0 ? actions->settings.level_tab : actions->input.level_tab;
    // Any panel window's × (CORE OPTIONS, PICTURE's...): back to the game, as every panel's.
    bool panel_closed_all = retro_ui_window_take_closed_all();
    if (actions->settings.close_all || actions->input.close_all || panel_closed_all)
    {
        app_panel_close_all(app);
    }
    else if (foot != PanelLevel::none)
    {
        app_panel_switch(app, foot);
    }
    else if (level_tab >= 0)
    {
        app_panel_quick_page(app, level_tab);   // a QUICK MENU tab up SETTINGS' strip
    }
    // PAGE LEFT / RIGHT past INPUT's ends, or past SETTINGS' last page: one walk over both.
    if (actions->input.settings_step != 0)
    {
        app->input_state.input_window.open = false;
        settings_window_open(&app->settings_state.settings_window,
                             actions->input.settings_step < 0 ? SettingsPage::network : SettingsPage::general);
    }
    else if (actions->input.settings_page >= 0)
    {
        SettingsPage listed[SETTINGS_RAIL_PAGES_MAX] = {};
        uint32_t listed_count = settings_rail_pages(listed);
        if (static_cast<uint32_t>(actions->input.settings_page) < listed_count)
        {
            app->input_state.input_window.open = false;
            settings_window_open(&app->settings_state.settings_window, listed[actions->input.settings_page]);
        }
    }
    else if (actions->settings.input_page >= 0)
    {
        app->settings_state.settings_window.open = false;
        input_window_open(&app->input_state.input_window);
        app->input_state.input_window.open_tab = actions->settings.input_page;
    }
    map_window_apply(&app->input_state.map_window, &actions->map, &app->input, &app->strings, &app->files.layouts, frame->map_now);
    if (input_request == InputWindowRequest::edit_touch_layout)
    {
        // EDIT LAYOUT: INPUT closes, the touch gamepad's editor takes the screen.
        app->input_state.input_window.open = false;
        onscreen_pad_edit(&app->input_state.onscreen_pad, &app->input_state.touch_device);
        app->input_state.pad_edit_from_input = true;
    }
    // Its editor closed (DONE, or BACK): INPUT > OVERLAY again, where it was
    // opened from (Andrés, 2026-12-17); from the pad's own menu, the game.
    if (app->input_state.pad_edit_from_input && !app->input_state.onscreen_pad.editor.active)
    {
        app->input_state.pad_edit_from_input = false;
        input_window_open(&app->input_state.input_window);
        app->input_state.input_window.open_tab = INPUT_TAB_OVERLAY;
    }
    if (frame->input_was_open && !app->input_state.input_window.open)
    {
        save_settings(app);   // SETTINGS tab
        if (app->input_state.input_window.dirty && !app->files.input_config_path.empty())
        {
            save_input_config(app);   // closed: keep what changed
            app->input_state.input_window.dirty = false;
        }
    }
    if (view->safe_start_shown)
    {
        SafeStartResult answer = safe_start_window_apply(&actions->safe_start, &app->files.option_store,
                                                         app->files.crashed_core.c_str());
        if (answer.options_deleted)
        {
            save_core_options(app);
        }
        if (answer.skip_stored_options_once)
        {
            app->session.skip_stored_options_once = true;
        }
        if (answer.start)
        {
            app->game.pending_start = app->files.safe_start_pending;   // started at the top of the next loop
            app->game.has_pending_start = true;
            app->files.safe_start_confirmed = true;
        }
        if (answer.closed)
        {
            app->files.safe_start_open = false;
            net_answer_load_refused(app);
        }
    }
    if (view->settings_error_shown && settings_error_window_apply(&actions->settings_error))
    {
        app->files.settings_error_open = false;   // only informs: nothing else waits for it
    }
    if (view->shader_check_shown && actions->shader_check != ShaderCheckChoice::none)
    {
        shader_check_answer(app, actions->shader_check);
    }
    if (view->text_input_shown)
    {
        if (app->session.host->text_input.type == RETRO_EXT_TEXT_INPUT_TYPE_NUMBER)
        {
            text_input_ui_field_number(&app->shell.text_input);   // the OSK's number keypad
        }
        text_input_window_apply(&app->game.text_input_window, &actions->text_input, app->session.host);
    }
    // (Before the debug window's: a preview it starts now gets this frame's
    // presses of the one before.)
    debug_preview_apply(&app->debug.debug_previews, &actions->preview);
    if (view->debug_shown)
    {
        debug_window_apply(app, &actions->debug);
    }
    about_window_apply(&app->debug.about_window, &actions->about);
    app_link_ui_apply(app, actions);
    app_views_apply(app, actions);
    // RECENT GAMES: its buttons start the card's game (which closes it), a
    // tile goes into the card, the arrows change the page.
    const ContinueWindowAction* recent = &actions->continue_window;
    continue_card_press(app, recent->pressed);
    if (recent->tile_chosen >= 0)
    {
        continue_card_choose(app, static_cast<uint32_t>(recent->tile_chosen));
    }
    continue_panel_page(&app->continue_panel, recent->page_delta);
    continue_window_apply(&app->continue_window, recent);
    save_after_options_windows(app);
    onscreen_pad_end_frame(&app->input_state.onscreen_pad);   // (the fingers seen by this frame are done)
}

// ---------------------------------------------------------------------------
// The UI's language
// ---------------------------------------------------------------------------

// The language setting -> the UI text and what cores are told (GET_LANGUAGE,
// from the next core start). Only redone when the setting changes: "auto"
// asks the system, which allocates.
void update_language(App* app)
{
    uint32_t setting = settings_get_enum(&app->settings, PICCOLO_LANGUAGE);
    if (setting == app->language_setting)
    {
        return;
    }
    app->language_setting = setting;
    uint32_t language = piccolo_settings_language(&app->settings);
    app->session.language = piccolo_language_retro(language);
    piccolo_text_load_language(&app->strings, language, app->paths.root.c_str());
    web_page_set_language(piccolo_language_code(language));
    refresh_recent_labels(app);
}

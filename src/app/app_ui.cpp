// The frame's UI: its updates, the view it shows and what the user did applied (app_ui.h).

#include "app_ui.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "ui_toolkit.h"

#include "about_window.h"
#include "continue_window.h"
#include "continue_panel.h"
#include "core_catalog.h"
#include "core_config_window.h"
#include "core_options_ui.h"
#include "core_update_all.h"
#include "core_updater.h"
#include "cores_window.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "host_fs.h"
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
#include "settings_pages.h"
#include "shader_check_view.h"
#include "share_browser.h"
#include "file_manager_window.h"
#include "text_input.h"
#include "text_input_window.h"
#include "touch_device.h"   // an on-screen pad has no remap
#include "ui_mode.h"
#include "web_pad.h"

#include "app_button_guide.h"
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
#include "app_remapper.h"
#include "app_screenshots.h"
#include "app_settings.h"
#include "app_web.h"
#include "app_shaders.h"
#include "app_share.h"
#include "app_states.h"
#include "app_statistics.h"
#include "app_ui_modes.h"
#include "app_views.h"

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
        onscreen_pad_follow(&app->input_state.onscreen_pad, &app->settings);
        onscreen_pad_place(&app->input_state.onscreen_pad, &app->input_state.touch_device, app->ui_derived.overlay_active, aspect,
                           view->screen_width, view->screen_height);
        PadSquares* squares = &app->input_state.onscreen_pad.squares;
        pad_squares_place(squares, &app->input_state.onscreen_pad, app->ui_derived.overlay_active && !PICCOLO_BROWSER, app->phone_ui,
                          touch_device_in_use(&app->input_state.touch_device), view->screen_width, view->screen_height);
        squares->touch_shown = touch_device_visible(&app->input_state.touch_device);
        squares->statistics_shown = piccolo_settings_statistics(&app->settings) != PICCOLO_STATISTICS_OFF;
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
    // the overlay). Its ☰ opens the QUICK MENU, with or without it.
    // STYLE (per core / game): made again only when it changes. AUTO ("",
    // the default) is the game's controller (auto_layout), else the RetroPad.
    {
        const char* style = settings_get_text(&app->settings, PICCOLO_TOUCH_PAD_STYLE);
        const InputLayout* layout = style[0] == '\0' ? auto_layout(app) : find_layout_by_name(&app->files.layouts, style);
        const char* picked = style[0] == '\0' ? "AUTO:" : style;
        const char* picked_id = style[0] == '\0' && layout != nullptr ? layout->id.c_str() : "";
        const std::string* made_from = &app->input_state.onscreen_pad.style_name;
        size_t length = std::strlen(picked);
        // Compared in its two parts: a string is made only when it changed.
        if (made_from->compare(0, length, picked) != 0 || made_from->compare(length, std::string::npos, picked_id) != 0)
        {
            std::string name = std::string(picked) + picked_id;
            onscreen_pad_set_style(&app->input_state.onscreen_pad, layout, name.c_str());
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
        app_open_widget(app, UiLayer::dvr);
    }
    // DEVICES from any mode, like the DEVICES hotkey (the page's pad
    // shows in the menus too).
    if (web_pad_take_controllers())
    {
        open_controllers(app);
    }
    // SETTINGS > NETWORK's hosts list (our client side): FILE MANAGER's connection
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
    file_picker_update(&app->settings_state.picker, &app->game.catalog);
    app->modes.quick_menu.window = quick_menu_window_style(app->phone_ui, ui_toolkit_console());   // the desktop's window, or the panel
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
    // FILE MANAGER: this side from our folders, the other from the connection.
    if (app->share.file_manager_window.open)
    {
        share_update(app, &view->share_line);
        const NetShareLinkStatus* share_link = share_link_status(app);
        app->share.file_manager_window.mirror_folders = settings_get_bool(&app->settings, PICCOLO_SHARE_MIRROR_FOLDERS);
        share_browser_update(&app->share.browser, &app->share.folders, share_link);
    }
    // TOOLS > PAIR... (PAIR WITH A HOST on FILE MANAGER's connection). Also while
    // closed: a request opens it. However it opened (the menu, FILE MANAGER's PAIR,
    // a request, a pairing), FILE MANAGER's connection starts here, the one
    // place, so PAIR WITH A HOST never finds it missing.
    if (app->pair.window.open || app->pair.window.panel || quick_menu_pairing_up(&app->modes.quick_menu))
    {
        start_share_link(app);
    }
    pair_update(app);
    {
        const NetShareLinkStatus* pair_link = share_link_status(app);
        pair_window_update(&app->pair.window, &app->pair.pairing, &app->share.link, pair_link,
                           pair_request_in_game(app), SDL_GetTicks());
        if (app->pair.window.raise && ui_is_open(&app->ui, UiLayer::pair) && ui_top(&app->ui) != UiLayer::pair)
        {
            ui_open(&app->ui, UiLayer::pair);   // (one just opened goes on top by itself: ui_sync_windows)
            ui_follow_changes(app);
        }
        app->pair.window.raise = false;
        quick_menu_follow_pairing(&app->modes.quick_menu, &app->pair.window, &app->pair.pairing);
    }
    app_web_take_windows(app);   // the browser: those the page draws
    frame->input_now = SDL_GetTicks();
    input_window_update(&app->input_state.input_window, &app->input_state.bind_capture, &app->input, frame->input_now);
    frame->map_now = SDL_GetTicks();
    map_window_update(&app->input_state.map_window, &app->input, frame->map_now);
}

// The phone's HOME and ☰ (mobile_home.h). HOME while no game runs; ☰ over
// it when opened, or over a paused game whenever MAIN MENU has nothing open
// (the QUICK MENU's MAIN MENU: Andrés, 2026-11-25, the way back to the game must show).
static void phone_view(const App* app, bool main_menu, MobileHomeState* state)
{
    bool running = game_running(app);
    bool nothing_open = ui_top(&app->ui) == UiLayer::main_menu;
    state->strings = &app->strings;
    state->home_shown = main_menu && !running;
    state->menu_in_game = main_menu && running && nothing_open;
    state->menu_shown = nothing_open && (state->menu_in_game || (state->home_shown && app->input_state.mobile_home.menu_open));
    // SETTINGS' pages and INPUT's: a level of the one panel, drawn inside it
    // (Andrés, 2026-12-21: "todo es un solo stack"), not windows over it.
    UiLayer top = ui_top(&app->ui);
    const SettingsWindow* settings_window = &app->settings_state.settings_window;
    bool settings_page = top == UiLayer::settings && settings_window->open;
    bool input_page = top == UiLayer::input && app->input_state.input_window.open;
    state->hosted = settings_page || input_page;
    state->hosted_input = input_page;
    state->hosted_title = piccolo_text(&app->strings, input_page ? Str::input_title : settings_pages_group_title(settings_window->page));
    state->menu_shown = state->menu_shown || state->hosted;
    state->panel_back = state->menu_in_game && ui_is_open(&app->ui, UiLayer::quick_menu);   // ◀: the QUICK MENU under it
    // Another level of the one panel, or it comes back from under a window: no slide.
    state->panel_was_up = app->modes.panel_last != PanelLevel::none || app->modes.layers_covered[static_cast<uint32_t>(top)];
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

// PICTURE SETTINGS: QUICK MENU > PICTURE's ADVANCED, at its scope.
static void image_window_view(const App* app, ImageWindowState* state)
{
    bool has_core = app->game.core_name[0] != '\0';
    image_window_state(state, &app->settings, &app->strings, app->settings_state.scope.layer, has_core,
                       has_core && app->game.game_name[0] != '\0');
    state->has_folder = !app->settings.folder_section.empty();
    state->controls_available = app->shaders.library.loaded || app->shell.api == GpuApi::gl;
    adjust_panel_room(app, &state->game_width, &state->game_height);
}

static void image_window_changes(App* app, const ImageWindowAction* action)
{
    if (image_window_apply(action, &app->settings))
    {
        app->modes.quick_menu.config_used = true;   // saved when it closes
    }
    if (action->panel.set_scope)
    {
        app->settings_state.scope.layer = action->panel.scope;   // the app's one SCOPE
    }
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
    quick->pair_window = &app->pair.window;
    quick->pairing = &app->pair.pairing;
    quick->session = &app->guest.session;
    const NetShareLinkStatus* link = share_link_status(app);
    NetAccess* access = app->net.running ? &app->net_service.access : nullptr;
    if (access != nullptr)
    {
        net_service_lock(&app->net_service);
    }
    guest_window_fill(app, access, &quick->guest);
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
    PairWindow* window = &app->pair.window;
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
    PairWindow* window = &app->pair.window;
    if (window->panel && !app->web.pairing && !quick_menu_pair_process_up(menu))   // (the browser's page follows its own)
    {
        PairWindowAction action;
        pair_window_back_action(window, &app->pair.pairing, &action);
        pair_apply(app, &action);
    }
}

constexpr uint64_t POINTER_SHOWN_MS = 3000;   // a player's pointer goes this long after its mouse was last used

// Each player's mouse, an arrow in the player's color (Andrés, 2026-12-27:
// "así nunca se ve el puntero del sistema"): over the menus while piccolo has
// it grabbed, and over the game, but not where the core's device is a mouse: that game
// draws its own.
static void player_pointers(const App* app, UiView* view)
{
    const MenuMice* menu = &app->input_state.menu_mice;
    for (uint32_t p = 0; menu->shown && p < INPUT_PORT_COUNT; p++)
    {
        if (menu_mouse_on_port(app, p))
        {
            view->pointers[view->pointer_count] = PlayerPointer{menu->x[p], menu->y[p], p};
            view->pointer_count++;
            view->cursor_shown = false;   // each its own, not the theme's one
        }
    }
    if (menu->shown || view->cursor_shown || !game_running(app) || app->input.view_width <= 1.0f)
    {
        return;
    }
    uint64_t now = SDL_GetTicks();
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        uint64_t moved = app->input_state.pointer_moved_ms[p];
        bool     core_draws = (app->session.host->port_devices[p] & RETRO_DEVICE_MASK) == RETRO_DEVICE_MOUSE;
        if (!mouse_on_port(app, p) || app->input.cursor_off[p] || core_draws || moved == 0 || now - moved > POINTER_SHOWN_MS)
        {
            continue;
        }
        PlayerPointer* pointer = &view->pointers[view->pointer_count];
        pointer->x = app->input.view_x + (app->input.cursor_x[p] + 1.0f) * 0.5f * app->input.view_width;
        pointer->y = app->input.view_y + (app->input.cursor_y[p] + 1.0f) * 0.5f * app->input.view_height;
        pointer->player = p;
        view->pointer_count++;
    }
}

// Who plays over the network (session_widget.h): over the game only, not over
// a menu, nor on the white noise, which ends in black (app_vhs.h), unless
// SHOW PLAYERS asked. In the browser the page draws what goes over the game.
static void session_view(App* app, UiView* view)
{
    SessionWidgetView* session = &view->session_view;
    view->session = &app->input_state.session_widget;
    session->shown = !PICCOLO_BROWSER && game_has_keyboard(app) && (!app->remote.headless_noise || view->session->asked);
    session->port = piccolo_text(&app->strings, Str::ports_tab);
    session->watching = piccolo_text(&app->strings, Str::session_watching);
    // (The overlay's squares, in the same row at its right end.)
    const StatsHudRect* squares = &view->squares.row;
    session->width = view->screen_width;
    ScreenRect picture = app_views_picture(app, view);
    session->picture_left = picture.x;
    // Upright: a row under the picture, when the picture leaves the room.
    float bottom = picture.y + picture.height;
    session->row = view->screen_height > view->screen_width && bottom < 0.9f * view->screen_height;
    session->top = session->row ? bottom : 0.0f;
    if (session->row && view->squares.shown && squares->y >= bottom && squares->y < bottom + 2.0f * squares->height)
    {
        session->width = squares->x;
    }
    // The STATISTICS card, when it is at the top left: under it.
    const FpsMeterRect* card = &app->picture.fps_places.card;
    if (!session->row && view->fps_shown && card->width > 0.0f && card->x < 0.1f * view->screen_width &&
        card->y < 0.5f * view->screen_height)
    {
        session->top = card->y + card->height;
    }
}

// What the core gets on the touch gamepad's port this frame, whoever holds it.
static void touch_pad_lit(const App* app, RetroPad* lit)
{
    const InputSystem* input = &app->input;
    const TouchDevice* touch = &app->input_state.touch_device;
    int32_t controller = touch->plugged ? input_first_controller(input, touch->device) : -1;
    int32_t port = controller >= 0 ? input_controller_port(input, static_cast<uint32_t>(controller)) : INPUT_NO_PORT;
    size_t at = port == INPUT_NO_PORT ? 0 : static_cast<size_t>(port);
    const LibretroInputState* pads = &app->session.pads;
    lit->buttons = pads->joypad_buttons[at];
    for (int32_t stick = 0; stick < 2; stick++)
    {
        lit->analog[stick][0] = pads->analog[at][stick][0];
        lit->analog[stick][1] = pads->analog[at][stick][1];
    }
}

// Everything the frame shows, as plain data (ui.h), after the updates: no
// GUI calls, nothing changes but what the states themselves fill in.
void app_ui_view(App* app, AppUiFrame* frame, UiView* view)
{
    view->game_alone = rewind_measuring(app);
    onscreen_pad_state(&view->pad, &app->input_state.onscreen_pad, &app->settings, &app->strings);
    touch_pad_lit(app, &view->pad.lit);
    view->squares = app->input_state.onscreen_pad.squares;
    view->overlay.strings = &app->strings;
    view->overlay.choices = &app->input_state.overlay.choices;
    view->overlay.glyphs = &app->input_state.onscreen_pad.glyphs;
    view->overlay.elements = &app->input_state.onscreen_pad.elements;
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
    view->stack = &app->ui;
    view->covered = app->modes.layers_covered;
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
    image_window_view(app, &view->image);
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
    app_remapper_view(app, view);
    core_options_state(app, &view->manager);
    cores_window_state(&view->cores, &app->settings_state.core_updater, &app->game.catalog, &app->files.pad_pictures,
                       &app->files.layouts, &app->settings, &app->strings);

    view->share_shown = app->share.file_manager_window.open;
    if (view->share_shown)
    {
        const NetShareLinkStatus* share_link = share_link_status(app);
        ButtonGuideDriver driver = app->input_state.button_guide.driver;
        bool by_keys = driver == ButtonGuideDriver::gamepad || driver == ButtonGuideDriver::keyboard;
        file_manager_window_state(&view->share, &app->share.file_manager_window, &app->share.browser, &app->strings,
                                  settings_get_text(&app->settings, PICCOLO_NET_NAME), share_link, &view->share_line,
                                  app->share.pad_alternate, by_keys);
        app->share.pad_alternate = false;
    }
    view->pair_shown = app->pair.window.open;
    if (view->pair_shown || app->pair.window.panel)
    {
        const NetShareLinkStatus* pair_link = share_link_status(app);
        // The paired devices' file unreadable: the NetAccess knows (its last
        // load), read under the network lock; with networking off, FILE
        // TRANSFER's connection does (the same file: review n14).
        bool unreadable = false;
        if (app->net.running)
        {
            net_service_lock(&app->net_service);
            unreadable = !app->net_service.access.paired.readable;
            net_service_unlock(&app->net_service);
        }
        else if (pair_link != nullptr)
        {
            unreadable = !pair_link->trust_readable;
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
        guest_window_fill(app, access, &view->guest);
        if (access != nullptr)
        {
            net_service_unlock(&app->net_service);
        }
    }
    input_window_state(&view->input, &app->input, &app->input_state.input_sdl, &app->strings, &app->settings, app->game.core_name,
                       app->game.game_name, &app->files.layouts, frame->input_now);
    view->input.scope = &app->settings_state.scope.layer;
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
        char name[LIBRETRO_PATH_MAX] = {};
        host_fs_stem(app->shaders.preset_seen.c_str(), name, sizeof(name));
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
    app_slots_view(app, view);
    view->debug_shown = app->debug.show_debug_window && !view->game_alone;
    if (view->debug_shown)
    {
        debug_window_state(app, &view->debug);
    }
    uint32_t statistics = piccolo_settings_statistics(&app->settings);
    // Only over a game (Andrés, 2026-12-16): the start screen and the menus
    // without one have no frame rate worth showing. Link consoles run beside
    // console 1's game, so this covers them.
    // In the browser the page draws it (web_quick.h, WebQuickHud).
    // Not over the QUICK MENU on a phone, which takes most of the screen
    // (Andrés, 2026-12-20).
    // The one panel at any level (panel_levels.h), as much as the QUICK MENU.
    // Nor over INPUT REMAPPING, nor over any window or page on a phone
    // (Andrés, 2026-12-21): they cover the game.
    bool under_panel = app_panel_level(app) != PanelLevel::none;
    bool covered = under_panel || remapper_open_now(&app->input_state.remapper) ||
                   (app->phone_ui && ui_top(&app->ui) != UiLayer::none);
    view->fps_shown = !PICCOLO_BROWSER && !covered &&
                      game_running(app) && (app->picture.fps_from_env || statistics != PICCOLO_STATISTICS_OFF);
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
        app_statistics_card(app, statistics, &view->fps_card);
        view->fps_card.button_held = app->picture.fps_search_held;
        view->fps_card.level_held = app->picture.fps_level_held;
    }
    session_view(app, view);
    view->cursor_shown = ui_is_up(app);
    player_pointers(app, view);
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
    windows->devices = &app->settings_state.devices_window;
    windows->picker = &app->settings_state.picker;
    windows->quick = &app->modes.quick_menu;
    windows->image = &app->modes.image;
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
    windows->pair = &app->pair.window;
    windows->pairing = &app->pair.pairing;
    windows->guest = &app->guest.guest_window;
    windows->guest_session = &app->guest.session;
    windows->input = &app->input_state.input_window;
    windows->bind_capture = &app->input_state.bind_capture;
    windows->map = &app->input_state.map_window;
    windows->text_input = &app->game.text_input_window;
    windows->about = &app->debug.about_window;
    windows->continue_window = &app->continue_card.window;
    windows->screen_sheet = &app->views.manager_sheet;
    windows->slots_sheet = &app->slots.sheet;
    windows->link_cable = &app->link_ui.memory;
}

// What the user did this frame, applied in the order the windows are drawn
// (no GUI calls). What a window changes here, windows drawn after it see
// from the next frame.
void app_apply_ui(App* app, const UiView* view, const AppUiFrame* frame, UiActions* actions)
{
    // What was left undrawn under another window: back on top, it's as it was.
    for (uint32_t l = 1; l < UI_LAYER_MAX; l++)
    {
        UiLayer layer = static_cast<UiLayer>(l);
        app->modes.layers_covered[l] = ui_is_open(&app->ui, layer) && ui_top(&app->ui) != layer;
    }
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
    continue_panel_page(&app->continue_card.panel, actions->continue_page);
    if (actions->rotate && game_has_keyboard(app))
    {
        rotate_widget_hide(&app->input_state.rotate_widget);
        piccolo_window_rotate(&app->window, app->shell.window);   // the phone's ROTATE, as HOME's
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
            piccolo_window_rotate(&app->window, app->shell.window);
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
    image_window_changes(app, &actions->image);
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
    app_remapper_apply(app, &actions->remapper, frame->config_now);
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
        save_slot(app);   // QUICK MENU stays: the slot's new picture shows
        break;
    case QuickMenuPress::load:
        if (load_slot(app))
        {
            app_enter_game(app);
        }
        break;
    case QuickMenuPress::undo_save:
        undo_save(app);   // QUICK MENU stays, as SAVE
        break;
    case QuickMenuPress::undo_load:
        if (undo_load(app))
        {
            app_enter_game(app);
        }
        break;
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
        app->modes.image.open = true;
        break;
    case QuickMenuPress::shader_params:
        app->modes.params.open = true;
        break;
    case QuickMenuPress::screen_manager:
        app_open_widget(app, UiLayer::screen_manager);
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
            pair_window_open(&app->pair.window, &app->pair.pairing);
            app->pair.window.mode = mode;
        }
        else
        {
            pair_window_open_panel(&app->pair.window, &app->pair.pairing, mode);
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
        app_open_widget(app, UiLayer::dvr);
        break;
    case QuickMenuPress::touch_controls:
        app_show_touch_controls(app, !touch_device_visible(&app->input_state.touch_device), false);
        app_enter_game(app);
        break;
    case QuickMenuPress::edit_layout:
        app_enter_game(app);
        onscreen_pad_edit(&app->input_state.onscreen_pad, &app->input_state.touch_device, &app->settings);   // (its DONE: the game)
        break;
    case QuickMenuPress::rotate:
        piccolo_window_rotate(&app->window, app->shell.window);   // as HOME's
        break;
    case QuickMenuPress::statistics:
        statistics_toggle(app);
        app_enter_game(app);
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
            save_settings(app);   // MIRROR FOLDER STRUCTURE: a global setting shown in FILE MANAGER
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
    // The × of a page on the one panel, or of any panel window (CORE OPTIONS,
    // PICTURE's...): back to the game, as every panel's.
    bool panel_closed_all = retro_ui_window_take_closed_all();
    if (actions->settings.close_all || actions->input.close_all || panel_closed_all)
    {
        app_panel_close_all(app);
    }
    map_window_apply(&app->input_state.map_window, &actions->map, &app->input, &app->strings, &app->files.layouts, frame->map_now);
    if (input_request == InputWindowRequest::edit_touch_layout)
    {
        // EDIT LAYOUT: INPUT closes, the touch gamepad's editor takes the screen.
        app->input_state.input_window.open = false;
        onscreen_pad_edit(&app->input_state.onscreen_pad, &app->input_state.touch_device, &app->settings);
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
        save_input_window_changes(app);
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
    if (view->debug_shown)
    {
        debug_window_apply(app, &actions->debug);
    }
    about_window_apply(&app->debug.about_window, &actions->about);
    app_link_ui_apply(app, actions);
    app_views_apply(app, actions);
    app_slots_apply(app, actions);
    // RECENT GAMES: its buttons start the card's game (which closes it), a
    // tile goes into the card, the arrows change the page.
    const ContinueWindowAction* recent = &actions->continue_window;
    continue_card_press(app, recent->pressed);
    if (recent->tile_chosen >= 0)
    {
        continue_card_choose(app, static_cast<uint32_t>(recent->tile_chosen));
    }
    continue_panel_page(&app->continue_card.panel, recent->page_delta);
    continue_window_apply(&app->continue_card.window, recent);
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

// Every frame, before app_ui_update: the UI's, the HUD's and the help's scale
// for a screen this size (window pixels), and their settings' labels.
void app_ui_update_scale(App* app, float screen_width, float screen_height)
{
    // UI SIZE moves the scale by whole steps, on the desktop and on the
    // phone / TV pages alike (the pages stop where they'd stop fitting).
    // Each choice's scale is taken too: SETTINGS and the ZOOM widget name
    // them by it ("2X", "AUTO (3X)"...).
    int32_t ui_size = piccolo_settings_ui_size_offset(&app->settings);
    int32_t automatic = ui_toolkit_scale_for_screen(screen_width, screen_height);
    int32_t scales[UI_SIZE_STEPS] = {};
    for (uint32_t i = 0; i < UI_SIZE_STEPS; i++)
    {
        int32_t offset = UI_SIZE_FIRST_OFFSET + static_cast<int32_t>(i);
        scales[i] = app->phone_ui ? ui_toolkit_scale_for_phone(screen_width, screen_height, offset)
                                  : ui_toolkit_scale_with_offset(automatic, offset);
    }
    ui_size_labels_make(scales, piccolo_text(&app->strings, Str::value_ui_size_auto_scale),
                        piccolo_text(&app->strings, Str::value_ui_size_scale), &app->ui_size_labels);
    app->ui_scale = scales[ui_size_index(ui_size)];
    app->hud_scale = piccolo_settings_hud_scale(&app->settings, app->ui_scale);
    ui_toolkit_set_scale(app->ui_scale);
    int32_t help_offset = piccolo_settings_help_size_offset(&app->settings, app->ui_scale);
    ui_toolkit_set_help_size_offset(help_offset);
    const char* scale_format = piccolo_text(&app->strings, Str::value_ui_size_scale);
    size_step_labels_make(app->ui_scale, scale_format, &app->size_step_labels);
    // UI HELP SIZE's choice reads the size the help is drawn at (its default may be kept at 2x).
    app->help_step_labels = app->size_step_labels;
    uint32_t help_index = settings_get_enum(&app->settings, PICCOLO_HELP_TEXT_SIZE);
    if (SIZE_FIRST_OFFSET + static_cast<int32_t>(help_index) != help_offset)
    {
        int32_t help_scale = app->ui_scale + help_offset;
        size_step_labels_set(&app->help_step_labels, help_index, help_scale > 1 ? help_scale : 1, scale_format);
    }
    // A phone turned (or the window resized): the open windows back to
    // the middle, or they'd keep the old one, half off the screen. Not on
    // the first frame (nothing is up yet).
    bool resized = screen_width != app->ui_display_width || screen_height != app->ui_display_height;
    if (resized && app->ui_display_width > 0.0f)
    {
        ui_toolkit_center_windows();
    }
    app->ui_display_width = screen_width;
    app->ui_display_height = screen_height;
}

#include "app_ui_modes.h"

#include "app.h"

#include <cstddef>

#include <SDL3/SDL.h>

#include "continue_panel.h"
#include "continue_window.h"
#include "debug_preview.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "input_bindings.h"
#include "libretro_host.h"
#include "map_window.h"
#include "onscreen_pad.h"
#include "pair_window.h"
#include "pairing.h"
#include "piccolo_window.h"
#include "piccolo_settings.h"
#include "ports_widget.h"
#include "core_config_remap.h"
#include "remap_controls.h"
#include "remap_prompt.h"
#include "remapper.h"
#include "settings.h"
#include "shader_check_view.h"
#include "ui_toolkit.h"

#include "app_files.h"
#include "app_game.h"
#include "app_input.h"
#include "app_pair.h"
#include "app_shaders.h"
#include "app_web.h"

// ---------------------------------------------------------------------------
// UI modes (ui_mode.h): what has the screen and the input
// ---------------------------------------------------------------------------
//
// app->ui is the truth: one stack of what is open. The windows keep their own
// open flags (their modules close themselves: an X, a choice); ui_sync_windows()
// keeps the stack in step with them, once per loop. When the input changes
// hands, ui_follow_changes() lets go of held keys and cancels grabs.

// --- Windows and input grabs ------------------------------------------------

// The game asks for it (a core's text box, KEEP / REVERT): opens from the game
// or QUICK MENU; under anything else it waits, not taking over what the player
// is doing there.
static bool game_may_ask(const App* app, UiLayer layer)
{
    return ui_is_open(&app->ui, layer) || ui_top(&app->ui) == UiLayer::none || ui_top(&app->ui) == UiLayer::quick_menu;
}

static void close_remapper(App* app);

// Its own open flag, in its module.
static bool layer_flag(const App* app, UiLayer layer)
{
    switch (layer)
    {
        case UiLayer::main_menu:
            return ui_is_open(&app->ui, layer);   // (no module: the stack's)
        case UiLayer::quick_menu:
            return app->modes.quick_menu.open;
        case UiLayer::ports:
            return app->input_state.ports_widget.open;
        case UiLayer::text_input:
            return text_input_pending(app) && game_may_ask(app, layer);
        case UiLayer::shader_check:
            return shader_check_asking(app) && game_may_ask(app, layer);
        case UiLayer::dvr:
            return app->game.dvr.open;
        case UiLayer::remapper:
            return remapper_open_now(&app->input_state.remapper);
        case UiLayer::link_cable:
            return app_link_ui_open(app);
        case UiLayer::screen_manager:
            return app->views.manager_open;
        case UiLayer::choose_shader:
            return app->shaders.picker.open;
        case UiLayer::settings_error:
            return app->files.settings_error_open;
        case UiLayer::guest:
            return app->guest.guest_window.open;
        case UiLayer::pair:
            return app->share.pair_window.open;
        case UiLayer::devices:
            return app->settings_state.net_window.devices_open;
        case UiLayer::preview:
            return debug_preview_shown(&app->debug.debug_previews);
        case UiLayer::load_game:
            return app->settings_state.picker.open && app->settings_state.picker.mode != FilePickerMode::folder;
        case UiLayer::choose_folder:
            return app->settings_state.picker.open && app->settings_state.picker.mode == FilePickerMode::folder;
        case UiLayer::settings:
            return app->settings_state.settings_window.open;
        case UiLayer::image_settings:
            return app->settings_state.settings_window.image_open;
        case UiLayer::shader_params:
            return app->modes.params.open;
        case UiLayer::core_options:
            return app->settings_state.core_options_manager;
        case UiLayer::core_config:
            return app->modes.core_config.open;
        case UiLayer::cores:
            return app->settings_state.cores_window.open;
        case UiLayer::share:
            return app->share.file_manager_window.open;
        case UiLayer::input:
            return app->input_state.input_window.open;
        case UiLayer::map_controller:
            return map_window_open_now(&app->input_state.map_window);
        case UiLayer::safe_start:
            return app->files.safe_start_open;
        case UiLayer::debug:
            return app->debug.show_debug_window;
        case UiLayer::about:
            return app->debug.about_window.open;
        case UiLayer::continue_window:
            return app->continue_window.open;
        case UiLayer::pad_editor:
            return app->input_state.onscreen_pad.editor.active;
        case UiLayer::none:
        case UiLayer::count:
            break;
    }
    return false;
}

// Closes it through its module, as its own CANCEL or X. (After ui_to_game: PAIR
// with a request only hides, its card shows in the game.)
static void layer_close(App* app, UiLayer layer)
{
    switch (layer)
    {
        case UiLayer::quick_menu:
            app->modes.quick_menu.open = false;
            break;
        case UiLayer::ports:
            if (app->input_state.ports_widget.open)
            {
                ports_widget_close(&app->input_state.ports_widget, &app->input);
            }
            break;
        case UiLayer::text_input:
            if (text_input_pending(app))
            {
                libretro_host_text_input_answer(app->session.host, nullptr);
            }
            break;
        case UiLayer::shader_check:
            if (shader_check_asking(app))
            {
                shader_check_answer(app, ShaderCheckChoice::revert);
            }
            break;
        case UiLayer::dvr:
            if (app->game.dvr.open)
            {
                dvr_widget_close(&app->game.dvr, &app->game.rewind);   // BACK TO NOW
            }
            break;
        case UiLayer::remapper:
            close_remapper(app);   // (what was done stays)
            break;
        case UiLayer::link_cable:
            app_link_ui_cancel(app);   // as its CANCEL (from the card: not again this game)
            break;
        case UiLayer::screen_manager:
            app_views_manager_closed(app);   // the layout chosen stays (and is saved)
            break;
        case UiLayer::choose_shader:
            app->shaders.picker.open = false;
            break;
        case UiLayer::settings_error:
            app->files.settings_error_open = false;   // only informs: nothing else waits for it
            break;
        case UiLayer::guest:
            app->guest.guest_window.open = false;   // (its link stays)
            break;
        case UiLayer::devices:
            app->settings_state.net_window.devices_open = false;
            break;
        case UiLayer::pair:
        {
            if (!ui_is_open(&app->ui, UiLayer::pair) && app->share.pairing.offer.request)
            {
                app->share.pair_window.open = false;
                break;
            }
            PairWindowAction action;   // as its CLOSE: a request shown is refused
            pair_window_back_action(&app->share.pair_window, &app->share.pairing, &action);
            pair_apply(app, &action);
            break;
        }
        case UiLayer::preview:
            debug_preview_end(&app->debug.debug_previews);
            break;
        case UiLayer::load_game:
        case UiLayer::choose_folder:
            app->settings_state.picker.open = false;
            break;
        case UiLayer::settings:
            app->settings_state.settings_window.open = false;
            break;
        case UiLayer::image_settings:
            app->settings_state.settings_window.image_open = false;
            break;
        case UiLayer::shader_params:
            app->modes.params.open = false;
            break;
        case UiLayer::core_options:
            app->settings_state.core_options_manager = false;
            break;
        case UiLayer::core_config:
            app->modes.core_config.open = false;
            app->shaders.picker.open = false;   // its CHOOSE
            break;
        case UiLayer::cores:
            app->settings_state.cores_window.open = false;
            break;
        case UiLayer::share:
            app->share.file_manager_window.open = false;
            break;
        case UiLayer::input:
            app->input_state.input_window.open = false;
            break;
        case UiLayer::map_controller:
            map_window_close(&app->input_state.map_window, &app->input);
            break;
        case UiLayer::safe_start:
            app->files.safe_start_open = false;   // no answer: the game doesn't start
            // This can run with the network lock held, and answering takes it:
            // the main loop answers (net_answer_load_refused).
            app->net.load_refused = true;
            break;
        case UiLayer::debug:
            app->debug.show_debug_window = false;
            break;
        case UiLayer::about:
            app->debug.about_window.open = false;
            break;
        case UiLayer::continue_window:
            continue_window_close(&app->continue_window);
            break;
        case UiLayer::pad_editor:
            if (app->input_state.onscreen_pad.button_window.open)
            {
                app->input_state.onscreen_pad.button_window.open = false;   // OVERLAY BUTTON: back to EDIT LAYOUT
                break;
            }
            onscreen_pad_edit_end(&app->input_state.onscreen_pad);   // EDIT LAYOUT: DONE
            save_settings(app);                           // its FILL / BORDER / LABELS
            break;
        case UiLayer::main_menu:
        case UiLayer::none:
        case UiLayer::count:
            break;
    }
}

// Is there a page to go up inside it?
static bool layer_has_page(const App* app, UiLayer layer)
{
    switch (layer)
    {
        case UiLayer::quick_menu:
            return quick_menu_has_back(&app->modes.quick_menu);
        case UiLayer::load_game:
        case UiLayer::choose_folder:
            return file_picker_has_back(&app->settings_state.picker);
        case UiLayer::image_settings:
            return adjust_panel_takes_back(&app->settings_state.settings_window.image);
        case UiLayer::shader_params:
            return adjust_panel_takes_back(&app->modes.params.panel);
        case UiLayer::core_config:
            return core_config_window_sub_view(&app->modes.core_config, &app->modes.remap_capture);
        case UiLayer::remapper:
            // A tap of CANCEL: a page up (a creator or EDIT MAPPING: the menu;
            // the menu: PORT MANAGER again). Not while a SET waits (that's cancelled first).
            return remapper_open_now(&app->input_state.remapper) && !app->input_state.remapper_capture.active;
        case UiLayer::share:
        {
            // FILE MANAGER: inside a shared folder, on the side in focus.
            const ShareBrowser* browser = &app->share.browser;
            return !(browser->focus_remote ? browser->remote.path : browser->local.path).empty();
        }
        default:
            return false;
    }
}

// Up that page (false: there was none).
static bool layer_page_up(App* app, UiLayer layer)
{
    if (!layer_has_page(app, layer))
    {
        return false;
    }
    switch (layer)
    {
        case UiLayer::quick_menu:
            return quick_menu_back(&app->modes.quick_menu);
        case UiLayer::load_game:
        case UiLayer::choose_folder:
            return file_picker_back(&app->settings_state.picker);   // up a folder, or out of a list
        case UiLayer::image_settings:
        case UiLayer::shader_params:
            adjust_panel_back();   // the slider taken is let go
            return true;
        case UiLayer::core_config:
            core_config_window_close_sub_view(&app->modes.core_config);
            return true;
        case UiLayer::remapper:
        {
            // (The creators' editors close with their page: nothing is saved;
            // one opened from a creator's list goes back to the list.)
            CoreConfigWindow* config = &app->input_state.remapper_config;
            bool editing = config->combo_editing || config->macro_editing;
            config->combo_editing = false;
            config->macro_editing = false;
            Remapper* remapper = &app->input_state.remapper;
            bool creator = remapper->page == RemapperPage::combo || remapper->page == RemapperPage::macro;
            if (creator && editing && remapper->creator_list)
            {
                return true;
            }
            bool menu = app->input_state.remapper.page == RemapperPage::menu;
            remapper_back(&app->input_state.remapper, &app->input);
            if (menu)
            {
                close_remapper(app);   // the menu's BACK: PORT MANAGER (or the game) again
            }
            return true;
        }
        case UiLayer::share:
            share_browser_go_up(&app->share.browser, app->share.browser.focus_remote);   // up a folder
            return true;
        default:
            return false;
    }
}

// What grabs the input now, from the modules' own state.
UiGrab grab_now(const App* app)
{
    if (app->modes.macro_recorder.state != MacroRecording::off || app->input_state.remapper_recorder.state != MacroRecording::off)
    {
        return UiGrab::macro;
    }
    if (app->input.suspended)
    {
        return UiGrab::mapping;
    }
    if (app->input.capture.active)
    {
        return UiGrab::capture;
    }
    return UiGrab::none;
}

// Every input grab ends: a SET waiting for a key, MAP CONTROLLER (it
// closes: it can't go on without the router suspended), the macro
// recorder. The router runs again.
void cancel_grabs(App* app)
{
    if (map_window_open_now(&app->input_state.map_window) && app->input.suspended)
    {
        map_window_close(&app->input_state.map_window, &app->input);
    }
    macro_recorder_cancel(&app->modes.macro_recorder, &app->input);
    // The remapper's wizard listening (Escape, BACK): it closes, nothing kept
    // (it would listen again on its own otherwise).
    if (remap_wizard_listening(&app->input_state.remapper.wizard))
    {
        close_remapper(app);
    }
    bind_capture_end(&app->input_state.remapper_capture, &app->input);
    macro_recorder_cancel(&app->input_state.remapper_recorder, &app->input);
    bind_capture_end(&app->input_state.bind_capture, &app->input);
    bind_capture_end(&app->modes.remap_capture, &app->input);
    input_capture_cancel(&app->input);
    app->input.suspended = false;
    ui_grab_end(&app->ui);
}

// What changed hands: nothing held acts in the new mode (the key that did
// it included), on the router's side and the toolkit's.
void release_input(App* app)
{
    input_hold_until_released(&app->input);
    cancel_grabs(app);
    for (size_t i = 0; i < UI_KEY_COUNT; i++)
    {
        if (app->input_state.ui_keys_down[i])
        {
            ui_toolkit_nav_key(UI_KEYS[i].key, false);
            app->input_state.ui_keys_down[i] = false;
        }
    }
    ui_toolkit_clear_keys();
    app->input_state.ui_back_since_ms = 0;
    app->input_state.ui_back_done = false;
}

// --- Changing mode ----------------------------------------------------------

// After a change of the stack: what is no longer in it closes; if the input
// changed hands, what is held is let go.
void ui_follow_changes(App* app)
{
    for (uint32_t l = 1; l < UI_LAYER_MAX; l++)
    {
        UiLayer layer = static_cast<UiLayer>(l);
        bool open = ui_is_open(&app->ui, layer);
        if (app->modes.layers_applied[l] && !open)
        {
            layer_close(app, layer);
        }
        app->modes.layers_applied[l] = open;
    }
    if (app->ui.changes == app->modes.ui_changes_seen)
    {
        return;
    }
    app->modes.ui_changes_seen = app->ui.changes;
    if (app->ui.user_pause_lifted)
    {
        app->ui.user_pause_lifted = false;
        app->game.resumed_ms = SDL_GetTicks();   // PLAY shows a moment, as toggle_user_pause
    }
    release_input(app);
    if (ui_top(&app->ui) == UiLayer::none)
    {
        remap_prompt_rescan(&app->input_state.remap_prompt);   // a remap may have been decided meanwhile
        app->input_state.mobile_home.menu_open = false;        // the phone's ☰ opens on its first page
        mobile_home_first_page(&app->input_state.mobile_home);
    }
}

void app_enter_game(App* app)
{
    ui_to_game(&app->ui);
    ui_follow_changes(app);
}

// A menu bar action done (RESET, SAVE STATE...): back to the game. From a
// hotkey in QUICK MENU or a widget, what's up stays.
void app_leave_main_menu(App* app)
{
    if (ui_context(&app->ui) == UiLayer::main_menu)
    {
        app_enter_game(app);
    }
}

void app_enter_main_menu(App* app)
{
    if (!ui_is_open(&app->ui, UiLayer::main_menu))
    {
        mobile_home_first_page(&app->input_state.mobile_home);   // the phone's ☰ opens on the menus' names
    }
    ui_open(&app->ui, UiLayer::main_menu);
    ui_follow_changes(app);
}

// --- A phone's one panel (panel_levels.h) ---------------------------------

// The panel's level up now on a phone; none when it isn't up (a window over
// it, the game, HOME alone).
PanelLevel app_panel_level(const App* app)
{
    if (!app->phone_ui)
    {
        return PanelLevel::none;
    }
    switch (ui_top(&app->ui))
    {
        case UiLayer::quick_menu:
            return PanelLevel::quick_menu;
        case UiLayer::settings:
        case UiLayer::input:
            return PanelLevel::settings;
        case UiLayer::main_menu:
            if (!game_running(app) && !app->input_state.mobile_home.menu_open)
            {
                return PanelLevel::none;   // HOME alone
            }
            return app->input_state.mobile_home.level;
        default:
            return PanelLevel::none;
    }
}

// SETTINGS (its pages and INPUT's) closes, as its ◀ closes it.
static void close_settings_level(App* app)
{
    if (app->input_state.input_window.open)
    {
        app_close(app, UiLayer::input);
    }
    if (app->settings_state.settings_window.open)
    {
        app_close(app, UiLayer::settings);
    }
}

// A tab of the strip's foot: the level picked takes the place of the one up
// (Andrés, 2026-12-20: from SETTINGS, MAIN MENU closes SETTINGS and shows
// MAIN MENU in the same panel). SETTINGS is its list of pages (2026-12-21),
// a level as MAIN MENU and TOOLS. Over the QUICK MENU a level opens on top,
// so ◀ goes back to the QUICK MENU.
void app_panel_switch(App* app, PanelLevel level)
{
    if (level == PanelLevel::none || level == PanelLevel::quick_menu)
    {
        return;
    }
    close_settings_level(app);
    MobileHome* home = &app->input_state.mobile_home;
    if (game_running(app))
    {
        app_enter_main_menu(app);   // over the QUICK MENU, which ◀ comes back to
    }
    else
    {
        home->menu_open = true;   // MAIN MENU stays at the bottom, under HOME
    }
    mobile_home_show_level(home, level);
}

// The strip SETTINGS and INPUT show on a phone: the level under them (the
// QUICK MENU's tabs, Andrés 2026-12-20: SETTINGS is the gear at the foot),
// then the foot.
void app_panel_strip(const App* app, PanelStrip* strip)
{
    *strip = PanelStrip{};
    strip->foot = app->phone_ui;
    if (app->phone_ui && ui_is_open(&app->ui, UiLayer::quick_menu))
    {
        quick_menu_strip_tabs(strip);
    }
}

// A tab of that strip: SETTINGS (a page and its list) closes, the QUICK MENU under it shows that page.
void app_panel_quick_page(App* app, int32_t page)
{
    if (page < 0 || page >= static_cast<int32_t>(QuickMenuPage::count))
    {
        return;
    }
    close_settings_level(app);
    if (ui_top(&app->ui) == UiLayer::main_menu && ui_is_open(&app->ui, UiLayer::quick_menu))
    {
        app_close(app, UiLayer::main_menu);   // SETTINGS' list over it
    }
    quick_menu_show_page(&app->modes.quick_menu, static_cast<QuickMenuPage>(page));
}

// The panel's ×: every level closes, back to the game (or to HOME).
void app_panel_close_all(App* app)
{
    close_settings_level(app);
    if (game_running(app))
    {
        app_enter_game(app);
        return;
    }
    app->input_state.mobile_home.menu_open = false;
    mobile_home_first_page(&app->input_state.mobile_home);
}

// QUICK MENU has the input.
bool quick_menu_up(const App* app)
{
    return ui_top(&app->ui) == UiLayer::quick_menu;
}

bool quick_menu_drawn_here(const App* app)
{
    return quick_menu_up(app) && !app->modes.quick_menu.page_draws;
}

void app_quick_menu_state(const App* app, QuickMenuState* state)
{
    quick_menu_state(state, &app->modes.quick_menu, &app->strings, app->game.core_name, app->game.game_name, app->phone_ui,
                     app->savestates.undo_load_size > 0);
    state->foot = app->phone_ui;   // the one panel's other levels at its strip's foot
    // PICTURE's SCREEN LAYOUT and SCREEN GAP: only while the game's views are laid out.
    state->views = app_views_relevant(app);
    state->views_apart = state->views && piccolo_settings_screen_layout(&app->settings) != ScreenLayoutMode::primary;
    state->ports = app->input_state.ports_widget.port_count > 0;   // as PORT MANAGER's hotkey
}

// What needs a game (ui_layer_needs_game), opened by the player. QUICK MENU
// already open under something: it comes back as it was.
void app_open_widget(App* app, UiLayer layer)
{
    // It opens first and the stack changes only if it did: a refusal (the DVR
    // with rewind off, no savestates or no history yet: its HUD says why)
    // leaves what was up.
    if (!game_running(app))
    {
        return;
    }
    // Linked (a console besides the game runs or starts): no DVR, from any
    // of its ways in (the hotkey, TOOLS, the QUICK MENU, the pad, rewind's
    // SHOW DVR). The game can't go back alone, and PLAY FROM HERE would cut
    // a history the consoles never went back to.
    if (layer == UiLayer::dvr && app_second_refuse_time_travel(app))
    {
        return;
    }
    if (layer == UiLayer::dvr && !dvr_widget_open(&app->game.dvr, &app->game.rewind, &app->strings, SDL_GetTicks()))
    {
        return;
    }
    if (layer == UiLayer::screen_manager && !app_views_manager_open(app))
    {
        return;   // no views in this game: nothing to lay out
    }
    if (layer == UiLayer::ports && !app->input_state.ports_widget.open)
    {
        // The cursor starts on the chip of the pad that drives the menus (the one that opened it).
        const ButtonGuide* guide = &app->input_state.button_guide;
        int32_t opener = guide->driver == ButtonGuideDriver::gamepad ? guide->gamepad : -1;
        ports_widget_open(&app->input_state.ports_widget, &app->input, opener);
    }
    if (layer == UiLayer::quick_menu && !app->modes.quick_menu.open)
    {
        quick_menu_open(&app->modes.quick_menu, app->session.state_slot);
        app->modes.quick_menu_presets = false;
        app->settings_state.core_options_ui.choose_layer = true;   // SAVE TO: the core's
    }
    ui_open(&app->ui, layer);
    ui_follow_changes(app);
}

// As app_close, but what was under shows even under the DVR (ui_close_to_under).
void app_close_to_under(App* app, UiLayer layer)
{
    layer_close(app, layer);
    app->modes.layers_applied[static_cast<uint32_t>(layer)] = false;
    ui_close_to_under(&app->ui, layer);
    ui_follow_changes(app);
}

void app_close(App* app, UiLayer layer)
{
    layer_close(app, layer);
    app->modes.layers_applied[static_cast<uint32_t>(layer)] = false;   // (done: ui_follow_changes doesn't again)
    ui_close(&app->ui, layer);
    ui_follow_changes(app);
}

static bool panel_list_open(const App* app);
static bool do_back(App* app, UiBack back, bool close_only);

// The hotkeys (and the page's burger menu): what is on top closes, anything
// else comes to the top.
void app_toggle_main_menu(App* app)
{
    if (ui_menu_shown(&app->ui))
    {
        do_back(app, ui_back(&app->ui, panel_list_open(app), false), true);   // its top window, then the menu
        return;
    }
    app_enter_main_menu(app);
}

// The menu key: in a game, the QUICK MENU, or back to the game from whatever
// is up (RESUME); without one, MAIN MENU opens and closes.
void app_menu_key(App* app)
{
    if (!game_running(app))
    {
        app_toggle_main_menu(app);
        return;
    }
    if (ui_top(&app->ui) != UiLayer::none)
    {
        if (app->ui.grab != UiGrab::none)
        {
            cancel_grabs(app);
        }
        app_panel_close_all(app);
        return;
    }
    app_open_quick_menu(app);
}

void app_toggle_widget(App* app, UiLayer layer)
{
    if (ui_top(&app->ui) == layer)
    {
        app_close(app, layer);
        return;
    }
    app_open_widget(app, layer);
}

void app_open_quick_menu(App* app)
{
    app_open_widget(app, UiLayer::quick_menu);
}

// CORE CONFIGURATION (QUICK MENU's CONFIG, GAME > CORE CONFIGURATION, HOLD
// START TO REMAP).
// `port` / `controller`: open on that controller's remap (UINT32_MAX: no).
void app_open_core_config(App* app, uint32_t port, uint32_t controller)
{
    if (!game_running(app))
    {
        return;
    }
    if (port != UINT32_MAX)
    {
        core_config_window_open_remap(&app->modes.core_config, port, controller);
    }
    else
    {
        core_config_window_open(&app->modes.core_config);
    }
    app->settings_state.core_options_ui.choose_layer = true;   // SAVE TO: the core's
    ui_open(&app->ui, UiLayer::core_config);
    ui_follow_changes(app);
}

// The controls of the core's device on the remapper's port, by the game's
// names (BIND ALL's list): REMAP ALL's steps. Again when CORE DEVICE changes.
void app_remapper_controls(App* app)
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
    remapper_set_controls(remapper, actions, labels);
}

// The remapper widget for a controller on a port (PORT MANAGER's START held,
// HOLD START TO REMAP's REMAP, CONTROLS' BIND ALL with `remap_all`, MENU >
// DEBUG), over what is up. Its EDIT MAPPING and creators run on its own
// CONTROLS instance, open on that controller's remap.
// The creators' draft, from the remapper's CONTROLS instance (every frame:
// it's kept however the widget closes) and back into it (reopened).
void app_remapper_keep_draft(App* app)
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

void app_open_remapper(App* app, uint32_t port, uint32_t controller, bool remap_all)
{
    Remapper* remapper = &app->input_state.remapper;
    if (!game_running(app) || app->session.host == nullptr || port >= INPUT_PORT_COUNT ||
        !remapper_open(remapper, &app->input, controller, port, app->session.host->port_devices[port]))
    {
        return;
    }
    app_remapper_controls(app);
    CoreConfigWindow* config = &app->input_state.remapper_config;
    *config = CoreConfigWindow{};
    config->open = true;   // (drawn by the widget, never as a window)
    config->tab = CoreConfigTab::controls;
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
static void close_remapper(App* app)
{
    remapper_close(&app->input_state.remapper, &app->input);
    bind_capture_end(&app->input_state.remapper_capture, &app->input);
    macro_recorder_cancel(&app->input_state.remapper_recorder, &app->input);
    app->input_state.remapper_config.combo_editing = false;
    app->input_state.remapper_config.macro_editing = false;
}

// --- Once per loop: following what opened and closed ------------------------

// The stack follows the windows' own flags: one opened by its module (SETTINGS'
// CHOOSE FOLDER, a MAP CONTROLLER offer during play, a core's text box) goes on
// top; one that closed itself leaves the stack.
void ui_sync_windows(App* app)
{
    for (uint32_t l = 1; l < UI_LAYER_MAX; l++)
    {
        UiLayer layer = static_cast<UiLayer>(l);
        bool flag = layer_flag(app, layer);
        bool listed = ui_is_open(&app->ui, layer);
        if (flag && !listed)
        {
            if (!ui_open(&app->ui, layer))
            {
                layer_close(app, layer);   // it needs a game, and there is none
            }
        }
        else if (!flag && listed)
        {
            app->modes.layers_applied[l] = false;   // closed or answered: nothing more to do for it
            ui_close(&app->ui, layer);
        }
    }
    ui_follow_changes(app);
}

// A grab belongs to the view that started it: INPUT's SET / BIND ALL to
// INPUT, the remap's to CORE CONFIGURATION's remap view, the macro recorder
// to the macro editor. One whose view no longer shows (the window closed by
// any of its ways, another tab, out of the remap view) ends here, in one
// place: left on, it would keep every action and the game from the
// controller, and a recording keeps the router suspended.
static void end_grabs_without_view(App* app)
{
    if (app->input_state.bind_capture.active && !app->input_state.input_window.open && !app_web_input_up(app))
    {
        bind_capture_end(&app->input_state.bind_capture, &app->input);
    }
    if (app->modes.remap_capture.active && !core_config_window_shows_remap(&app->modes.core_config))
    {
        bind_capture_end(&app->modes.remap_capture, &app->input);
    }
    if (app->modes.macro_recorder.state != MacroRecording::off &&
        !core_config_window_shows_macro_editor(&app->modes.core_config))
    {
        macro_recorder_cancel(&app->modes.macro_recorder, &app->input);
    }
    // The remapper's: EDIT MAPPING's SET off that page; the macro creator's
    // (or MACROS' editor) recording with no macro editor up.
    RemapperPage page = app->input_state.remapper.page;
    if (app->input_state.remapper_capture.active && page != RemapperPage::edit)
    {
        bind_capture_end(&app->input_state.remapper_capture, &app->input);
    }
    if (app->input_state.remapper_recorder.state != MacroRecording::off && !app->input_state.remapper_config.macro_editing)
    {
        macro_recorder_cancel(&app->input_state.remapper_recorder, &app->input);
    }
}

// A grab's start and end, as the modules report them; one whose view is gone
// ends (end_grabs_without_view), and one whose owner is gone (the mode
// changed, its window closed some way that didn't end it) is cancelled.
void ui_follow_grabs(App* app)
{
    end_grabs_without_view(app);
    UiGrab now = grab_now(app);
    if (now != UiGrab::none && app->ui.grab == UiGrab::none)
    {
        ui_grab_begin(&app->ui, now);
    }
    else if (now == UiGrab::none && app->ui.grab != UiGrab::none)
    {
        ui_grab_end(&app->ui);
    }
    if (ui_grab_orphaned(&app->ui))
    {
        SDL_Log("Input grab left behind by its window: cancelled");
        cancel_grabs(app);
    }
}

// The facts ui_derive() needs, and what it says for this loop.
UiDerived app_derive(const App* app)
{
    UiFacts facts = {};
    facts.pause_in_menu = settings_get_bool(&app->settings, PICCOLO_PAUSE_IN_MENU);
    facts.pause_on_focus_loss = settings_get_bool(&app->settings, PICCOLO_PAUSE_ON_FOCUS_LOSS);
    facts.focused = app->window_focused;
    facts.streaming = app->remote.streaming;
    facts.headless = app->remote.headless.on;
    facts.pause_on_disconnect = settings_get_bool(&app->settings, PICCOLO_PAUSE_ON_DISCONNECT);
    facts.played_with_gamepad = app->game.played_with_gamepad;
    facts.gamepad_on_port = gamepad_on_a_port(app);
    facts.background = app->game.android_background;
    facts.measuring = rewind_measuring(app);
    // A request pauses once its window shows (in the game it's a card first:
    // no pause until START held opens the window).
    facts.pairing_request = app->share.pairing.offer.request && app->share.pair_window.open;
    return ui_derive(&app->ui, &facts);
}

// --- Who has the input, and BACK --------------------------------------------

// The game has the keyboard and the controllers (GAME mode): its keys go
// to the core. Anything else up (QUICK MENU, a window widget, MAIN MENU)
// stops the core's input; HUD widgets don't.
bool game_has_keyboard(const App* app)
{
    return game_running(app) && ui_top(&app->ui) == UiLayer::none;
}

bool ui_is_up(const App* app)
{
    return !game_has_keyboard(app);
}

// A QUICK MENU's combo is up: its list, in the panel (not the toolkit's).
static bool panel_list_open(const App* app)
{
    return ui_top(&app->ui) == UiLayer::quick_menu && app->modes.quick_menu.picker != QuickMenuPicker::none;
}

static bool list_open(const App* app)
{
    return ui_toolkit_has_popup() || panel_list_open(app);
}

// What the button guide says of the top (ButtonGuideFacts).
bool ui_top_has_page(const App* app)
{
    return layer_has_page(app, ui_top(&app->ui));
}

bool ui_top_has_tabs(const App* app)
{
    UiLayer top = ui_top(&app->ui);
    // (The QUICK MENU's L / R change tabs inside its sub-lists too: the help says so there.)
    return top == UiLayer::input || (top == UiLayer::settings && !app_desktop_ui(app)) || top == UiLayer::core_config || top == UiLayer::quick_menu ||
           (top == UiLayer::remapper && app->input_state.remapper.page == RemapperPage::edit);
}

bool ui_top_page_up(App* app)
{
    return layer_page_up(app, ui_top(&app->ui));
}

// False: nothing to close (the game, or the root without one).
static bool close_top(App* app)
{
    UiLayer top = ui_top(&app->ui);
    if (top == UiLayer::none)
    {
        return false;
    }
    if (top == UiLayer::main_menu && !game_running(app))
    {
        // HOME stays; the phone's ☰ over it closes.
        bool closed = app->phone_ui && app->input_state.mobile_home.menu_open;
        app->input_state.mobile_home.menu_open = false;
        return closed;
    }
    if (top == UiLayer::dvr)
    {
        app_close_to_under(app, top);   // a step back: what it was opened over (its RESUME goes to the game)
        return true;
    }
    app_close(app, top);
    return true;
}

// The desktop's UI: neither the phone's (HOME, pages) nor a console's / TV's
// (the device, read once at the start: ui_toolkit_console). Windows that are
// panels elsewhere are windows here (Andrés, 2026-12-02, "Desktop keeps
// windows"): CONTINUE is RECENT GAMES.
bool app_desktop_ui(const App* app)
{
    return !app->phone_ui && !ui_toolkit_console();   // the QUICK MENU window's test too
}

// Returns false when nothing was there for it.
static bool do_back(App* app, UiBack back, bool close_only)
{
    switch (back)
    {
        case UiBack::none:
            // Nothing else open: the desktop's CONTINUE card, if SHOW RECENTS
            // opened it, closes (the empty screen again).
            if (app->continue_panel.opened && !ui_toolkit_has_popup())
            {
                app->continue_panel.opened = false;
                return true;
            }
            return false;
        case UiBack::cancel_grab:
            cancel_grabs(app);
            return true;
        case UiBack::close_list:
            if (panel_list_open(app))
            {
                quick_menu_close_picker(&app->modes.quick_menu);
                return true;
            }
            ui_toolkit_nav_key(UiNavKey::back, true);   // the toolkit's own: it closes on Escape
            ui_toolkit_nav_key(UiNavKey::back, false);
            return true;
        case UiBack::top:
            return (!close_only && ui_top_page_up(app)) || close_top(app);
        case UiBack::open_quick_menu:
            app_open_quick_menu(app);
            return true;
    }
    return false;
}

// Escape: as a tap of the pad's CANCEL, a page up, else the top closes
// (Andrés, 2026-12-21: PICTURE > SETTINGS left for the game; held, Escape
// goes to the game: app_input.cpp). An open list closes first: the toolkit's
// gets Escape itself, a QUICK MENU combo's here.
void ui_do_back(App* app)
{
    do_back(app, ui_back(&app->ui, panel_list_open(app), false), false);
}

// CANCEL or Escape held (or SELECT by itself): as the panel's ×, back to the
// game, whatever is up (Andrés, 2026-12-21: one rule; a tap goes back one
// step). A grab is cancelled first; with no game, the top closes.
void ui_hold_back(App* app)
{
    if (game_running(app))
    {
        if (ui_top(&app->ui) == UiLayer::none)
        {
            return;   // already there (a pad's hold and Escape's together)
        }
        if (app->ui.grab != UiGrab::none)
        {
            cancel_grabs(app);
        }
        app_panel_close_all(app);
        return;
    }
    do_back(app, ui_back(&app->ui, list_open(app), false), true);
}

// Android's back button (SDL_SCANCODE_AC_BACK): as Escape, it closes at once; in a game the QUICK
// MENU; with nothing to go back to the app goes to the background (Andrés,
// 2026-11-27 and 2026-12-01).
void app_back_button(App* app)
{
    if (rewind_measuring(app))
    {
        return;   // no input is taken
    }
    if (!do_back(app, ui_back(&app->ui, list_open(app), true), false))
    {
        piccolo_window_to_background();   // the desktop has none: nothing happens there
    }
}

// GAME > RESUME: back to the game whatever is up, every grab cancelled
// (the way out when something holds the input).
void resume_game(App* app)
{
    if (!game_running(app))
    {
        return;
    }
    cancel_grabs(app);
    app_enter_game(app);
}

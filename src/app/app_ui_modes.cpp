// What has the screen and the input: the UI modes' glue (app_ui_modes.h, ui_mode.h).

#include "app_ui_modes.h"

#include "android_activity.h"
#include "app.h"

#include <cstddef>

#include <SDL3/SDL.h>

#include "continue_window.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "input_bindings.h"
#include "libretro_host.h"
#include "map_window.h"
#include "onscreen_pad.h"
#include "pair_window.h"
#include "pairing.h"
#include "piccolo_settings.h"
#include "ports_widget.h"
#include "remap_prompt.h"
#include "remapper.h"
#include "settings.h"
#include "shader_check_view.h"
#include "ui_toolkit.h"

#include "app_devices.h"
#include "app_files.h"
#include "app_game.h"
#include "app_input.h"
#include "app_join.h"
#include "app_netplay.h"
#include "app_pair.h"
#include "app_shaders.h"
#include "app_slots.h"
#include "app_statistics.h"
#include "app_tour.h"
#include "app_web.h"
#include "app_remapper.h"
#include "app_headless.h"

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
        case UiLayer::slots:
            return app->slots.open;
        case UiLayer::save_file:
            return app->save_file.open;
        case UiLayer::choose_shader:
            return app->shaders.picker.open;
        case UiLayer::settings_error:
            return app->files.settings_error_open;
        case UiLayer::netplay:
            return app->netplay.window.open;
        case UiLayer::pair:
            return app->pair.window.open;
        case UiLayer::devices:
            return app->settings_state.devices_window.open;
        case UiLayer::load_game:
            return app->settings_state.picker.open && app->settings_state.picker.mode != FilePickerMode::folder;
        case UiLayer::choose_folder:
            return app->settings_state.picker.open && app->settings_state.picker.mode == FilePickerMode::folder;
        case UiLayer::settings:
            return app->settings_state.settings_window.open;
        case UiLayer::image_settings:
            return app->modes.image.open;
        case UiLayer::shader_params:
            return app->modes.params.open;
        case UiLayer::core_options:
            return app->settings_state.core_options_manager;
        case UiLayer::cores:
            return app->settings_state.cores_window.open;
        case UiLayer::share:
            return app->share.file_manager_window.open;
        case UiLayer::input:
            return app->input_state.input_window.open;
        case UiLayer::map_controller:
            return map_window_open_now(&app->input_state.map_window);
        case UiLayer::load_core:
            return app->load.core_open;
        case UiLayer::device_game:
            return app_devices_window_open(app);
        case UiLayer::safe_start:
            return app->files.safe_start_open;
        case UiLayer::newer_save:
            return app->save_file.asking;
        case UiLayer::debug:
            return app->debug.show_debug_window;
        case UiLayer::about:
            return app->debug.about_window.open;
        case UiLayer::help:
            return app->debug.help_window.open;
        case UiLayer::tour:
            return app->tour.widget.open;
        case UiLayer::continue_window:
            return app->continue_card.window.open;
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
            app_close_remapper(app);   // (what was done stays)
            break;
        case UiLayer::link_cable:
            app_link_ui_cancel(app);   // as its CANCEL (from the card: not again this game)
            break;
        case UiLayer::screen_manager:
            app_views_manager_closed(app);   // the layout chosen stays (and is saved)
            break;
        case UiLayer::slots:
            app_slots_closed(app);   // the slot picked stays
            break;
        case UiLayer::save_file:
            app_save_file_close(app);
            break;
        case UiLayer::choose_shader:
            app->shaders.picker.open = false;
            break;
        case UiLayer::settings_error:
            app->files.settings_error_open = false;   // only informs: nothing else waits for it
            break;
        case UiLayer::netplay:
            app_netplay_closed(app);   // (a room stays open)
            break;
        case UiLayer::devices:
            app->settings_state.devices_window.open = false;
            break;
        case UiLayer::pair:
        {
            if (!ui_is_open(&app->ui, UiLayer::pair) && app->pair.pairing.offer.request)
            {
                app->pair.window.open = false;
                break;
            }
            PairWindowAction action;   // as its CLOSE: a request shown is refused
            pair_window_back_action(&app->pair.window, &app->pair.pairing, &action);
            pair_apply(app, &action);
            break;
        }
        case UiLayer::load_game:
        case UiLayer::choose_folder:
            app->settings_state.picker.open = false;
            break;
        case UiLayer::settings:
            app->settings_state.settings_window.open = false;
            break;
        case UiLayer::image_settings:
            app->modes.image.open = false;
            break;
        case UiLayer::shader_params:
            app->modes.params.open = false;
            break;
        case UiLayer::core_options:
            app->settings_state.core_options_manager = false;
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
        case UiLayer::load_core:
            app->load.core_open = false;   // as its CANCEL
            break;
        case UiLayer::device_game:
            app_devices_cancel(app);   // as its CANCEL
            break;
        case UiLayer::safe_start:
            app->files.safe_start_open = false;   // no answer: the game doesn't start
            // This can run with the network lock held, and answering takes it:
            // the main loop answers (net_answer_load_refused).
            app->net.load_refused = true;
            break;
        case UiLayer::newer_save:
            app_save_file_stop_asking(app);   // no answer: the game doesn't start
            break;
        case UiLayer::debug:
            app->debug.show_debug_window = false;
            break;
        case UiLayer::about:
            app->debug.about_window.open = false;
            break;
        case UiLayer::help:
            app->debug.help_window.open = false;
            break;
        case UiLayer::tour:
            app_tour_end(app);
            break;
        case UiLayer::continue_window:
            continue_window_close(&app->continue_card.window);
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
            ui_toolkit_close_popups();   // the bar's dropdowns: they'd be open when it shows again
            break;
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
            return adjust_panel_takes_back(&app->modes.image.panel);
        case UiLayer::shader_params:
            return adjust_panel_takes_back(&app->modes.params.panel);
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
        case UiLayer::help:
            return app->phone_ui && app->debug.help_window.reading;   // a page: the sections again
        case UiLayer::tour:
            return app->tour.widget.at > 0;
        case UiLayer::save_file:
        case UiLayer::newer_save:
            return app_save_file_has_page(app);   // COPY's list, which save to replace
        case UiLayer::netplay:
        {
            // SHOW QR's window over it; in the one panel, a page up, or out of a join (the rooms again).
            const NetplayPanel* panel = &app->netplay.window.panel;
            bool page = netplay_page_parent(panel->page) != NetplayPage::none || panel->page == NetplayPage::joining;
            return panel->on ? page : app->netplay.window.qr_open;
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
        case UiLayer::netplay:
            app->netplay.window.qr_open = false;
            if (app->netplay.window.panel.on && !netplay_panel_back(&app->netplay.window.panel))
            {
                app_join_cancel(app);
            }
            return true;
        case UiLayer::quick_menu:
            return quick_menu_back(&app->modes.quick_menu);
        case UiLayer::save_file:
        case UiLayer::newer_save:
            app_save_file_page_up(app);
            return true;
        case UiLayer::load_game:
        case UiLayer::choose_folder:
            return file_picker_back(&app->settings_state.picker);   // up a folder, or out of a list
        case UiLayer::image_settings:
        case UiLayer::shader_params:
            adjust_panel_back();   // the slider taken is let go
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
                app_close_remapper(app);   // the menu's BACK: PORT MANAGER (or the game) again
            }
            return true;
        }
        case UiLayer::share:
            share_browser_go_up(&app->share.browser, app->share.browser.focus_remote);   // up a folder
            return true;
        case UiLayer::help:
            return help_window_back(&app->debug.help_window);
        default:
            return false;
    }
}

// What grabs the input now, from the modules' own state.
UiGrab grab_now(const App* app)
{
    if (app->input_state.remapper_recorder.state != MacroRecording::off)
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
    // The remapper's wizard listening (Escape, BACK): it closes, nothing kept
    // (it would listen again on its own otherwise).
    if (remap_wizard_listening(&app->input_state.remapper.wizard))
    {
        app_close_remapper(app);
    }
    bind_capture_end(&app->input_state.remapper_capture, &app->input);
    macro_recorder_cancel(&app->input_state.remapper_recorder, &app->input);
    bind_capture_end(&app->input_state.bind_capture, &app->input);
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
    app_input_release_ui_keys(app);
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
        case UiLayer::netplay:
            if (!app->netplay.window.panel.on)
            {
                return PanelLevel::none;
            }
            return ui_is_open(&app->ui, UiLayer::quick_menu) ? PanelLevel::quick_menu : PanelLevel::tools;
        default:
            return PanelLevel::none;
    }
}

// What is over the panel's other levels closes, as its ◀ closes it: SETTINGS
// (its pages and INPUT's) and NETPLAY's pages.
static void close_level_over(App* app)
{
    if (app_netplay_panel_up(app))
    {
        app_close(app, UiLayer::netplay);   // (a room stays open)
    }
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
    close_level_over(app);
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

// The tabs up SETTINGS' strip on a phone: the level under it (the QUICK MENU's,
// Andrés 2026-12-20: SETTINGS is the gear at the foot).
void app_panel_strip(const App* app, PanelStrip* strip)
{
    *strip = PanelStrip{};
    if (app->phone_ui && ui_is_open(&app->ui, UiLayer::quick_menu))
    {
        quick_menu_strip_tabs(strip);
    }
}

// A tab of that strip: what is over the QUICK MENU closes, and it shows that page.
void app_panel_quick_page(App* app, int32_t page)
{
    if (page < 0 || page >= static_cast<int32_t>(QuickMenuPage::count))
    {
        return;
    }
    close_level_over(app);
    if (ui_top(&app->ui) == UiLayer::main_menu && ui_is_open(&app->ui, UiLayer::quick_menu))
    {
        app_close(app, UiLayer::main_menu);   // SETTINGS' list over it
    }
    quick_menu_show_page(&app->modes.quick_menu, static_cast<QuickMenuPage>(page));
}

// The desktop's menu for the running game is the bar's GAME, not the QUICK
// MENU's panel, whose pages are windows there (Andrés, 2026-12-27). The
// browser has the bar, so the same goes for it: its panel beside the bar was
// half a phone's UI (Andrés, 2026-12-29). The page's own menu (☰) is drawn by
// the page (app_web.cpp).
bool app_game_menu_on_bar(const App* app)
{
    return app_desktop_ui(app);
}

// Leaving the running game's menu resumes it, also from the player's own pause
// (Andrés, 2026-12-02: "salir del menú es un resume forzoso"): the QUICK
// MENU's is ui_mode.cpp's.
static void game_menu_left(App* app)
{
    if (app_game_menu_on_bar(app) && ui_is_open(&app->ui, UiLayer::main_menu) && app->ui.user_paused)
    {
        toggle_user_pause(app);
    }
}

// The panel's ×: every level closes, back to the game (or to HOME).
void app_panel_close_all(App* app)
{
    close_level_over(app);
    if (game_running(app))
    {
        game_menu_left(app);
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

// ROTATE does something: a phone, or a window (the browser's page owns its own).
bool app_screen_rotates(const App* app)
{
    return app->phone_ui || (!PICCOLO_BROWSER && (SDL_GetWindowFlags(app->shell.window) & SDL_WINDOW_FULLSCREEN) == 0);
}

void app_quick_menu_state(const App* app, QuickMenuState* state)
{
    quick_menu_state(state, &app->modes.quick_menu, &app->strings, app->game.core_name, app->game.game_name, app->phone_ui,
                     app->savestates.undo_save_ready, app->savestates.undo_load_size > 0);
    state->foot = app->phone_ui;   // the one panel's other levels at its strip's foot
    // PICTURE's SCREEN LAYOUT and SCREEN GAP: only while the game's views are laid out.
    state->views = app_views_relevant(app);
    state->views_apart = app_views_apart(app);
    state->ports = app->input_state.ports_widget.port_count > 0;   // as PORT MANAGER's hotkey
    state->touch_shown = touch_device_visible(&app->input_state.touch_device);
    state->rotates = app_screen_rotates(app);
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
    if (layer == UiLayer::dvr && app_second_refuse_rewind(app))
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
    if (layer == UiLayer::slots)
    {
        app_slots_open(app);
    }
    if (layer == UiLayer::save_file && !app_save_file_open(app))
    {
        return;   // no saves are kept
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

void app_toggle_widget(App* app, UiLayer layer)
{
    if (ui_top(&app->ui) == layer)
    {
        app_close(app, layer);
        return;
    }
    app_open_widget(app, layer);
}

// GAME > CORE SETTINGS, CONTROLS, PICTURE: that page of the QUICK MENU (on
// the desktop a window with it alone).
void app_open_quick_page(App* app, QuickMenuPage page)
{
    app_open_widget(app, UiLayer::quick_menu);
    if (quick_menu_up(app))
    {
        quick_menu_show_page(&app->modes.quick_menu, page);
    }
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
// INPUT, the remap's to EDIT MAPPING, the macro recorder to the macro
// creator. One whose view no longer shows (the window closed by
// any of its ways, another tab, out of the remap view) ends here, in one
// place: left on, it would keep every action and the game from the
// controller, and a recording keeps the router suspended.
static void end_grabs_without_view(App* app)
{
    if (app->input_state.bind_capture.active && !app->input_state.input_window.open && !app_web_input_up(app))
    {
        bind_capture_end(&app->input_state.bind_capture, &app->input);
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

// Somebody plays the game from another device: one that streams it, one whose pad
// is on a port (GAMEPAD too: from REMOTE PLAY to GAMEPAD the stream stops and the
// game paused with piccolo's window behind: Andrés, 2026-12-25), or the other
// players of a netplay room. One only connected (FILE MANAGER) doesn't count.
bool app_played_away(const App* app)
{
    return app->remote.streaming || app->remote.people.playing || app->remote.netplay_playing;
}

// The facts ui_derive() needs.
static UiFacts derive_facts(const App* app)
{
    UiFacts facts = {};
    facts.pause_in_menu = settings_get_bool(&app->settings, PICCOLO_PAUSE_IN_MENU);
    facts.pause_on_focus_loss = settings_get_bool(&app->settings, PICCOLO_PAUSE_ON_FOCUS_LOSS);
    facts.focused = app->window_focused;
    facts.played_away = app_played_away(app);
    facts.headless = headless_game_away(app);
    facts.pause_on_disconnect = settings_get_bool(&app->settings, PICCOLO_PAUSE_ON_DISCONNECT);
    facts.played_with_gamepad = app->game.played_with_gamepad;
    facts.gamepad_on_port = gamepad_on_a_port(app);
    facts.background = app->game.android_background || app->game.android_small_window;
    facts.measuring = rewind_measuring(app);
    // A request pauses once its window shows (in the game it's a card first:
    // no pause until START held opens the window).
    facts.pairing_request = app->pair.pairing.offer.request && app->pair.window.open;
    return facts;
}

// What ui_derive() says for this loop.
UiDerived app_derive(const App* app)
{
    UiFacts facts = derive_facts(app);
    return ui_derive(&app->ui, &facts);
}

// The game would go on for somebody who plays from another device if piccolo
// went behind Android's other apps now.
bool app_goes_on_behind(const App* app)
{
    UiFacts facts = derive_facts(app);
    facts.background = true;
    return game_running(app) && facts.played_away && ui_derive(&app->ui, &facts).pause == 0;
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
    return top == UiLayer::input || (top == UiLayer::settings && !app_desktop_ui(app)) ||
           (top == UiLayer::quick_menu && !app->modes.quick_menu.window) ||
           (top == UiLayer::netplay && app->netplay.window.panel.on && ui_is_open(&app->ui, UiLayer::quick_menu)) ||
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

// Over a game the bar shows for its open dropdown: BACK closes both, so one
// tap goes back to the game (a menu inside it closes first, by itself).
bool app_menu_bar_only(const App* app)
{
    return ui_top(&app->ui) == UiLayer::main_menu && game_running(app) && app_game_menu_on_bar(app) &&
           ui_toolkit_popup_count() == 1;
}

// Returns false when nothing was there for it.
static bool do_back(App* app, UiBack back, bool close_only)
{
    switch (back)
    {
        case UiBack::none:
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
            if (app_menu_bar_only(app))
            {
                game_menu_left(app);
            }
            return (!close_only && ui_top_page_up(app)) || close_top(app);
        case UiBack::open_quick_menu:
            app_open_game_menu(app);
            return true;
    }
    return false;
}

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

// The menu of the running game: the bar with GAME dropped down, the focus on
// RESUME; the QUICK MENU's panel where there is no bar.
void app_open_game_menu(App* app)
{
    if (!app_game_menu_on_bar(app))
    {
        app_open_widget(app, UiLayer::quick_menu);
        return;
    }
    app_enter_main_menu(app);
    app->menus.open_menu = MENU_BAR_GAME;
}

// The menu key: in a game, its menu, or back to the game from whatever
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
    app_open_game_menu(app);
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
    if (ui_top(&app->ui) == UiLayer::tour)
    {
        app_tour_back(app);   // (the open menu under it is the tour's)
        return;
    }
    if (!do_back(app, ui_back(&app->ui, list_open(app), true), false))
    {
        android_activity_to_background();   // the desktop has none: nothing happens there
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

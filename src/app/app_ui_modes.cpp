#include "app_ui_modes.h"

#include "app.h"

#include <cstddef>

#include <SDL3/SDL.h>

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
#include "remap_prompt.h"
#include "settings.h"
#include "shader_check_view.h"
#include "ui_toolkit.h"

#include "app_files.h"
#include "app_game.h"
#include "app_input.h"
#include "app_pair.h"
#include "app_shaders.h"

// ---------------------------------------------------------------------------
// UI modes (ui_mode.h): what has the screen and the input
// ---------------------------------------------------------------------------
//
// app->ui is the truth. The windows keep their own open flags (their
// modules close themselves: an X, a choice); ui_sync_windows() keeps MAIN
// MENU's stack in step with them, once per loop. Every mode change goes
// through ui_follow_changes(): held keys are let go, input grabs cancelled,
// and whatever the old mode had open closes.

// --- Windows and input grabs ------------------------------------------------

// A MAIN MENU window's own open flag, in its module.
static bool window_flag(const App* app, UiWindow window)
{
    switch (window)
    {
        case UiWindow::load_game:
            return app->settings_state.picker.open && app->settings_state.picker.mode != FilePickerMode::folder;
        case UiWindow::choose_folder:
            return app->settings_state.picker.open && app->settings_state.picker.mode == FilePickerMode::folder;
        case UiWindow::settings:
            return app->settings_state.settings_window.open;
        case UiWindow::image_settings:
            return app->settings_state.settings_window.image_open;
        case UiWindow::core_options:
            return app->settings_state.core_options_manager;
        case UiWindow::core_config:
            return app->modes.core_config.open;
        case UiWindow::cores:
            return app->settings_state.cores_window.open;
        case UiWindow::share:
            return app->share.file_manager_window.open;
        case UiWindow::input:
            return app->input_state.input_window.open;
        case UiWindow::map_controller:
            return map_window_open_now(&app->input_state.map_window);
        case UiWindow::safe_start:
            return app->files.safe_start_open;
        case UiWindow::debug:
            return app->debug.show_debug_window;
        case UiWindow::about:
            return app->debug.about_window.open;
        case UiWindow::pad_editor:
            return app->input_state.onscreen_pad.editor.active;
        case UiWindow::none:
        case UiWindow::count:
            break;
    }
    return false;
}

// Closes a MAIN MENU window through its module.
static void window_close(App* app, UiWindow window)
{
    switch (window)
    {
        case UiWindow::load_game:
        case UiWindow::choose_folder:
            app->settings_state.picker.open = false;
            break;
        case UiWindow::settings:
            app->settings_state.settings_window.open = false;
            break;
        case UiWindow::image_settings:
            app->settings_state.settings_window.image_open = false;
            break;
        case UiWindow::core_options:
            app->settings_state.core_options_manager = false;
            break;
        case UiWindow::core_config:
            app->modes.core_config.open = false;
            app->shaders.picker.open = false;   // CORE CONFIGURATION > SHADER > CHOOSE
            break;
        case UiWindow::cores:
            app->settings_state.cores_window.open = false;
            break;
        case UiWindow::share:
            app->share.file_manager_window.open = false;
            break;
        case UiWindow::input:
            app->input_state.input_window.open = false;
            break;
        case UiWindow::map_controller:
            map_window_close(&app->input_state.map_window, &app->input);
            break;
        case UiWindow::safe_start:
            app->files.safe_start_open = false;   // no answer: the game doesn't start
            // This can run with the network lock held, and answering takes it:
            // the main loop answers (net_answer_load_refused).
            app->net.load_refused = true;
            break;
        case UiWindow::debug:
            app->debug.show_debug_window = false;
            break;
        case UiWindow::about:
            app->debug.about_window.open = false;
            break;
        case UiWindow::pad_editor:
            onscreen_pad_edit_end(&app->input_state.onscreen_pad);   // EDIT LAYOUT: DONE
            save_settings(app);                           // its FILL / BORDER / LABELS
            break;
        case UiWindow::none:
        case UiWindow::count:
            break;
    }
}

// What grabs the input now, from the modules' own state.
UiGrab grab_now(const App* app)
{
    if (app->modes.macro_recorder.state != MacroRecording::off)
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

// The widget that just stopped being the mode gets its own back: the core's
// text box is cancelled (the core waits for an answer), KEEP / REVERT reverts.
static void widget_left(App* app, UiWidget widget)
{
    switch (widget)
    {
        case UiWidget::quick_menu:
            app->modes.quick_menu.open = false;
            break;
        case UiWidget::ports:
            if (app->input_state.ports_widget.open)
            {
                ports_widget_close(&app->input_state.ports_widget, &app->input);
            }
            break;
        case UiWidget::text_input:
            if (text_input_pending(app))
            {
                libretro_host_text_input_answer(app->session.host, nullptr);
            }
            break;
        case UiWidget::shader_check:
            if (shader_check_asking(app))
            {
                shader_check_answer(app, ShaderCheckChoice::revert);
            }
            break;
        case UiWidget::dvr:
            if (app->game.dvr.open)
            {
                dvr_widget_close(&app->game.dvr, &app->game.rewind);   // BACK TO NOW
            }
            break;
        case UiWidget::none:
            break;
    }
}

// --- Changing mode ----------------------------------------------------------

// After a transition: if the mode changed, input is released and what the
// old mode had open closes.
void ui_follow_changes(App* app)
{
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
    if (app->ui.mode == UiMode::game)
    {
        remap_prompt_rescan(&app->input_state.remap_prompt);   // a remap may have been decided meanwhile
    }
    for (uint32_t w = 1; w < UI_WINDOW_MAX; w++)
    {
        UiWindow window = static_cast<UiWindow>(w);
        if (window_flag(app, window) && !ui_window_open(&app->ui, window))
        {
            window_close(app, window);
        }
    }
    UiWidget widget = app->ui.mode == UiMode::widget ? app->ui.widget : UiWidget::none;
    if (app->modes.ui_widget_applied != widget)
    {
        widget_left(app, app->modes.ui_widget_applied);
        app->modes.ui_widget_applied = widget;
    }
}

void app_enter_game(App* app)
{
    ui_enter_game(&app->ui);
    ui_follow_changes(app);
}

// A menu bar action done (RESET, SAVE STATE...): back to the game. From a
// hotkey in QUICK MENU or a widget, what's up stays.
void app_leave_main_menu(App* app)
{
    if (app->ui.mode == UiMode::main_menu)
    {
        app_enter_game(app);
    }
}

void app_enter_main_menu(App* app)
{
    ui_enter_main_menu(&app->ui);
    ui_follow_changes(app);
}

// QUICK MENU is the window widget that's up.
bool quick_menu_up(const App* app)
{
    return app->ui.mode == UiMode::widget && app->ui.widget == UiWidget::quick_menu;
}

void app_open_widget(App* app, UiWidget widget)
{
    // The widget opens first and the mode changes only if it did: a refusal
    // (the DVR with rewind off, no savestates or no history yet: its HUD says
    // why) leaves what was up, the QUICK MENU included.
    if (widget == UiWidget::dvr)
    {
        if (!game_running(app) || !dvr_widget_open(&app->game.dvr, &app->game.rewind, &app->strings, SDL_GetTicks()))
        {
            return;
        }
    }
    if (ui_enter_widget(&app->ui, widget))
    {
        if (widget == UiWidget::ports)
        {
            ports_widget_open(&app->input_state.ports_widget, &app->input);
        }
        else if (widget == UiWidget::quick_menu)
        {
            quick_menu_open(&app->modes.quick_menu, app->session.state_slot);
            app->modes.quick_menu_presets = false;
            app->settings_state.core_options_ui.choose_layer = true;   // SAVE TO: the most specific layer in use
        }
    }
    ui_follow_changes(app);
}

void app_open_quick_menu(App* app)
{
    app_open_widget(app, UiWidget::quick_menu);
}

// CORE CONFIGURATION (QUICK MENU's CONFIG, GAME > CORE CONFIGURATION, HOLD
// START TO REMAP): a MAIN MENU window, so opening it closes QUICK MENU.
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
    app->settings_state.core_options_ui.choose_layer = true;   // SAVE TO: the most specific layer in use
    ui_push_window(&app->ui, UiWindow::core_config);
    ui_follow_changes(app);
}

// --- Once per loop: following what opened and closed ------------------------

// MAIN MENU's stack follows the windows' own flags: one opened by its
// module (SETTINGS' CHOOSE FOLDER, INPUT's MAP CONTROLLER, a MAP CONTROLLER
// offer during play) is pushed, entering MAIN MENU; one that closed itself
// leaves the stack.
void ui_sync_windows(App* app)
{
    for (uint32_t w = 1; w < UI_WINDOW_MAX; w++)
    {
        UiWindow window = static_cast<UiWindow>(w);
        bool open = window_flag(app, window);
        bool listed = ui_window_open(&app->ui, window);
        if (open && !listed)
        {
            ui_push_window(&app->ui, window);
        }
        else if (!open && listed)
        {
            ui_remove_window(&app->ui, window);
        }
    }
    ui_follow_changes(app);
}

// Widgets that closed themselves go back to the game; the windows the
// game asks for (a core's text box, KEEP / REVERT) open from GAME or QUICK
// MENU. In MAIN MENU they wait until it's closed: they don't take over what
// the player is doing there.
void ui_follow_widgets(App* app)
{
    if (app->ui.mode == UiMode::widget)
    {
        bool up = true;
        switch (app->ui.widget)
        {
            case UiWidget::quick_menu:
                up = app->modes.quick_menu.open;
                break;
            case UiWidget::ports:
                up = app->input_state.ports_widget.open;
                break;
            case UiWidget::text_input:
                up = text_input_pending(app);
                break;
            case UiWidget::shader_check:
                up = shader_check_asking(app);
                break;
            case UiWidget::dvr:
                up = app->game.dvr.open;
                break;
            case UiWidget::none:
                break;
        }
        if (!up)
        {
            app->modes.ui_widget_applied = UiWidget::none;   // answered: nothing more to do for it
            app_enter_game(app);
        }
    }
    if (app->ui.mode == UiMode::game || quick_menu_up(app))
    {
        if (text_input_pending(app))
        {
            app_open_widget(app, UiWidget::text_input);
        }
        else if (shader_check_asking(app))
        {
            app_open_widget(app, UiWidget::shader_check);
        }
    }
}

// A grab belongs to the view that started it: INPUT's SET / BIND ALL to
// INPUT, the remap's to CORE CONFIGURATION's remap view, the macro recorder
// to the macro editor. One whose view no longer shows (the window closed by
// any of its ways, another tab, out of the remap view) ends here, in one
// place: left on, it would keep every action and the game from the
// controller, and a recording keeps the router suspended.
static void end_grabs_without_view(App* app)
{
    if (app->input_state.bind_capture.active && !app->input_state.input_window.open)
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
    return game_running(app) && app->ui.mode == UiMode::game;
}

bool ui_is_up(const App* app)
{
    return !game_has_keyboard(app);
}

// What is up besides the modes and MAIN MENU's stack, for ui_back.
static UiBackFacts back_facts(const App* app)
{
    UiBackFacts facts = {};
    facts.popup = app->input_state.onscreen_pad.menu_open || ui_toolkit_has_popup();
    facts.preview = debug_preview_shown(&app->debug.debug_previews);
    facts.loose_window = app->share.pair_window.open || app->guest.guest_window.open;
    facts.phone_submenu = app->phone_ui && app->input_state.mobile_home.submenu > 0;
    facts.phone_menu = app->phone_ui && app->input_state.mobile_home.menu_open;
    // A view inside CORE CONFIGURATION (its shader picker, the remap view)
    // closes before the window, while it's the top one.
    facts.sub_view = ui_top_window(&app->ui) == UiWindow::core_config &&
                     (app->shaders.picker.open || core_config_window_sub_view(&app->modes.core_config, &app->modes.remap_capture));
    return facts;
}

// PAIR (as its CLOSE: a request shown is refused) or REMOTE PLAY TOGETHER
// (its link stays): they live outside MAIN MENU's stack. PAIR first: a
// request raises it over everything.
static void close_loose_window(App* app)
{
    if (app->share.pair_window.open)
    {
        PairWindowAction action;
        pair_window_back_action(&app->share.pair_window, &app->share.pairing, &action);
        pair_apply(app, &action);
        return;
    }
    app->guest.guest_window.open = false;
}

// What ui_back / ui_back_button decided.
static void do_back(App* app, UiBack back)
{
    switch (back)
    {
        case UiBack::none:
            break;
        case UiBack::cancel_grab:
            cancel_grabs(app);
            break;
        case UiBack::close_popup:
            if (app->input_state.onscreen_pad.menu_open)
            {
                app->input_state.onscreen_pad.menu_open = false;
            }
            else
            {
                ui_toolkit_nav_key(UiNavKey::back, true);   // the toolkit's own: it closes on Escape
                ui_toolkit_nav_key(UiNavKey::back, false);
            }
            break;
        case UiBack::close_preview:
            debug_preview_end(&app->debug.debug_previews);
            break;
        case UiBack::close_loose_window:
            close_loose_window(app);
            break;
        case UiBack::close_phone_submenu:
            app->input_state.mobile_home.focus_menu = app->input_state.mobile_home.submenu;   // back on its row
            app->input_state.mobile_home.submenu = 0;
            app->input_state.mobile_home.menu_scroll = 0.0f;
            break;
        case UiBack::close_phone_menu:
            app->input_state.mobile_home.menu_open = false;
            break;
        case UiBack::close_sub_view:
            if (app->shaders.picker.open)
            {
                app->shaders.picker.open = false;
            }
            else
            {
                core_config_window_close_sub_view(&app->modes.core_config);
            }
            break;
        case UiBack::close_widget:
        case UiBack::to_game:
            app_enter_game(app);   // (a widget's own back runs as it stops being the mode)
            break;
        case UiBack::close_window:
        {
            UiWindow top = ui_top_window(&app->ui);
            if (top == UiWindow::share &&
                (!app->share.browser.conflicts.empty() || !app->share.browser.delete_asked.empty() ||
                 app->share.file_manager_window.name_mode != FileManagerNameMode::none))
            {
                break;   // its question (REPLACE?, DELETE, the name) takes Escape
            }
            window_close(app, top);
            ui_remove_window(&app->ui, top);
            break;
        }
        case UiBack::open_quick_menu:
            app_open_quick_menu(app);
            break;
        case UiBack::to_background:
            piccolo_window_to_background();   // the desktop has none: nothing happens there
            break;
    }
}

// Escape / B: back, the same in every mode (ui_back): a grab is cancelled,
// the debug preview, PAIR or REMOTE PLAY, the phone's ☰, CORE
// CONFIGURATION's view, the widget or MAIN MENU's top window closes, then
// the game.
// BACK on the QUICK MENU: a page inside it goes back to its list first (true:
// done). Closing it resumes the game, the player's pause too (ui_mode.cpp).
static bool quick_menu_back_step(App* app)
{
    if (!quick_menu_up(app))
    {
        return false;
    }
    if (quick_menu_back(&app->modes.quick_menu))
    {
        return true;
    }
    return false;
}

void ui_do_back(App* app)
{
    if (quick_menu_back_step(app))
    {
        return;
    }
    UiBackFacts facts = back_facts(app);
    do_back(app, ui_back(&app->ui, &facts));
}

// Android's back button (SDL_SCANCODE_AC_BACK; ui_back_button): in a game
// the QUICK MENU, back again closes it; anywhere else back, as Escape (the
// grab, the pad's burger menu, an open list, then the window or widget on
// top closes); at the root the app goes to the background (Andrés,
// 2026-11-27 and 2026-12-01).
void app_back_button(App* app)
{
    if (rewind_measuring(app))
    {
        return;   // no input is taken
    }
    if (quick_menu_back_step(app))
    {
        return;
    }
    UiBackFacts facts = back_facts(app);
    do_back(app, ui_back_button(&app->ui, &facts));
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

// Checks piccolo's UI modes (src/ui/ui_mode.h) with no window: the transitions,
// MAIN MENU's stack, what Esc / B does, grabs and their owners, and what is
// derived from the mode (input layer, hotkeys, overlay, pause causes).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "ui_mode.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void test_transitions()
{
    UiState state = {};
    check(state.mode == UiMode::main_menu, "start: MAIN MENU (nothing runs)");
    check(!ui_enter_game(&state) && state.mode == UiMode::main_menu, "no game: GAME refused");
    check(!ui_enter_widget(&state, UiWidget::quick_menu), "no game: QUICK MENU refused");
    check(!ui_enter_widget(&state, UiWidget::ports), "no game: widgets refused");
    ui_push_window(&state, UiWindow::load_game);

    uint32_t changes = state.changes;
    ui_game_started(&state);
    check(state.mode == UiMode::game && state.window_count == 0, "a game starts: GAME, LOAD GAME closed");
    check(state.changes == changes + 1, "a game starts: counted as a change");

    check(ui_enter_widget(&state, UiWidget::quick_menu) && state.mode == UiMode::widget &&
              state.widget == UiWidget::quick_menu,
          "F1: QUICK MENU (a window widget)");
    check(!ui_enter_widget(&state, UiWidget::quick_menu), "QUICK MENU again: no change");
    check(ui_enter_widget(&state, UiWidget::ports) && state.mode == UiMode::widget && state.widget == UiWidget::ports,
          "a window widget from QUICK MENU replaces it");
    check(ui_enter_widget(&state, UiWidget::text_input) && state.widget == UiWidget::text_input,
          "one window widget at a time");
    check(ui_enter_main_menu(&state) && state.widget == UiWidget::none, "MAIN MENU closes the widget");
    check(ui_enter_widget(&state, UiWidget::quick_menu) && state.widget == UiWidget::quick_menu, "F1 in MAIN MENU: QUICK MENU");
    ui_push_window(&state, UiWindow::core_config);
    check(state.mode == UiMode::main_menu && ui_top_window(&state) == UiWindow::core_config && state.widget == UiWidget::none,
          "CONFIG: CORE CONFIGURATION, a MAIN MENU window, closes QUICK MENU");
    ui_remove_window(&state, UiWindow::core_config);

    ui_push_window(&state, UiWindow::settings);
    check(state.mode == UiMode::main_menu && ui_top_window(&state) == UiWindow::settings, "a window enters MAIN MENU");
    ui_push_window(&state, UiWindow::choose_folder);
    ui_push_window(&state, UiWindow::settings);
    check(state.window_count == 2 && ui_top_window(&state) == UiWindow::settings, "an open window moves to the top");
    ui_remove_window(&state, UiWindow::settings);
    check(ui_top_window(&state) == UiWindow::choose_folder && state.mode == UiMode::main_menu, "closing one keeps MAIN MENU");
    check(ui_enter_widget(&state, UiWidget::ports) && state.window_count == 0, "F3 in MAIN MENU: its windows close, DEVICES opens");

    changes = state.changes;
    ui_game_stopped(&state);
    check(state.mode == UiMode::main_menu && state.widget == UiWidget::none, "the game stops: MAIN MENU");
    check(state.changes == changes + 1, "the game stops: counted");
}

static void test_back()
{
    UiState state = {};
    UiBackFacts none = {};
    UiBackFacts sub_view = {};
    sub_view.sub_view = true;
    check(ui_back(&state, &none) == UiBack::none, "back: the bar alone with nothing running stays");
    ui_game_started(&state);
    check(ui_back(&state, &none) == UiBack::none, "back: in GAME it's the game's");
    ui_enter_widget(&state, UiWidget::quick_menu);
    check(ui_back(&state, &none) == UiBack::close_widget, "back: QUICK MENU closes (a widget)");
    ui_push_window(&state, UiWindow::core_config);
    check(ui_back(&state, &sub_view) == UiBack::close_sub_view, "back: CORE CONFIGURATION's remap view first");
    check(ui_back(&state, &none) == UiBack::close_window, "back: then the window");
    ui_remove_window(&state, UiWindow::core_config);
    ui_enter_widget(&state, UiWidget::shader_check);
    check(ui_back(&state, &none) == UiBack::close_widget, "back: a widget's own back");
    ui_push_window(&state, UiWindow::settings);
    check(ui_back(&state, &none) == UiBack::close_window, "back: MAIN MENU's top window");
    ui_remove_window(&state, UiWindow::settings);
    check(ui_back(&state, &none) == UiBack::to_game, "back: the bar alone to GAME");
    ui_push_window(&state, UiWindow::input);
    ui_grab_begin(&state, UiGrab::capture);
    check(ui_back(&state, &none) == UiBack::cancel_grab, "back: a grab is cancelled first");
}

// PAIR and REMOTE PLAY TOGETHER live outside MAIN MENU's stack: back closes
// them first, wherever they are up (c7).
static void test_back_loose_windows()
{
    UiState state = {};
    UiBackFacts loose = {};
    loose.loose_window = true;
    check(ui_back(&state, &loose) == UiBack::close_loose_window, "back: PAIR over the bar alone closes");
    ui_push_window(&state, UiWindow::settings);
    check(ui_back(&state, &loose) == UiBack::close_loose_window, "back: PAIR over SETTINGS closes first");
    ui_game_started(&state);
    check(ui_back(&state, &loose) == UiBack::close_loose_window, "back: PAIR over the game (a request) closes");
    check(ui_back_button(&state, &loose) == UiBack::close_loose_window, "back button: PAIR over the game closes, no QUICK MENU");
    UiBackFacts preview = loose;
    preview.preview = true;
    check(ui_back(&state, &preview) == UiBack::close_preview, "back: the debug preview is over PAIR");
    ui_grab_begin(&state, UiGrab::capture);
    check(ui_back(&state, &preview) == UiBack::cancel_grab, "back: a grab before anything closes");
}

// The phone's ☰ over HOME: a menu's items, then the sidebar (c4).
static void test_back_phone_menu()
{
    UiState state = {};
    UiBackFacts menu = {};
    menu.phone_menu = true;
    UiBackFacts submenu = menu;
    submenu.phone_submenu = true;
    check(ui_back(&state, &submenu) == UiBack::close_phone_submenu, "back: ☰'s items back to the menus");
    check(ui_back(&state, &menu) == UiBack::close_phone_menu, "back: then ☰ closes");
    check(ui_back_button(&state, &menu) == UiBack::close_phone_menu, "back button: ☰ closes, no background");
    ui_push_window(&state, UiWindow::settings);
    check(ui_back(&state, &menu) == UiBack::close_window, "back: a window over ☰ closes first");
}

// Android's back button (c5): in the game QUICK MENU, back again closes it;
// a window closes; at the root the background.
static void test_back_button()
{
    UiState state = {};
    UiBackFacts none = {};
    UiBackFacts popup = {};
    popup.popup = true;
    check(ui_back_button(&state, &none) == UiBack::to_background, "back button: HOME with nothing open: background");
    check(ui_back_button(&state, &popup) == UiBack::close_popup, "back button: an open list closes first");
    ui_push_window(&state, UiWindow::load_game);
    check(ui_back_button(&state, &none) == UiBack::close_window, "back button: LOAD GAME closes");
    ui_remove_window(&state, UiWindow::load_game);
    ui_game_started(&state);
    check(ui_back_button(&state, &none) == UiBack::open_quick_menu, "back button: in the game, QUICK MENU");
    ui_enter_widget(&state, UiWidget::quick_menu);
    check(ui_back_button(&state, &none) == UiBack::close_widget, "back button: again, QUICK MENU closes");
    ui_enter_widget(&state, UiWidget::ports);
    check(ui_back_button(&state, &none) == UiBack::close_widget, "back button: DEVICES closes");
    ui_enter_main_menu(&state);
    check(ui_back_button(&state, &none) == UiBack::to_game, "back button: the menu alone over a game: the game");
    ui_push_window(&state, UiWindow::core_config);
    ui_grab_begin(&state, UiGrab::capture);
    check(ui_back_button(&state, &popup) == UiBack::cancel_grab, "back button: a grab first");
    ui_grab_end(&state);
    ui_remove_window(&state, UiWindow::core_config);   // (app_ui closes it: its core is gone)
    ui_game_stopped(&state);
    check(ui_back_button(&state, &none) == UiBack::to_background, "back button: the game closed, nothing open: background");
}

static void test_grabs()
{
    UiState state = {};
    ui_game_started(&state);
    ui_push_window(&state, UiWindow::settings);
    ui_push_window(&state, UiWindow::input);
    ui_grab_begin(&state, UiGrab::capture);
    check(state.grab_window == UiWindow::input && !ui_grab_orphaned(&state), "grab: owned by INPUT");
    ui_push_window(&state, UiWindow::map_controller);
    check(!ui_grab_orphaned(&state), "grab: another window on top keeps it");
    ui_remove_window(&state, UiWindow::input);
    check(ui_grab_orphaned(&state), "grab: INPUT closed (its X): orphaned");
    ui_grab_end(&state);
    check(!ui_grab_orphaned(&state) && state.grab == UiGrab::none, "grab: ended");

    ui_push_window(&state, UiWindow::core_config);
    ui_grab_begin(&state, UiGrab::macro);
    check(state.grab_mode == UiMode::main_menu && state.grab_window == UiWindow::core_config,
          "grab: the macro recorder is CORE CONFIGURATION's");
    ui_remove_window(&state, UiWindow::core_config);
    check(ui_grab_orphaned(&state), "grab: CORE CONFIGURATION closed: orphaned");
    ui_grab_end(&state);
    uint32_t changes = state.changes;
    ui_push_window(&state, UiWindow::core_config);
    ui_grab_begin(&state, UiGrab::macro);
    ui_enter_game(&state);
    check(state.grab == UiGrab::none && state.changes == changes + 1, "grab: a mode change ends it");
    ui_push_window(&state, UiWindow::core_config);
    ui_grab_begin(&state, UiGrab::macro);
    state.mode = UiMode::game;   // (as if something changed the mode behind its back)
    check(ui_grab_orphaned(&state), "grab: its mode gone: orphaned");
}

static void test_derive()
{
    UiState state = {};
    UiFacts facts = {};
    facts.pause_in_menu = true;
    UiDerived d = ui_derive(&state, &facts);
    check(d.interface_layer && d.keyboard_hotkeys_free && !d.overlay_active && d.pause == 0,
          "derive: nothing runs: interface, free keyboard hotkeys, no overlay, no pause");

    ui_game_started(&state);
    d = ui_derive(&state, &facts);
    check(!d.interface_layer && !d.keyboard_hotkeys_free && d.overlay_active && d.pause == 0 && !d.frame_delay_interrupt,
          "derive: GAME: the game's input, overlay on, runs");

    ui_enter_widget(&state, UiWidget::quick_menu);
    d = ui_derive(&state, &facts);
    check(d.interface_layer && !d.keyboard_hotkeys_free && !d.overlay_active, "derive: QUICK MENU: interface, hotkeys need Shift");
    check(d.pause == ui_pause_bit(UiPause::menu) && d.frame_delay_interrupt, "derive: QUICK MENU pauses with PAUSE IN MENU");
    facts.pause_in_menu = false;
    d = ui_derive(&state, &facts);
    check(d.pause == 0 && d.frame_delay_interrupt, "derive: without PAUSE IN MENU it runs, no frame delay measuring");
    facts.pause_in_menu = true;

    ui_enter_widget(&state, UiWidget::text_input);
    d = ui_derive(&state, &facts);
    check(d.interface_layer && d.pause == 0, "derive: the text box takes input and doesn't pause");
    ui_enter_widget(&state, UiWidget::shader_check);
    check(ui_derive(&state, &facts).pause == 0, "derive: KEEP / REVERT doesn't pause");
    ui_enter_widget(&state, UiWidget::dvr);
    check(ui_derive(&state, &facts).pause == 0, "derive: the DVR doesn't pause");
    ui_enter_widget(&state, UiWidget::ports);
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::menu), "derive: DEVICES pauses with PAUSE IN MENU");
    facts.headless = true;
    check(ui_derive(&state, &facts).pause == 0, "derive: headless: no MENU cause");
    facts.headless = false;

    ui_enter_main_menu(&state);
    d = ui_derive(&state, &facts);
    check(d.keyboard_hotkeys_free && d.pause == ui_pause_bit(UiPause::menu), "derive: MAIN MENU: free keyboard hotkeys, MENU");

    ui_enter_game(&state);
    facts.focused = false;
    facts.pause_on_focus_loss = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::focus), "derive: FOCUS");
    facts.streaming = true;
    check(ui_derive(&state, &facts).pause == 0, "derive: no FOCUS while a device streams");
    facts.streaming = false;
    facts.focused = true;

    facts.pause_on_disconnect = true;
    facts.played_with_gamepad = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::controllers), "derive: CONTROLLERS");
    facts.gamepad_on_port = true;
    check(ui_derive(&state, &facts).pause == 0, "derive: CONTROLLERS lifts when a pad is back on a port");
    facts.gamepad_on_port = false;
    facts.played_with_gamepad = false;
    check(ui_derive(&state, &facts).pause == 0, "derive: CONTROLLERS lifts when the keyboard plays");

    state.user_paused = true;
    facts.background = true;
    d = ui_derive(&state, &facts);
    check(d.pause == (ui_pause_bit(UiPause::user) | ui_pause_bit(UiPause::background)) && d.frame_delay_interrupt,
          "derive: causes add up (USER + BACKGROUND)");
    ui_game_stopped(&state);
    check(!state.user_paused && ui_derive(&state, &facts).pause == 0, "derive: nothing runs: no pause, USER forgotten");
}

// Leaving QUICK MENU for the game lifts the player's pause, however it closes
// (every way ends in ui_enter_game); other windows don't.
static void test_quick_menu_resumes()
{
    UiState state = {};
    UiFacts facts = {};
    facts.pause_in_menu = true;
    ui_game_started(&state);
    state.user_paused = true;
    ui_enter_widget(&state, UiWidget::quick_menu);
    check(state.user_paused && ui_derive(&state, &facts).pause == (ui_pause_bit(UiPause::menu) | ui_pause_bit(UiPause::user)),
          "quick menu: paused by the player, opening keeps it");
    ui_enter_game(&state);
    check(!state.user_paused && state.user_pause_lifted && ui_derive(&state, &facts).pause == 0,
          "quick menu: leaving resumes, the player's pause too, and says so");

    state.user_pause_lifted = false;
    ui_enter_widget(&state, UiWidget::quick_menu);
    ui_enter_game(&state);
    check(!state.user_pause_lifted, "quick menu: nothing lifted without a pause");

    ui_enter_widget(&state, UiWidget::quick_menu);
    state.user_paused = true;   // the PAUSE hotkey with it up
    UiBackFacts back = {};
    check(ui_back(&state, &back) == UiBack::close_widget, "quick menu: BACK closes it");
    ui_enter_game(&state);
    check(!state.user_paused, "quick menu: paused with it up, BACK resumes");

    // Another window opened from it isn't leaving to the game: the pause stays.
    state.user_paused = true;
    ui_enter_widget(&state, UiWidget::quick_menu);
    ui_push_window(&state, UiWindow::core_config);
    check(state.user_paused, "quick menu: CORE CONFIGURATION opened from it keeps the pause");
    ui_enter_game(&state);
    check(state.user_paused, "main menu: leaving it keeps the player's pause");
    ui_enter_widget(&state, UiWidget::ports);
    ui_enter_game(&state);
    check(state.user_paused, "another widget: keeps the player's pause");

    // Other causes aren't the menu's to lift.
    ui_enter_widget(&state, UiWidget::quick_menu);
    ui_enter_game(&state);
    facts.background = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::background), "quick menu: other causes stay");
}

// REMOTE PLAY TOGETHER from QUICK MENU (LINK AND SETTINGS): as from MAIN MENU.
static void test_loose_window_from_quick_menu()
{
    UiFacts facts = {};
    facts.pause_in_menu = true;
    UiState from_bar = {};
    ui_game_started(&from_bar);
    ui_enter_main_menu(&from_bar);
    ui_open_loose_window(&from_bar);

    UiState state = {};
    ui_game_started(&state);
    ui_enter_widget(&state, UiWidget::quick_menu);
    check(ui_open_loose_window(&state), "loose window: opening it from QUICK MENU changes the mode");
    check(state.mode == UiMode::main_menu && state.widget == UiWidget::none, "loose window: QUICK MENU is closed");
    check(state.mode == from_bar.mode && state.widget == from_bar.widget, "loose window: the same as from MAIN MENU");
    UiDerived derived = ui_derive(&state, &facts);
    check(derived.pause == ui_pause_bit(UiPause::menu) && derived.interface_layer,
          "loose window: the game is paused and the window has the input");
    UiBackFacts back = {};
    back.loose_window = true;
    check(ui_back(&state, &back) == UiBack::close_loose_window, "loose window: BACK closes it");
    back.loose_window = false;
    check(ui_back(&state, &back) == UiBack::to_game, "loose window: closed, MAIN MENU is there and BACK goes to the game");
    ui_enter_game(&state);
    check(ui_derive(&state, &facts).pause == 0, "loose window: and the game runs");

    state.user_paused = true;
    ui_enter_widget(&state, UiWidget::quick_menu);
    ui_open_loose_window(&state);
    check(state.user_paused, "loose window: the player's own pause stays");
}

// Android's BACK on a gamepad: the system's back with a menu up, the button in the game.
static void test_gamepad_back()
{
    UiState state = {};
    check(ui_takes_gamepad_back(&state, false), "gamepad back: at the main menu it's the system's");
    ui_game_started(&state);
    check(!ui_takes_gamepad_back(&state, false), "gamepad back: in the game it's the button");
    check(ui_takes_gamepad_back(&state, true), "gamepad back: PAIR or REMOTE PLAY over the game: the system's");
    ui_enter_widget(&state, UiWidget::quick_menu);
    check(ui_takes_gamepad_back(&state, false), "gamepad back: QUICK MENU: the system's");
    ui_push_window(&state, UiWindow::input);
    check(ui_takes_gamepad_back(&state, false), "gamepad back: a window: the system's");
    ui_grab_begin(&state, UiGrab::capture);
    check(!ui_takes_gamepad_back(&state, false), "gamepad back: while a control is bound it's the button");
}

// MEASURE AGAIN: the game runs over the menu that asked for it, whatever
// else would pause it, and nothing takes input; the menu is there after it.
static void test_measuring()
{
    UiState state = {};
    ui_game_started(&state);
    ui_push_window(&state, UiWindow::settings);
    state.user_paused = true;
    UiFacts facts = {};
    facts.pause_in_menu = true;
    facts.pause_on_focus_loss = true;
    facts.focused = false;
    check(ui_derive(&state, &facts).pause != 0, "measuring: paused in the menu before it");
    facts.measuring = true;
    UiDerived derived = ui_derive(&state, &facts);
    check(derived.pause == 0, "measuring: the game runs (menu, focus and the player's pause don't count)");
    check(derived.interface_layer && !derived.overlay_active && !derived.keyboard_hotkeys_free,
          "measuring: no input for the core, the touch pad or the menu's free hotkeys");
    check(ui_top_window(&state) == UiWindow::settings, "measuring: the window stays up underneath");
    facts.background = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::background), "measuring: the background still pauses");
    facts.background = false;
    facts.measuring = false;
    check(ui_derive(&state, &facts).pause != 0 && state.user_paused, "measuring: over, paused as before");
}

int main()
{
    test_gamepad_back();
    test_measuring();
    test_loose_window_from_quick_menu();
    test_quick_menu_resumes();
    test_transitions();
    test_back();
    test_back_loose_windows();
    test_back_phone_menu();
    test_back_button();
    test_grabs();
    test_derive();
    if (g_failures == 0)
    {
        std::printf("ui_mode: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

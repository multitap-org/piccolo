// Checks what is open (src/ui/ui_mode.h) with no window: one stack, what back
// does, grabs and their owners, and what is derived from it (input layer,
// hotkeys, overlay, pause causes).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include "ui_mode.h"
#include "test_check.h"

// Is the stack exactly these, bottom first (none ends it)?
static bool stack_is(const UiState* state, UiLayer a, UiLayer b, UiLayer c)
{
    UiLayer want[3] = {a, b, c};
    uint32_t count = 0;
    while (count < 3 && want[count] != UiLayer::none)
    {
        if (count >= state->count || state->stack[count] != want[count])
        {
            return false;
        }
        count++;
    }
    return state->count == count;
}

// The rule: what opens goes on top, closing only closes it.
static void test_stack()
{
    UiState state = {};
    check(stack_is(&state, UiLayer::main_menu, UiLayer::none, UiLayer::none), "start: MAIN MENU (nothing runs)");
    check(!ui_to_game(&state) && ui_top(&state) == UiLayer::main_menu, "no game: the game refused");
    check(!ui_open(&state, UiLayer::quick_menu) && !ui_open(&state, UiLayer::ports), "no game: what needs one refused");
    ui_close(&state, UiLayer::main_menu);
    check(ui_top(&state) == UiLayer::main_menu, "no game: MAIN MENU stays");
    ui_open(&state, UiLayer::load_game);
    uint32_t changes = state.changes;
    ui_game_started(&state);
    check(state.count == 0 && state.changes == changes + 1, "a game starts: everything closed, the input changed hands");

    // Every pair: closing the one on top brings back the one under it.
    for (uint32_t u = 1; u < UI_LAYER_MAX; u++)
    {
        for (uint32_t o = 1; o < UI_LAYER_MAX; o++)
        {
            UiLayer under = static_cast<UiLayer>(u);
            UiLayer over = static_cast<UiLayer>(o);
            if (under == over)
            {
                continue;
            }
            ui_to_game(&state);
            ui_open(&state, under);
            ui_open(&state, over);
            check(stack_is(&state, under, over, UiLayer::none), "what opens goes on top of what was there");
            ui_close(&state, over);
            bool back = over == UiLayer::dvr ? state.count == 0 : stack_is(&state, under, UiLayer::none, UiLayer::none);
            check(back, "closing only closes it: what was under is back (the DVR: the game)");
        }
    }

    ui_to_game(&state);
    ui_open(&state, UiLayer::quick_menu);
    ui_open(&state, UiLayer::netplay);
    ui_open(&state, UiLayer::quick_menu);
    check(stack_is(&state, UiLayer::netplay, UiLayer::quick_menu, UiLayer::none), "already open: it moves to the top");
    ui_close(&state, UiLayer::netplay);
    check(stack_is(&state, UiLayer::quick_menu, UiLayer::none, UiLayer::none), "one under the top closes alone");
    ui_open(&state, UiLayer::dvr);
    ui_open(&state, UiLayer::pair);
    ui_close(&state, UiLayer::dvr);
    check(stack_is(&state, UiLayer::quick_menu, UiLayer::pair, UiLayer::none), "the DVR closing under something: only it");

    ui_open(&state, UiLayer::ports);
    ui_game_stopped(&state);
    check(stack_is(&state, UiLayer::main_menu, UiLayer::pair, UiLayer::none),
          "the game stops: what needs it closes, MAIN MENU at the bottom");
}

static void test_context()
{
    UiState state = {};
    ui_open(&state, UiLayer::settings);
    check(state.changes == 0 && ui_menu_shown(&state), "a window over MAIN MENU: the same hands, the menu shows");
    ui_game_started(&state);
    check(ui_context(&state) == UiLayer::none && !ui_menu_shown(&state), "the game has the input");
    ui_open(&state, UiLayer::image_settings);
    check(ui_context(&state) == UiLayer::main_menu && !ui_menu_shown(&state), "a window over the game: no menu");
    ui_open(&state, UiLayer::quick_menu);
    uint32_t changes = state.changes;
    ui_open(&state, UiLayer::netplay);
    check(state.changes == changes + 1, "NETPLAY over QUICK MENU takes the input");
    ui_open(&state, UiLayer::main_menu);
    check(ui_menu_shown(&state), "MAIN MENU over QUICK MENU shows");
    ui_open(&state, UiLayer::quick_menu);
    check(!ui_menu_shown(&state), "QUICK MENU over MAIN MENU: it doesn't");
}

static void test_back()
{
    UiState state = {};
    check(ui_back(&state, false, false) == UiBack::top, "back: MAIN MENU's");
    ui_game_started(&state);
    check(ui_back(&state, false, false) == UiBack::none, "back: in the game it's the game's");
    check(ui_back(&state, false, true) == UiBack::open_quick_menu, "back button: in the game, QUICK MENU");
    check(ui_back(&state, true, true) == UiBack::close_list, "back button: the touch pad's burger menu closes first");
    for (uint32_t l = 1; l < UI_LAYER_MAX; l++)
    {
        ui_to_game(&state);
        ui_open(&state, static_cast<UiLayer>(l));
        check(ui_back(&state, false, false) == UiBack::top && ui_back(&state, false, true) == UiBack::top,
              "back: whatever is open, it's the top's");
        check(ui_back(&state, true, false) == UiBack::close_list, "back: an open list closes first");
    }
    ui_grab_begin(&state, UiGrab::capture);
    check(ui_back(&state, true, true) == UiBack::cancel_grab, "back: a grab is cancelled before anything");
}

static void test_grabs()
{
    UiState state = {};
    ui_game_started(&state);
    ui_open(&state, UiLayer::settings);
    ui_open(&state, UiLayer::input);
    ui_grab_begin(&state, UiGrab::capture);
    check(state.grab_layer == UiLayer::input && !ui_grab_orphaned(&state), "grab: owned by INPUT");
    ui_open(&state, UiLayer::map_controller);
    check(!ui_grab_orphaned(&state), "grab: another window on top keeps it");
    ui_close(&state, UiLayer::input);
    check(ui_grab_orphaned(&state), "grab: INPUT closed (its X): orphaned");
    ui_grab_end(&state);
    check(!ui_grab_orphaned(&state) && state.grab == UiGrab::none, "grab: ended");
    uint32_t changes = state.changes;
    ui_open(&state, UiLayer::image_settings);
    ui_grab_begin(&state, UiGrab::macro);
    ui_to_game(&state);
    check(state.grab == UiGrab::none && state.changes == changes + 1, "grab: the input changing hands ends it");
    ui_grab_begin(&state, UiGrab::mapping);
    state.stack[0] = UiLayer::settings;   // (as if something opened behind its back)
    state.count = 1;
    check(ui_grab_orphaned(&state), "grab: the game's, with a window over it: orphaned");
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

    ui_open(&state, UiLayer::quick_menu);
    d = ui_derive(&state, &facts);
    check(d.interface_layer && !d.keyboard_hotkeys_free && !d.overlay_active, "derive: QUICK MENU: interface, hotkeys need Shift");
    check(d.pause == ui_pause_bit(UiPause::menu) && d.frame_delay_interrupt, "derive: QUICK MENU pauses with PAUSE IN MENU");
    facts.pause_in_menu = false;
    d = ui_derive(&state, &facts);
    check(d.pause == 0 && d.frame_delay_interrupt, "derive: without PAUSE IN MENU it runs, no frame delay measuring");
    facts.pause_in_menu = true;

    ui_open(&state, UiLayer::text_input);
    d = ui_derive(&state, &facts);
    check(d.interface_layer && d.pause == 0, "derive: the text box takes input and doesn't pause");
    ui_open(&state, UiLayer::shader_check);
    check(ui_derive(&state, &facts).pause == 0, "derive: KEEP / REVERT doesn't pause");
    ui_open(&state, UiLayer::dvr);
    check(ui_derive(&state, &facts).pause == 0, "derive: the DVR doesn't pause");
    ui_open(&state, UiLayer::ports);
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::menu), "derive: DEVICES pauses with PAUSE IN MENU");
    check(ui_derive(&state, &facts).keyboard_hotkeys_free, "derive: PORT MANAGER, a sheet: its hotkey needs no Shift");
    ui_open(&state, UiLayer::slots);
    check(ui_derive(&state, &facts).keyboard_hotkeys_free && ui_derive(&state, &facts).interface_layer,
          "derive: SAVE SLOTS: F2 / F4 work, the game gets no input");
    ui_close(&state, UiLayer::slots);
    ui_open(&state, UiLayer::save_file);
    check(ui_derive(&state, &facts).interface_layer && ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::menu),
          "derive: SAVE FILE: the game gets no input and waits");
    ui_close(&state, UiLayer::save_file);
    facts.pause_in_menu = false;
    ui_open(&state, UiLayer::tour);
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::menu) && ui_derive(&state, &facts).interface_layer,
          "derive: the tour: the game waits, also without PAUSE IN MENU");
    ui_close(&state, UiLayer::tour);
    facts.pause_in_menu = true;
    facts.headless = true;
    check(ui_derive(&state, &facts).pause == 0, "derive: headless: no MENU cause");
    facts.headless = false;

    ui_open(&state, UiLayer::main_menu);
    d = ui_derive(&state, &facts);
    check(d.keyboard_hotkeys_free && d.pause == ui_pause_bit(UiPause::menu), "derive: MAIN MENU: free keyboard hotkeys, MENU");

    ui_to_game(&state);
    facts.focused = false;
    facts.pause_on_focus_loss = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::focus), "derive: FOCUS");
    facts.played_away = true;
    check(ui_derive(&state, &facts).pause == 0, "derive: no FOCUS while a device streams");
    facts.played_away = false;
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
    facts.headless = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::user), "derive: headless: no BACKGROUND cause, the player's stays");
    facts.headless = false;
    facts.played_away = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::user), "derive: behind, somebody plays elsewhere: only the player's pause");
    state.user_paused = false;
    facts.pause_on_focus_loss = true;
    facts.focused = false;
    facts.played_with_gamepad = true;
    ui_open(&state, UiLayer::main_menu);
    check(ui_derive(&state, &facts).pause == 0, "derive: behind, somebody plays elsewhere: a menu left open or a pad asleep don't pause");
    facts.background = false;
    check(ui_derive(&state, &facts).pause == (ui_pause_bit(UiPause::menu) | ui_pause_bit(UiPause::controllers)),
          "derive: on the screen they do, whoever plays");
    facts.background = true;
    facts.played_away = false;
    ui_to_game(&state);
    check((ui_derive(&state, &facts).pause & ui_pause_bit(UiPause::background)) != 0, "derive: behind, the last one left: BACKGROUND");
    facts.pause_on_focus_loss = false;
    facts.focused = true;
    facts.played_with_gamepad = false;
    state.user_paused = true;
    ui_game_stopped(&state);
    check(!state.user_paused && ui_derive(&state, &facts).pause == 0, "derive: nothing runs: no pause, USER forgotten");
}

// Leaving QUICK MENU for the game lifts the player's pause, however it closes
// ; other windows don't.
static void test_quick_menu_resumes()
{
    UiState state = {};
    UiFacts facts = {};
    facts.pause_in_menu = true;
    ui_game_started(&state);
    state.user_paused = true;
    ui_open(&state, UiLayer::quick_menu);
    check(state.user_paused && ui_derive(&state, &facts).pause == (ui_pause_bit(UiPause::menu) | ui_pause_bit(UiPause::user)),
          "quick menu: paused by the player, opening keeps it");
    ui_to_game(&state);
    check(!state.user_paused && state.user_pause_lifted && ui_derive(&state, &facts).pause == 0,
          "quick menu: leaving resumes, the player's pause too, and says so");

    state.user_pause_lifted = false;
    ui_open(&state, UiLayer::quick_menu);
    ui_to_game(&state);
    check(!state.user_pause_lifted, "quick menu: nothing lifted without a pause");

    ui_open(&state, UiLayer::quick_menu);
    state.user_paused = true;   // the PAUSE hotkey with it up
    ui_close(&state, UiLayer::quick_menu);
    check(!state.user_paused, "quick menu: paused with it up, BACK resumes");

    // Something opened from it isn't leaving it: the pause stays until it closes.
    state.user_paused = true;
    ui_open(&state, UiLayer::quick_menu);
    ui_open(&state, UiLayer::image_settings);
    ui_close(&state, UiLayer::image_settings);
    check(state.user_paused && ui_top(&state) == UiLayer::quick_menu, "quick menu: back from PICTURE SETTINGS, still paused");
    ui_open(&state, UiLayer::main_menu);
    ui_close(&state, UiLayer::quick_menu);
    check(state.user_paused, "quick menu: closing under MAIN MENU isn't leaving to the game");
    ui_to_game(&state);
    check(state.user_paused, "main menu: leaving it keeps the player's pause");
    ui_open(&state, UiLayer::ports);
    ui_close(&state, UiLayer::ports);
    check(state.user_paused, "DEVICES: keeps the player's pause");
    state.user_paused = false;

    // Other causes aren't the menu's to lift.
    ui_open(&state, UiLayer::quick_menu);
    ui_to_game(&state);
    facts.background = true;
    check(ui_derive(&state, &facts).pause == ui_pause_bit(UiPause::background), "quick menu: other causes stay");
}

// NETPLAY from QUICK MENU: over it, and back to it.
static void test_window_from_quick_menu()
{
    UiFacts facts = {};
    facts.pause_in_menu = true;
    UiState state = {};
    ui_game_started(&state);
    ui_open(&state, UiLayer::quick_menu);
    ui_open(&state, UiLayer::netplay);
    UiDerived derived = ui_derive(&state, &facts);
    check(derived.pause == ui_pause_bit(UiPause::menu) && derived.interface_layer, "from quick menu: paused, the window has the input");
    ui_close(&state, UiLayer::netplay);
    derived = ui_derive(&state, &facts);
    check(ui_top(&state) == UiLayer::quick_menu && derived.pause == ui_pause_bit(UiPause::menu) && derived.interface_layer,
          "from quick menu: closed, QUICK MENU has the input, paused");
    ui_close(&state, UiLayer::quick_menu);
    check(ui_derive(&state, &facts).pause == 0, "from quick menu: and then the game runs");
}

// Android's BACK on a gamepad: the system's back with anything open, the button in the game.
static void test_gamepad_back()
{
    UiState state = {};
    check(ui_takes_gamepad_back(&state), "gamepad back: at the main menu it's the system's");
    ui_game_started(&state);
    check(!ui_takes_gamepad_back(&state), "gamepad back: in the game it's the button");
    ui_open(&state, UiLayer::pair);
    check(ui_takes_gamepad_back(&state), "gamepad back: PAIR over the game: the system's");
    ui_grab_begin(&state, UiGrab::capture);
    check(!ui_takes_gamepad_back(&state), "gamepad back: while a control is bound it's the button");
}

// MEASURE AGAIN: the game runs over the menu that asked for it, whatever
// else would pause it, and nothing takes input; the menu is there after it.
static void test_measuring()
{
    UiState state = {};
    ui_game_started(&state);
    ui_open(&state, UiLayer::settings);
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
    check(ui_top(&state) == UiLayer::settings, "measuring: the window stays up underneath");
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
    test_window_from_quick_menu();
    test_quick_menu_resumes();
    test_stack();
    test_context();
    test_back();
    test_grabs();
    test_derive();
    return test_result("ui_mode");
}

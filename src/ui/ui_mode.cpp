#include "ui_mode.h"

bool ui_layer_needs_game(UiLayer layer)
{
    return layer == UiLayer::quick_menu || layer == UiLayer::ports || layer == UiLayer::text_input ||
           layer == UiLayer::shader_check || layer == UiLayer::dvr || layer == UiLayer::remapper ||
           layer == UiLayer::link_cable || layer == UiLayer::screen_manager || layer == UiLayer::slots ||
           layer == UiLayer::save_file;
}

bool ui_is_open(const UiState* state, UiLayer layer)
{
    for (uint32_t i = 0; i < state->count; i++)
    {
        if (state->stack[i] == layer)
        {
            return true;
        }
    }
    return false;
}

UiLayer ui_top(const UiState* state)
{
    return state->count > 0 ? state->stack[state->count - 1] : UiLayer::none;
}

UiLayer ui_context(const UiState* state)
{
    UiLayer top = ui_top(state);
    return top == UiLayer::none || ui_layer_needs_game(top) ? top : UiLayer::main_menu;
}

bool ui_menu_shown(const UiState* state)
{
    for (uint32_t i = state->count; i > 0; i--)
    {
        if (state->stack[i - 1] == UiLayer::main_menu)
        {
            return true;
        }
        if (ui_layer_needs_game(state->stack[i - 1]))
        {
            return false;
        }
    }
    return false;
}

// --- Changing the stack -----------------------------------------------------

static void push(UiState* state, UiLayer layer)
{
    state->stack[state->count] = layer;   // (each is there once at most: it fits)
    state->count++;
}

static void remove_layer(UiState* state, UiLayer layer)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < state->count; i++)
    {
        if (state->stack[i] != layer)
        {
            state->stack[kept] = state->stack[i];
            kept++;
        }
    }
    state->count = kept;
}

// After every change. `before`: who had the input.
static void follow_context(UiState* state, UiLayer before)
{
    if (ui_context(state) == before)
    {
        return;
    }
    ui_grab_end(state);   // (its owner lost the input)
    state->changes++;
}

static void lift_user_pause(UiState* state)
{
    if (state->user_paused)
    {
        state->user_paused = false;
        state->user_pause_lifted = true;
    }
}

void ui_game_started(UiState* state)
{
    UiLayer before = ui_context(state);
    state->game_running = true;
    state->user_paused = false;
    state->count = 0;   // straight into the game
    follow_context(state, before);
}

void ui_game_stopped(UiState* state)
{
    if (!state->game_running)
    {
        return;
    }
    UiLayer before = ui_context(state);
    state->game_running = false;
    state->user_paused = false;
    bool menu_open = ui_is_open(state, UiLayer::main_menu);
    UiState old = *state;
    state->count = 0;
    if (!menu_open)
    {
        push(state, UiLayer::main_menu);
    }
    for (uint32_t i = 0; i < old.count; i++)
    {
        if (!ui_layer_needs_game(old.stack[i]))
        {
            push(state, old.stack[i]);
        }
    }
    follow_context(state, before);
}

bool ui_open(UiState* state, UiLayer layer)
{
    if (layer == UiLayer::none || layer == UiLayer::count || (ui_layer_needs_game(layer) && !state->game_running))
    {
        return false;
    }
    UiLayer before = ui_context(state);
    remove_layer(state, layer);   // already open: to the top
    push(state, layer);
    follow_context(state, before);
    return true;
}

void ui_close(UiState* state, UiLayer layer)
{
    if (!ui_is_open(state, layer) || (layer == UiLayer::main_menu && !state->game_running))
    {
        return;
    }
    if (layer == UiLayer::dvr && ui_top(state) == UiLayer::dvr)
    {
        ui_to_game(state);
        return;
    }
    UiLayer before = ui_context(state);
    remove_layer(state, layer);
    if (layer == UiLayer::quick_menu && state->count == 0)
    {
        lift_user_pause(state);
    }
    follow_context(state, before);
}

void ui_close_to_under(UiState* state, UiLayer layer)
{
    if (!ui_is_open(state, layer))
    {
        return;
    }
    UiLayer before = ui_context(state);
    remove_layer(state, layer);
    follow_context(state, before);
}

bool ui_to_game(UiState* state)
{
    if (!state->game_running)
    {
        return false;
    }
    UiLayer before = ui_context(state);
    if (ui_is_open(state, UiLayer::quick_menu))
    {
        lift_user_pause(state);
    }
    state->count = 0;
    follow_context(state, before);
    return before != UiLayer::none;
}

// --- Grabs and back ---------------------------------------------------------

void ui_grab_begin(UiState* state, UiGrab grab)
{
    state->grab = grab;
    state->grab_layer = ui_top(state);
}

void ui_grab_end(UiState* state)
{
    state->grab = UiGrab::none;
    state->grab_layer = UiLayer::none;
}

bool ui_grab_orphaned(const UiState* state)
{
    if (state->grab == UiGrab::none)
    {
        return false;
    }
    return state->grab_layer == UiLayer::none ? state->count > 0 : !ui_is_open(state, state->grab_layer);
}

UiBack ui_back(const UiState* state, bool list_open, bool back_button)
{
    if (state->grab != UiGrab::none)
    {
        return UiBack::cancel_grab;
    }
    if (list_open)
    {
        return UiBack::close_list;
    }
    if (state->count > 0)
    {
        return UiBack::top;
    }
    return back_button ? UiBack::open_quick_menu : UiBack::none;
}

bool ui_takes_gamepad_back(const UiState* state)
{
    return state->grab == UiGrab::none && state->count > 0;
}

// --- What follows from it ---------------------------------------------------

uint32_t ui_pause_bit(UiPause cause)
{
    return 1u << static_cast<uint32_t>(cause);
}

// The windows that need the game running: the core waits for its text box,
// KEEP / REVERT measures the frame time, the DVR has its own logic.
static bool keeps_game_running(UiLayer layer)
{
    return layer == UiLayer::text_input || layer == UiLayer::shader_check || layer == UiLayer::dvr;
}

// PORT MANAGER, SCREEN MANAGER and SAVE SLOTS, sheets over the game: the
// keyboard's hotkeys work there without Shift, their own closes them, and
// SAVE STATE and LOAD STATE act on the slot picked (Andrés, 2026-12-25).
static bool is_sheet(UiLayer layer)
{
    return layer == UiLayer::ports || layer == UiLayer::screen_manager || layer == UiLayer::slots;
}

UiDerived ui_derive(const UiState* state, const UiFacts* facts)
{
    UiDerived derived = {};
    UiLayer context = ui_context(state);
    bool in_game = context == UiLayer::none;
    derived.interface_layer = !in_game;   // any window that isn't a HUD stops the core's input
    derived.keyboard_hotkeys_free = context == UiLayer::main_menu || is_sheet(context);
    derived.overlay_active = in_game;

    if (state->game_running)
    {
        // Behind Android's other apps with somebody playing elsewhere, the game goes on
        // for them as in HEADLESS MODE (Andrés, 2027-01-01: "que siga"): what was left
        // open here doesn't stop it, nor a controller here that went to sleep.
        bool for_others = facts->background && facts->played_away;
        bool waits = facts->pause_in_menu || ui_top(state) == UiLayer::tour;
        bool menu = !in_game && waits && !facts->headless && !for_others && !keeps_game_running(context);
        if (menu)
        {
            derived.pause |= ui_pause_bit(UiPause::menu);
        }
        if (!facts->focused && facts->pause_on_focus_loss && !facts->played_away)
        {
            derived.pause |= ui_pause_bit(UiPause::focus);
        }
        if (facts->pause_on_disconnect && facts->played_with_gamepad && !facts->gamepad_on_port && !for_others)
        {
            derived.pause |= ui_pause_bit(UiPause::controllers);
        }
        if (state->user_paused)
        {
            derived.pause |= ui_pause_bit(UiPause::user);
        }
        if (facts->background && !facts->headless && !for_others)
        {
            derived.pause |= ui_pause_bit(UiPause::background);
        }
        if (facts->pairing_request)
        {
            derived.pause |= ui_pause_bit(UiPause::pairing);
        }
    }
    if (facts->measuring)
    {
        // The game runs over the menu that asked for it and nobody plays it:
        // only the app being in the background pauses it.
        derived.interface_layer = true;
        derived.keyboard_hotkeys_free = false;
        derived.overlay_active = false;
        derived.pause &= ui_pause_bit(UiPause::background);
    }
    derived.frame_delay_interrupt = !in_game || derived.pause != 0;
    return derived;
}

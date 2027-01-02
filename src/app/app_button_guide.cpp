// The button guide's line, filled from the app (app_button_guide.h).

#include "app_button_guide.h"

#include "app.h"

#include <cstddef>
#include <cstdio>
#include <vector>

#include <SDL3/SDL.h>

#include "button_guide.h"
#include "button_guide_bar.h"
#include "button_names.h"
#include "file_picker.h"
#include "hud_view.h"
#include "input_devices.h"
#include "input_hold.h"
#include "input_window.h"
#include "key_text.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "ports_widget.h"
#include "quick_menu.h"
#include "remap_controls.h"
#include "remap_wizard.h"
#include "remapper.h"
#include "settings.h"
#include "ui_mode.h"
#include "ui_toolkit.h"

#include "app_game.h"
#include "app_net_remote.h"
#include "app_ui_modes.h"
#include "app_headless.h"

// A controller's name for an action, short for the button guide.
void app_input_action_name(const App* app, uint32_t controller, InputAction action, bool keyboard, char* out)
{
    input_window_action_label(&app->input, &app->input_state.input_sdl, &app->files.layouts, controller, action, out,
                              BUTTON_GUIDE_NAME_MAX);
    if (keyboard)
    {
        button_guide_short_key(out, BUTTON_GUIDE_NAME_MAX);
    }
}

// A gamepad that can drive the menus: connected and in GUI (whatever port it plays).
static bool drives_ui(const App* app, int32_t controller)
{
    if (controller < 0 || static_cast<size_t>(controller) >= app->input.controllers.size())
    {
        return false;
    }
    return input_controller_in_gui(&app->input, static_cast<uint32_t>(controller));
}

// A file picker is on top with its FILTER on screen: ALTERNATE focuses it.
bool app_filter_on_top(const App* app)
{
    UiLayer top = ui_top(&app->ui);
    if (top == UiLayer::choose_shader)
    {
        return file_picker_shows_filter(&app->shaders.picker);
    }
    return (top == UiLayer::load_game || top == UiLayer::choose_folder) && file_picker_shows_filter(&app->settings_state.picker);
}

// The first gamepad that can drive the menus, or -1.
static int32_t first_ui_gamepad(const App* app)
{
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        if (drives_ui(app, static_cast<int32_t>(c)))
        {
            return static_cast<int32_t>(c);
        }
    }
    return -1;
}

// The gamepad that drives the menus (the guide's), or -1: another thing drives, or it is gone.
int32_t guide_gamepad(const App* app)
{
    const ButtonGuide* guide = &app->input_state.button_guide;
    bool there = guide->driver == ButtonGuideDriver::gamepad && guide->gamepad >= 0 &&
                 static_cast<size_t>(guide->gamepad) < app->input.controllers.size();
    return there ? guide->gamepad : -1;
}

// A gamepad or the keyboard drives the menus, not a finger or the mouse.
bool button_guide_has_buttons(const ButtonGuide* guide)
{
    return guide->driver == ButtonGuideDriver::gamepad || guide->driver == ButtonGuideDriver::keyboard;
}

// Who drives the menus now (the line at the bottom, and the help bars).
void button_guide_update(App* app, const InputFrame* frame)
{
    ButtonGuide* guide = &app->input_state.button_guide;
    ButtonGuideUse use;
    use.gamepad = frame->ui_gamepad;
    // A gamepad that just joined drives from now: the line names its buttons at once.
    if (use.gamepad < 0 && frame->joined_controller >= 0 && drives_ui(app, frame->joined_controller))
    {
        use.gamepad = frame->joined_controller;
    }
    for (uint32_t a = 0; a < INPUT_ACTION_COUNT; a++)
    {
        use.keyboard = use.keyboard || frame->keyboard_pressed[a];
    }
    use.mouse = ui_toolkit_mouse_used();
    use.gamepad_ok = drives_ui(app, guide->gamepad);
    use.gamepad_there = first_ui_gamepad(app);
    button_guide_follow(guide, &use);
    // A phone too: a tap shows the row's help in the bar, never a tooltip
    // (Andrés, 2026-12-20: the bar in place of tooltips on mobile).
    ui_toolkit_set_help_bar(button_guide_has_buttons(guide) || app->phone_ui);
}

// The keyboard's controller, or -1.
static int32_t keyboard_controller(const App* app)
{
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device != nullptr && device->kind == InputDeviceKind::keyboard)
        {
            return static_cast<int32_t>(c);
        }
    }
    return -1;
}

// A gamepad connected here: not the on-screen pad, nor the network's, nor what only looks like one.
static bool is_physical_gamepad(const App* app, uint32_t controller)
{
    const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[controller].device_id);
    return device != nullptr && device->connected && device->kind == InputDeviceKind::gamepad && !device->game_only &&
           !device->retropad && !input_devices_ignored(device);
}

// The first one connected here, whether it joined or not: its controller, or -1.
static int32_t physical_gamepad(const App* app)
{
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        if (is_physical_gamepad(app, static_cast<uint32_t>(c)))
        {
            return static_cast<int32_t>(c);
        }
    }
    return -1;
}

// A connected gamepad not on a port yet (it gives no input until START joins
// it), or -1: what PRESS START TO PLAY is for.
static int32_t waiting_gamepad(const App* app)
{
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        if (is_physical_gamepad(app, controller) && input_controller_port(&app->input, controller) == INPUT_NO_PORT)
        {
            return static_cast<int32_t>(c);
        }
    }
    return -1;
}

// The line's names for a keyboard's action and a gamepad's; the defaults where a control has none.
static void guide_hint_names(const App* app, bool keyboard, int32_t gamepad, InputAction key_action, const char* key_default,
                             InputAction pad_action, const char* pad_default, ButtonGuideBarState* state)
{
    int32_t keys = keyboard ? keyboard_controller(app) : -1;
    if (keyboard)
    {
        if (keys >= 0)
        {
            app_input_action_name(app, static_cast<uint32_t>(keys), key_action, true, state->play_keyboard);
        }
        if (state->play_keyboard[0] == '\0')
        {
            std::snprintf(state->play_keyboard, sizeof(state->play_keyboard), "%s", key_default);
        }
    }
    if (gamepad >= 0)
    {
        app_input_action_name(app, static_cast<uint32_t>(gamepad), pad_action, false, state->play_gamepad);
        if (state->play_gamepad[0] == '\0')
        {
            std::snprintf(state->play_gamepad, sizeof(state->play_gamepad), "%s", pad_default);
        }
    }
}

// It is on a port and can play by itself there. A mouse only plays what is
// played with one (Andrés, 2026-12-28: "solo funcionaria si el control es de
// tipo mouse, como snes mouse"): anywhere else its click joins it, and the
// card and the line that ask for START stay.
bool app_controller_plays(const App* app, uint32_t controller)
{
    const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[controller].device_id);
    int32_t port = input_controller_port(&app->input, controller);
    if (device == nullptr || !device->connected || port == INPUT_NO_PORT)
    {
        return false;
    }
    const LibretroHost* host = app->session.host;
    uint32_t p = static_cast<uint32_t>(port);
    return device->kind != InputDeviceKind::mouse ||
           (p < LIBRETRO_MAX_PORTS && remap_controls_mouse_plays(&host->input_info, host->port_devices[p], p));
}

// Nobody plays, here or over the network.
static bool nobody_on_a_port(const App* app)
{
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        if (app_controller_plays(app, static_cast<uint32_t>(c)))
        {
            return false;
        }
    }
    return true;
}

// Nobody is on a port by themselves (Andrés, 2026-12-27: "si no hay ningun
// dispositivo en ningun puerto mostramos el press start to play"): the game is
// in front and waits for the first START.
bool app_nobody_plays(const App* app)
{
    return game_has_keyboard(app) && !headless_game_away(app) && nobody_on_a_port(app);
}

// The card goes after this (Andrés, 2026-12-28); the ports' tabs stay up
// until somebody joins.
constexpr uint64_t PRESS_START_MS = 10000;

void app_press_start_add_hud(App* app, HudStack* stack, uint64_t now_ms)
{
    uint64_t* since = &app->input_state.nobody_since_ms;
    if (!game_running(app) || !nobody_on_a_port(app))
    {
        *since = 0;
        return;
    }
    if (!app_nobody_plays(app))
    {
        return;   // a menu is over the game: its time runs on
    }
    *since = *since != 0 ? *since : now_ms;
    if (now_ms - *since >= PRESS_START_MS + HUD_VIEW_CARD_FADE_MS)
    {
        return;
    }
    HudCard card = {};
    // Both ways in (Andrés, 2026-12-28), the keyboard's where there is one.
    char start[16] = {};
    key_text_mark(start, sizeof(start), "START");
    char enter[BUTTON_GUIDE_NAME_MAX] = {};
    app_input_keyboard_key_name(app, InputAction::pad_start, enter, sizeof(enter));
    if (enter[0] != '\0')
    {
        char key[BUTTON_GUIDE_NAME_MAX + 2] = {};
        key_text_mark(key, sizeof(key), enter);
        std::snprintf(card.title, sizeof(card.title), piccolo_text(&app->strings, Str::guide_play_both), start, key);
    }
    else
    {
        std::snprintf(card.title, sizeof(card.title), piccolo_text(&app->strings, Str::guide_play), start);
    }
    std::snprintf(card.before, sizeof(card.before), "%s", piccolo_text(&app->strings, Str::hud_no_devices));
    card.since_ms = *since;
    card.alpha = hud_view_fade(now_ms - *since, PRESS_START_MS, HUD_VIEW_CARD_FADE_MS);
    hud_view_add_card(stack, &card);
}

// PICTURE SETTINGS or PARAMETERS is up.
static bool adjust_panel_up(const App* app)
{
    return ui_top(&app->ui) == UiLayer::image_settings || ui_top(&app->ui) == UiLayer::shader_params;
}

// Who drives the menus over the remapper widget (the button guide's driver,
// the last device used): the pad being remapped, the keyboard or another pad,
// or the mouse / a finger (pointer). `*controller`: the one driving (its
// names), the remapped one when none does.
RemapperDriver app_remapper_driver(const App* app, uint32_t* controller)
{
    const Remapper* remapper = &app->input_state.remapper;
    *controller = remapper->controller;
    int32_t driving = guide_gamepad(app);
    if (app->input_state.button_guide.driver == ButtonGuideDriver::keyboard)
    {
        driving = keyboard_controller(app);
    }
    if (driving < 0)
    {
        return RemapperDriver::pointer;
    }
    *controller = static_cast<uint32_t>(driving);
    return *controller == remapper->controller ? RemapperDriver::remapped : RemapperDriver::keys;
}

// `action`'s key on the keyboard, short as the button guide writes it (F7,
// PG UP), or nothing (no keyboard, or nothing bound there).
void app_input_keyboard_key_name(const App* app, InputAction action, char* out, size_t out_size)
{
    out[0] = '\0';
    int32_t keyboard = keyboard_controller(app);
    if (keyboard < 0 || (app->phone_ui && !app->input_state.keyboard_there))
    {
        return;
    }
    char name[BUTTON_GUIDE_NAME_MAX] = {};
    app_input_action_name(app, static_cast<uint32_t>(keyboard), action, true, name);
    std::snprintf(out, out_size, "%s", name);
}

// `action`'s name on the controller that drives the menus now, as the
// button guide names it (a pad's LB, the keyboard's PG UP), or nothing (a
// finger with no pad or keyboard to name).
void app_input_driver_key_name(const App* app, InputAction action, char* out, size_t out_size)
{
    out[0] = '\0';
    int32_t pad = guide_gamepad(app);
    if (pad < 0 && app->input_state.button_guide.driver != ButtonGuideDriver::keyboard && app->phone_ui &&
        !app->input_state.keyboard_there)
    {
        pad = first_ui_gamepad(app);   // a finger on a phone without a keyboard: the pad that can drive the menus, if any
    }
    if (pad < 0)
    {
        app_input_keyboard_key_name(app, action, out, out_size);
        return;
    }
    char name[BUTTON_GUIDE_NAME_MAX] = {};
    app_input_action_name(app, static_cast<uint32_t>(pad), action, false, name);
    std::snprintf(out, out_size, "%s", name);
}

// "SHIFT + ENTER": two names pressed together, or `second` alone; each one
// as a chip with `marks` (key_text.h).
static void join_keys(const char* first, const char* second, bool marks, char* out, size_t out_size)
{
    char held[BUTTON_GUIDE_NAME_MAX + 2] = {};
    char pressed[BUTTON_GUIDE_NAME_MAX + 2] = {};
    std::snprintf(held, sizeof(held), "%s", first);
    std::snprintf(pressed, sizeof(pressed), "%s", second);
    if (marks)
    {
        key_text_mark(held, sizeof(held), first);
        key_text_mark(pressed, sizeof(pressed), second);
    }
    if (first[0] != '\0')
    {
        std::snprintf(out, out_size, "%s + %s", held, pressed);
        return;
    }
    std::snprintf(out, out_size, "%s", pressed);
}

// What to press on the keyboard for `action`, its modifier included when it
// needs it during a game; nothing when nothing is bound.
void app_input_keyboard_keys(const App* app, InputAction action, bool marks, char* out, size_t out_size)
{
    out[0] = '\0';
    char name[BUTTON_GUIDE_NAME_MAX] = {};
    app_input_keyboard_key_name(app, action, name, sizeof(name));
    int32_t keyboard = keyboard_controller(app);
    if (name[0] == '\0' || keyboard < 0)
    {
        return;
    }
    char modifier[BUTTON_GUIDE_NAME_MAX] = {};
    const InputBindingSet* bindings = &app->input.controllers[static_cast<size_t>(keyboard)].bindings;
    InputSource source = {};
    if (button_names_first_source(bindings, action, &source) && input_binding_takes_modifier(bindings, action, source))
    {
        app_input_keyboard_key_name(app, InputAction::hotkey_enable, modifier, sizeof(modifier));
    }
    join_keys(modifier, name, marks, out, out_size);
}

// `action`'s name on the gamepad connected here; with none, what a RetroPad
// has by default.
void app_input_gamepad_key_name(const App* app, InputAction action, char* out, size_t out_size)
{
    out[0] = '\0';
    char name[BUTTON_GUIDE_NAME_MAX] = {};
    int32_t pad = physical_gamepad(app);
    if (pad >= 0)
    {
        app_input_action_name(app, static_cast<uint32_t>(pad), action, false, name);
        std::snprintf(out, out_size, "%s", name);
        return;
    }
    InputBindingSet bindings = {};
    input_default_gamepad_bindings(&bindings);
    InputSource source = {};
    if (button_names_first_source(&bindings, action, &source))
    {
        ButtonNamesPad letters;
        letters.retropad = true;
        button_names_source(nullptr, nullptr, &letters, source, out, out_size);
    }
}

// What to press for `action` on what drives the menus now: "F2", a gamepad's
// "SELECT + RB" for a hotkey; the keyboard's for the mouse.
void app_input_driver_keys(const App* app, InputAction action, bool marks, char* out, size_t out_size)
{
    if (app->input_state.button_guide.driver != ButtonGuideDriver::gamepad)
    {
        app_input_keyboard_keys(app, action, marks, out, out_size);
        return;
    }
    out[0] = '\0';
    char name[BUTTON_GUIDE_NAME_MAX] = {};
    char enable[BUTTON_GUIDE_NAME_MAX] = {};
    app_input_driver_key_name(app, action, name, sizeof(name));
    bool hotkey = action > InputAction::hotkey_enable;
    if (hotkey)
    {
        app_input_driver_key_name(app, InputAction::hotkey_enable, enable, sizeof(enable));
    }
    if (name[0] != '\0' && (!hotkey || enable[0] != '\0'))
    {
        join_keys(enable, name, marks, out, out_size);
    }
}

// How far a hold is, 0.01 .. 1: its ring shows at once.
static float hold_ring(uint64_t since_ms, uint64_t total_ms)
{
    float done = static_cast<float>(SDL_GetTicks() - since_ms) / static_cast<float>(total_ms);
    return done < 0.01f ? 0.01f : (done > 1.0f ? 1.0f : done);
}

// The hold furthest on among a button's, one per controller; 0: none held.
static float held_longest(const std::vector<InputTapHold>* buttons)
{
    float longest = 0.0f;
    for (size_t c = 0; c < buttons->size(); c++)
    {
        const InputTapHold* button = &(*buttons)[c];
        if (button->down && !button->hold.fired && button->hold.since_ms != 0 && SDL_GetTicks() >= button->hold.since_ms)
        {
            float done = hold_ring(button->hold.since_ms, INPUT_LONG_PRESS_MS);
            longest = done > longest ? done : longest;
        }
    }
    return longest;
}

// The sheets' cards are rows then (UP / DOWN move).
static bool screen_upright()
{
    float width = 0.0f;
    float height = 0.0f;
    ui_toolkit_screen_size(&width, &height);
    return height > width;
}

// The line for this frame, with a control that isn't touch. Over PORT MANAGER too (its close and REMAP held: the same
// line on every platform), not over the DVR (its own hints) nor while a control is being read for a binding.
void button_guide_fill(const App* app, ButtonGuideBarState* state)
{
    const ButtonGuide* guide = &app->input_state.button_guide;
    UiLayer top = ui_top(&app->ui);
    bool menu = top != UiLayer::none && top != UiLayer::dvr;
    state->strings = &app->strings;
    state->driver = guide->driver;
    state->retropad = false;
    state->note[0] = '\0';
    state->note_ring = -1.0f;
    int32_t pad = physical_gamepad(app);
    bool keyboard_there = !app->phone_ui || app->input_state.keyboard_there;
    // MAP CONTROLLER taking inputs (its grab): the line still shows (Andrés,
    // 2026-12-04: it was empty), its own way (ButtonGuidePlace::mapping).
    bool mapping = top == UiLayer::map_controller && grab_now(app) == UiGrab::mapping;
    // The remapper's REMAP ALL listening (its grab): the line shows too.
    const Remapper* remapper = &app->input_state.remapper;
    bool remapping = top == UiLayer::remapper && remap_wizard_listening(&remapper->wizard);
    bool there = button_guide_there(app->phone_ui, pad >= 0, keyboard_there);
    state->shown = menu && there && settings_get_bool(&app->settings, PICCOLO_BUTTON_GUIDE) &&
                   (grab_now(app) == UiGrab::none || mapping || remapping) && !app->input_state.onscreen_pad.editor.active;
    // (The phone UI, and PICTURE SETTINGS or PARAMETERS on any, keep its place while a control is read: nothing moves.)
    state->strip = menu && there && (app->phone_ui || adjust_panel_up(app)) && settings_get_bool(&app->settings, PICCOLO_BUTTON_GUIDE) &&
                   !app->input_state.onscreen_pad.editor.active;
    int32_t shown_pad = guide->gamepad;
    if (app->phone_ui && (guide->driver == ButtonGuideDriver::mouse || guide->driver == ButtonGuideDriver::none))
    {
        // A finger has no line of its own: the pad that can drive, else the keyboard.
        shown_pad = first_ui_gamepad(app);
        state->driver = shown_pad >= 0   ? ButtonGuideDriver::gamepad
                        : keyboard_there ? ButtonGuideDriver::keyboard
                                         : ButtonGuideDriver::none;
    }
    if (pad < 0 && state->driver == ButtonGuideDriver::gamepad && shown_pad >= 0)
    {
        pad = shown_pad;   // a pad that drives the menus counts too, whatever it looks like
    }
    if (top == UiLayer::tour && state->driver == ButtonGuideDriver::mouse && keyboard_there)
    {
        state->driver = ButtonGuideDriver::keyboard;   // the tour says which keys these are
    }
    int32_t waiting = waiting_gamepad(app);
    ButtonGuideHint hint = button_guide_hint(SDL_GetTicks(), app->input_state.last_input_ms, game_running(app),
                                             top == UiLayer::main_menu, keyboard_there || pad >= 0, !app->input_state.someone_joined,
                                             waiting >= 0);
    state->play = hint != ButtonGuideHint::none;
    state->resume = hint == ButtonGuideHint::resume;
    state->play_keyboard[0] = '\0';
    state->play_gamepad[0] = '\0';
    if (hint == ButtonGuideHint::play)
    {
        // PRESS START TO PLAY: the pad's only, the keyboard needs no hint.
        guide_hint_names(app, false, waiting, InputAction::pad_start, "ENTER", InputAction::pad_start, "START", state);
    }
    else if (hint == ButtonGuideHint::resume)
    {
        // PRESS ESC OR HOLD B TO RESUME: the keyboard's menu key (no modifier on
        // the menu bar), the gamepad's back (held there, it goes to the game).
        guide_hint_names(app, keyboard_there, pad, InputAction::hotkey_menu, "ESC", InputAction::ui_back, "B", state);
    }
    if (!state->shown)
    {
        return;
    }
    if (mapping)
    {
        // A pad's presses are the mapping's answers: only what to do.
        state->place = ButtonGuidePlace::mapping;
        std::snprintf(state->note, sizeof(state->note), "%s", piccolo_text(&app->strings, Str::guide_map_note));
    }
    else if (top == UiLayer::remapper && remapper->page == RemapperPage::wizard)
    {
        // REMAP ALL: INTRO's keys; a step's, or only SKIPPING IN 3 when the
        // pad being remapped drives (or a finger / the mouse: no buttons there).
        if (remapper->wizard.stage == RemapWizardStage::intro)
        {
            state->place = ButtonGuidePlace::remapper_intro;
        }
        else
        {
            uint32_t namer = 0;
            RemapperDriver driver = app_remapper_driver(app, &namer);
            state->place = ButtonGuidePlace::remapper_step;
            state->facts.remapped = driver != RemapperDriver::keys;
            std::snprintf(state->note, sizeof(state->note), piccolo_text(&app->strings, Str::remapper_skipping_in),
                          static_cast<unsigned>(remap_wizard_seconds_left(&remapper->wizard, SDL_GetTicks())));
            state->note_ring = remap_wizard_skip_progress(&remapper->wizard, SDL_GetTicks());
        }
    }
    else if (top == UiLayer::remapper && remapper->page == RemapperPage::menu && !ui_toolkit_has_popup())
    {
        state->place = ButtonGuidePlace::remapper_menu;
    }
    else if (top == UiLayer::tour)
    {
        state->place = ButtonGuidePlace::tour;   // (over the menu it opened)
    }
    else if (ui_toolkit_has_popup() && !app_menu_bar_only(app))
    {
        state->place = ButtonGuidePlace::list_open;
    }
    else if (quick_menu_drawn_here(app))
    {
        state->place = ButtonGuidePlace::quick_menu;
    }
    else if (top == UiLayer::ports)
    {
        state->place = ButtonGuidePlace::ports;
        state->facts.remap = game_running(app);   // the remapper's wizard needs a game
        const PortsWidget* ports = &app->input_state.ports_widget;
        ports_widget_guide_facts(ports, &app->input, &state->facts);
        // The keyboard's hold is always SPLIT for itself, whatever is picked
        // (ports_widget_board_update): the word says what the press does.
        if (state->driver == ButtonGuideDriver::keyboard && !ports->view.done_focus)
        {
            state->facts.link = true;
            state->facts.adds = true;
        }
        // A finger or the mouse: where to tap (r2a046).
        bool picked = ports->view.has_pick;
        std::snprintf(state->note, sizeof(state->note), "%s",
                      piccolo_text(&app->strings, picked ? Str::ports_tap_new_port : Str::ports_tap_device));
    }
    else if (top == UiLayer::screen_manager)
    {
        // SCREEN MANAGER's line: its arrows (UP / DOWN upright, where the cards
        // are rows), ACCEPT, QUICK SWITCH and its close; a finger or the mouse: where to tap.
        state->place = ButtonGuidePlace::screen_manager;
        state->facts.rows = screen_upright();
        std::snprintf(state->note, sizeof(state->note), "%s", piccolo_text(&app->strings, Str::screen_manager_tap));
    }
    else if (top == UiLayer::slots)
    {
        state->place = ButtonGuidePlace::slots;   // as SCREEN MANAGER's
        state->facts.rows = screen_upright();
        std::snprintf(state->note, sizeof(state->note), "%s", piccolo_text(&app->strings, Str::slots_tap));
        state->facts.slot_save = app->slots.on == SlotsWindowFocus::save;
        state->facts.slot_save_over = app->slots.on == SlotsWindowFocus::save_over;
        state->facts.slot_load = app->slots.on == SlotsWindowFocus::load;
        state->facts.slot_nothing = app->slots.on == SlotsWindowFocus::none;
    }
    else if (top == UiLayer::save_file || top == UiLayer::newer_save)
    {
        state->place = ButtonGuidePlace::save_file;
        state->facts.rows = screen_upright() || app->save_file.page == SaveFilePage::copy;
        state->facts.page_up = app_save_file_has_page(app);
        std::snprintf(state->note, sizeof(state->note), "%s", piccolo_text(&app->strings, Str::save_file_tap));
    }
    else if (top == UiLayer::help && !app->phone_ui)
    {
        state->place = ButtonGuidePlace::help;
    }
    else if (adjust_panel_up(app))
    {
        state->place = ButtonGuidePlace::adjust_panel;
        state->facts.preview = true;   // ALTERNATE held: PREVIEW, the panel away (the split always shows)
    }
    else if (top == UiLayer::main_menu)
    {
        // (The phone's ☰ is a window with pages: a tap goes up one, held it closes.)
        bool sidebar = app->phone_ui && (game_running(app) || app->input_state.mobile_home.menu_open);
        state->place = sidebar              ? ButtonGuidePlace::window
                       : game_running(app) ? ButtonGuidePlace::menu_bar_game
                                           : ButtonGuidePlace::menu_bar;
    }
    // ALTERNATE, named where it does something (Andrés, 2026-12-04): the desktop's
    // menu bar, the phone's ☰ from HOME, FILE MANAGER's ACTIONS.
    bool bar = state->place == ButtonGuidePlace::menu_bar || state->place == ButtonGuidePlace::menu_bar_game;
    if (bar && top == UiLayer::main_menu && !ui_toolkit_has_popup())
    {
        state->facts.alternate = true;
        state->facts.alternate_word = ButtonGuideWord::menu;
    }
    else if (top == UiLayer::share && state->place == ButtonGuidePlace::window)
    {
        state->facts.alternate = true;
        state->facts.alternate_word = ButtonGuideWord::actions;
    }
    else if (app_filter_on_top(app) && state->place == ButtonGuidePlace::window)
    {
        state->facts.alternate = true;
        state->facts.alternate_word = ButtonGuideWord::filter;
    }
    state->facts.home = app->phone_ui;
    state->facts.row = app->phone_ui && app->input_state.mobile_home.row_focused;
    state->facts.no_shader = state->place == ButtonGuidePlace::quick_menu && quick_menu_drawn_here(app) &&
                             app->modes.quick_menu.preset_focused;
    state->facts.page_up = ui_top_has_page(app);
    state->facts.last = app->tour.widget.at + 1 == app->tour.widget.count;
    state->facts.opens = (top == UiLayer::choose_folder && app->settings_state.picker.folder_focused) || top == UiLayer::help;
    state->facts.tabs = ui_top_has_tabs(app) || (top == UiLayer::share && app->share.file_manager_window.one_list);
    state->facts.over = app->ui.count > 1;
    // HOLD TO CLOSE WINDOW, as drive_ui_with_gamepads; PORT MANAGER reads its own CANCEL hold (ports_widget_board_update).
    uint64_t back_since_ms = top == UiLayer::ports && app->input_state.ports_widget.back_since_ms != 0
                                 ? app->input_state.ports_widget.back_since_ms
                             : top == UiLayer::tour           ? app->tour.skip_since_ms
                             : !app->input_state.ui_back_done ? app->input_state.ui_back_since_ms
                                                              : 0;
    if (back_since_ms != 0)
    {
        state->held = hold_ring(back_since_ms, piccolo_settings_close_ms(&app->settings));
    }
    // PORT MANAGER: REMAP's button (START) held, its own ring (not BACK's).
    state->remap_held = 0.0f;
    // TEST: REMAP held, to the game and back (not while the remapper listens).
    state->facts.test = top == UiLayer::remapper && remapper->page != RemapperPage::wizard &&
                        !app->input_state.remapper_capture.active &&
                        app->input_state.remapper_recorder.state == MacroRecording::off;
    state->link_held = 0.0f;
    state->gui_held = 0.0f;
    if (top == UiLayer::ports)
    {
        const PortsWidget* ports = &app->input_state.ports_widget;
        state->gui_held = held_longest(&ports->gui_buttons);    // UP held for GUI
        state->link_held = held_longest(&ports->link_buttons);  // LINK's button (Y; the keyboard's SPLIT)
        for (size_t c = 0; c < ports->remap_holds.size(); c++)
        {
            const InputHold* hold = &ports->remap_holds[c];
            if (hold->since_ms != 0 && !hold->fired)
            {
                float done = hold_ring(hold->since_ms, INPUT_LONG_PRESS_MS);
                state->remap_held = done > state->remap_held ? done : state->remap_held;
            }
        }
    }
    bool keyboard = state->driver == ButtonGuideDriver::keyboard;
    int32_t controller = keyboard ? keyboard_controller(app) : shown_pad;
    if (controller < 0 || state->driver == ButtonGuideDriver::mouse ||
        static_cast<size_t>(controller) >= app->input.controllers.size())
    {
        return;
    }
    uint32_t index = static_cast<uint32_t>(controller);
    state->retropad = !keyboard && input_window_retropad_names(&app->input, &app->input_state.input_sdl, &app->files.layouts, index);
    app_input_action_name(app, index, InputAction::ui_accept, keyboard, state->names.accept);
    app_input_action_name(app, index, InputAction::ui_back, keyboard, state->names.back);
    app_input_action_name(app, index, InputAction::ui_page_left, keyboard, state->names.page_left);
    app_input_action_name(app, index, InputAction::ui_page_right, keyboard, state->names.page_right);
    app_input_action_name(app, index, InputAction::ui_alternate, keyboard, state->names.alternate);
    app_input_action_name(app, index, InputAction::ui_reset, keyboard, state->names.reset);
    app_input_action_name(app, index, InputAction::hotkey_remap, keyboard, state->names.remap);
    // The face buttons' colors (r2a074): a gamepad's A / B / X / Y.
    if (!keyboard)
    {
        const ButtonGuideFace faces[5] = {ButtonGuideFace::none, ButtonGuideFace::a, ButtonGuideFace::b, ButtonGuideFace::x,
                                          ButtonGuideFace::y};
        state->names.accept_face = faces[input_window_action_face(&app->input, index, InputAction::ui_accept)];
        state->names.back_face = faces[input_window_action_face(&app->input, index, InputAction::ui_back)];
        state->names.alternate_face = faces[input_window_action_face(&app->input, index, InputAction::ui_alternate)];
        state->names.reset_face = faces[input_window_action_face(&app->input, index, InputAction::ui_reset)];
    }
}

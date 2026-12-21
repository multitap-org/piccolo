// Input, once per loop: the hotkeys, gamepads driving the UI, what the
// controllers say to the core session, and SDL's events.

#include "app_input.h"
#include "app_overlay.h"
#include "debug_ui.h"   // debug_ui_zoom_event

#include "app.h"

#include <cctype>
#include <cstdio>
#include <string>

#include <SDL3/SDL.h>

#include "app_links.h"
#include "app_shell.h"
#include "continue_panel.h"
#include "core_config_window.h"
#include "core_session.h"
#include "debug_preview.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "hud_action.h"
#include "hud_view.h"
#include "input_devices.h"
#include "libretro_input.h"
#include "net_access.h"
#include "net_host.h"
#include "net_service.h"
#include "pair_window.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_window.h"
#include "platform.h"
#include "settings_ui.h"
#include "settings.h"
#include "text_input.h"
#include "ui_mode.h"

#include "app_continue.h"
#include "app_debug.h"
#include "app_files.h"
#include "app_game.h"
#include "app_menus.h"
#include "app_pair.h"
#include "app_picture.h"
#include "app_screenshots.h"
#include "app_settings.h"
#include "app_share.h"
#include "app_states.h"
#include "app_ui_modes.h"

// --- Hotkeys ----------------------------------------------------------------

// REWIND, held: the game rewinds; let go, it plays on from there, or the DVR
// shows if nothing was rewound. Another hotkey meanwhile lets go of it first
// (it acts on the game the player sees).
static void handle_rewind(App* app, const InputFrame* frame)
{
    bool other = false;
    for (uint32_t a = static_cast<uint32_t>(InputAction::hotkey_enable) + 1; a < INPUT_ACTION_COUNT; a++)
    {
        InputAction action = static_cast<InputAction>(a);
        other = other || (frame->pressed[a] && action != InputAction::hotkey_rewind && action != InputAction::hotkey_fast_forward);
    }
    bool held = frame->held[static_cast<uint32_t>(InputAction::hotkey_rewind)] && game_has_keyboard(app) && !other;
    if (app_second_time_travel_off(app))
    {
        // Linked: no rewind and no DVR (the game can't go back alone).
        if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_rewind)] && game_has_keyboard(app))
        {
            app_second_refuse_time_travel(app);
        }
        return;
    }
    uint64_t played_from_ms = 0;
    DvrRewind done = dvr_widget_rewind(&app->game.dvr, &app->game.rewind, held, SDL_GetTicks(), &played_from_ms);
    if (done == DvrRewind::played_on)
    {
        app->game.played_from_ms = played_from_ms;
    }
    else if (done == DvrRewind::show_dvr && game_has_keyboard(app) && !other)
    {
        app_open_widget(app, UiLayer::dvr);
    }
}

// VOLUME UP / DOWN (hotkeys: = and - on a keyboard, no gamepad button): piccolo's own volume
// a step (10) up or down, where it's set (this game's, this core's or the
// global one); up from MUTE lets the sound back. The VOLUME widget shows it
// (at either end too).
static void step_volume(App* app, int32_t direction)
{
    SettingLayer layer = SettingLayer::global;
    settings_get(&app->settings, PICCOLO_AUDIO_VOLUME, &layer);
    if (layer == SettingLayer::defaults)
    {
        layer = SettingLayer::global;
    }
    int32_t volume = settings_get_int(&app->settings, PICCOLO_AUDIO_VOLUME) + 10 * direction;
    volume = volume < 0 ? 0 : (volume > 100 ? 100 : volume);
    bool changed = settings_set_int(&app->settings, layer, PICCOLO_AUDIO_VOLUME, volume);
    if (direction > 0 && settings_get_bool(&app->settings, PICCOLO_AUDIO_MUTE))
    {
        changed = settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_AUDIO_MUTE, false) || changed;
    }
    if (changed)
    {
        save_settings(app);
    }
    level_widget_show(&app->picture.levels, LevelKind::volume, SDL_GetTicks());
}

// ZOOM IN / OUT / AUTO (hotkeys, nothing bound by default): INTERFACE > UI
// SIZE a step bigger, a step smaller (-5..+2), back to AUTO (0, direction
// 0). The ZOOM widget shows it (at either end too). The phone / TV pages
// too (a step that wouldn't fit there stops at the last that does). Steps
// giving the size of one nearer AUTO (the clamp's repeats) are skipped.
static void step_zoom(App* app, int32_t direction)
{
    int32_t offset = direction == 0 ? 0 : ui_size_step(&app->ui_size_labels, piccolo_settings_ui_size_offset(&app->settings), direction);
    if (piccolo_settings_set_ui_size_offset(&app->settings, offset))
    {
        save_settings(app);
    }
    level_widget_show(&app->picture.levels, LevelKind::zoom, SDL_GetTicks());
}

// The hotkeys of this frame (input_bindings: the keyboard's F1 / F2 / F3 /
// F4 / Escape, or HOTKEY ENABLE + a button on a gamepad; the keyboard's
// without Shift in MAIN MENU).
static void guide_name(const App* app, uint32_t controller, InputAction action, bool keyboard, char* out);

// To the game and back (Andrés, 2026-12-17): REMAP held (a pad's START, the
// keyboard's F9) by who drives the UI, on the remapper's pages that don't read
// the buttons themselves, closes everything to try it; F9 held in the game
// opens it again where it was. (A pad's START in the game is the game's.)
static void remap_trip(App* app, bool remapper_top)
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
        // In the game: the keyboard (F9), a pad driving the UI or the one being
        // remapped (its START: the game gets it too, fine; Andrés, 2026-12-17).
        bool may = remapper_top ? input_controller_drives_ui(&app->input, c)
                                : (!ui_up && (keyboard || input_controller_drives_ui(&app->input, c) || c == remapper->controller));
        held = held || (may && input_controller_action_held(&app->input, c, InputAction::hotkey_remap));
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

static void app_handle_hotkeys(App* app, const InputFrame* frame)
{
    handle_rewind(app, frame);
    // One menu key (Andrés, 2026-12-06 and 2026-12-21): MENU and QUICK MENU's
    // bindings do the same.
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_menu)] ||
        frame->pressed[static_cast<uint32_t>(InputAction::hotkey_quick_menu)])
    {
        app_menu_key(app);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_ports)] && app->input_state.ports_widget.port_count > 0)
    {
        app_toggle_widget(app, UiLayer::ports);
    }
    // The DVR. The hotkey only opens
    // it: the ways out are the DVR's own, held (Andrés, 2026-12-02).
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_dvr)] && game_running(app))
    {
        app_open_widget(app, UiLayer::dvr);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_save_state)])
    {
        save_state_from(app);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_load_state)])
    {
        load_state_from(app);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_undo_save_state)])
    {
        undo_save_from(app);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_undo_load_state)])
    {
        undo_load_from(app);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_volume_up)])
    {
        step_volume(app, 1);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_volume_down)])
    {
        step_volume(app, -1);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_zoom_in)])
    {
        step_zoom(app, 1);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_zoom_out)])
    {
        step_zoom(app, -1);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_zoom_auto)])
    {
        step_zoom(app, 0);
    }
    // SCREEN MANAGER (F7) and QUICK SWITCH (Page Up / Page Down): only with views laid out.
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_screen_manager)])
    {
        app_views_screen_manager(app);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_quick_switch_previous)])
    {
        app_views_quick_switch(app, -1);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_quick_switch_next)])
    {
        app_views_quick_switch(app, 1);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_screenshot)])
    {
        take_screenshot(app);   // the menus stay as they are (they're not in the picture)
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_statistics)] && game_running(app))
    {
        statistics_hotkey(app);
    }
    // RESET (testing round 3; nothing bound by default): the core's own
    // reset, said with a card (no menu shows it).
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_reset)] && soft_reset(app))
    {
        set_status(app, piccolo_text(&app->strings, Str::status_reset));
    }
    // PAUSE: the player's own pause; what's up stays up.
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_pause)] && game_running(app))
    {
        toggle_user_pause(app);
    }
}

// --- Gamepads in the UI -----------------------------------------------------

static bool drives_ui(const App* app, int32_t controller);

// A file picker is on top with its FILTER on screen: ALTERNATE focuses it.
static bool alternate_filters(const App* app)
{
    UiLayer top = ui_top(&app->ui);
    if (top == UiLayer::choose_shader)
    {
        return file_picker_shows_filter(&app->shaders.picker);
    }
    return (top == UiLayer::load_game || top == UiLayer::choose_folder) && file_picker_shows_filter(&app->settings_state.picker);
}

static void drive_ui_with_gamepads(App* app, const InputFrame* source_frame, bool ui_up)
{
    const InputFrame* frame = source_frame;
    for (size_t i = 0; i < UI_KEY_COUNT; i++)
    {
        uint32_t action = static_cast<uint32_t>(UI_KEYS[i].action);
        bool down = ui_up && frame->gamepad_held[action];
        if (down != app->input_state.ui_keys_down[i])
        {
            ui_toolkit_nav_key(UI_KEYS[i].key, down);
            app->input_state.ui_keys_down[i] = down;
        }
    }
    // CANCEL (ui_back; the east face button, RetroPad A), the one rule
    // (ui_mode.h): a tap closes an open list, else goes up a page in what is on
    // top; held (or SELECT by itself), HOLD TO CLOSE WINDOW, it closes what is on top.
    uint32_t back = static_cast<uint32_t>(InputAction::ui_back);
    bool back_down = ui_up && frame->gamepad_held[back];
    bool hold_down = ui_up && (back_down || frame->gamepad_enable_alone);
    uint64_t now = SDL_GetTicks();
    if (back_down && !app->input_state.ui_back_down)
    {
        if (ui_toolkit_has_popup())
        {
            ui_toolkit_nav_key(UiNavKey::back, true);   // a list or popup closes first
            ui_toolkit_nav_key(UiNavKey::back, false);
            app->input_state.ui_back_since_ms = now;
            app->input_state.ui_back_done = true;   // that was this press's: held, nothing else closes
        }
        else
        {
            ui_do_back(app);   // as Escape's tap: a list, a page, else what is on top
        }
    }
    if (!hold_down)
    {
        app->input_state.ui_back_since_ms = 0;
        app->input_state.ui_back_done = false;
    }
    else if (app->input_state.ui_back_since_ms == 0)
    {
        app->input_state.ui_back_since_ms = now;
    }
    else if (!app->input_state.ui_back_done && now - app->input_state.ui_back_since_ms >= piccolo_settings_close_ms(&app->settings))
    {
        app->input_state.ui_back_done = true;   // once per hold
        ui_hold_back(app);
    }
    app->input_state.ui_back_down = back_down;

    // RESET and ALTERNATE (input_bindings.h; Andrés, 2026-12-04), from any
    // controller in the interface; the keyboard's not while text is typed (its
    // keys are the text's then). RESET: a tap resets the focused row at the
    // SCOPE; held, RESET ALL: every row of the page off the SCOPE (Andrés,
    // 2026-12-17). ALTERNATE: the screen's secondary action.
    bool typing = ui_toolkit_wants_text();
    uint32_t reset_index = static_cast<uint32_t>(InputAction::ui_reset);
    uint32_t alternate_index = static_cast<uint32_t>(InputAction::ui_alternate);
    bool reset_down = ui_up && (frame->gamepad_held[reset_index] || (!typing && frame->held[reset_index]));
    InputTapHoldEvent reset_event =
        input_tap_hold_update(&app->input_state.ui_reset_button, reset_down, now, INPUT_LONG_PRESS_MS);
    bool reset_tap = reset_event == InputTapHoldEvent::tap;
    bool reset_held = reset_event == InputTapHoldEvent::hold;
    bool alternate_pressed = ui_up && frame->pressed[alternate_index] && (!typing || !frame->keyboard_pressed[alternate_index]);
    bool alternate_held = ui_up && (frame->gamepad_held[alternate_index] || (!typing && frame->held[alternate_index]));
    app->input_state.ui_reset_tap = reset_tap;
    app->input_state.ui_reset_held = reset_held;
    app->input_state.ui_alternate_pressed = alternate_pressed;
    app->input_state.ui_alternate_held = alternate_held;

    // FILE MANAGER on top (Andrés, 2026-12-04): ALTERNATE opens ACTIONS; RESET
    // unmarks the side shown, held both sides.
    bool share_up = ui_up && ui_top(&app->ui) == UiLayer::share && !ui_toolkit_has_popup();
    if (share_up && alternate_pressed)
    {
        app->share.pad_alternate = true;
    }
    if (share_up && (reset_tap || reset_held))
    {
        ShareBrowser* browser = &app->share.browser;
        bool remote = browser->focus_remote;
        share_browser_select(browser, remote, -1, &app->share.folders);
        if (reset_held)
        {
            share_browser_select(browser, !remote, -1, &app->share.folders);
            share_browser_set_focus(browser, remote);
        }
    }
    // LOAD GAME, CHOOSE FOLDER and a preset's picker on top: ALTERNATE puts the focus on FILTER (Andrés, 2026-12-10).
    if (alternate_pressed && alternate_filters(app) && !ui_toolkit_has_popup())
    {
        FilePicker* picker = ui_top(&app->ui) == UiLayer::choose_shader ? &app->shaders.picker : &app->settings_state.picker;
        picker->focus_filter = true;
    }
    // IMAGE SETTINGS and PARAMETERS on top: ALTERNATE held shows the picture
    // before the changes; RESET puts the focused row back, held every row (RESET ALL).
    bool panel_up = ui_up && !ui_toolkit_has_popup();
    bool image_up = panel_up && ui_top(&app->ui) == UiLayer::image_settings;
    bool params_up = panel_up && ui_top(&app->ui) == UiLayer::shader_params;
    AdjustPanel* image = &app->settings_state.settings_window.image;
    AdjustPanel* params = &app->modes.params.panel;
    image->pad_compare = image_up && alternate_held;
    params->pad_compare = params_up && alternate_held;
    image->pad_reset = image_up && reset_tap;
    params->pad_reset = params_up && reset_tap;
    image->pad_reset_held = image_up && reset_held;
    params->pad_reset_held = params_up && reset_held;
    // The remapper's menu (mockup v4): ALTERNATE is RESTART (no RESET ALL there, r2a054).
    Remapper* remapper = &app->input_state.remapper;
    bool remapper_menu = ui_up && ui_top(&app->ui) == UiLayer::remapper && remapper->page == RemapperPage::menu &&
                         !ui_toolkit_has_popup();
    if (remapper_menu && alternate_pressed)
    {
        remapper_restart(remapper, &app->input, now);
    }
    // QUICK MENU: RESET on its rows (PRESET: NONE), ALTERNATE on INVITE's link.
    QuickMenu* quick = &app->modes.quick_menu;
    bool quick_up = ui_up && quick_menu_drawn_here(app);
    quick->reset_row = quick_up && reset_tap;
    quick->reset_held = quick_up && reset_held;
    quick->pad_alternate = quick_up && alternate_pressed;
    // ...RESET named in PRESET's help as the pad that drives names it (none: the help names no button).
    const ButtonGuide* guide = &app->input_state.button_guide;
    quick->reset_button[0] = '\0';
    if (quick_up && guide->driver == ButtonGuideDriver::gamepad && guide->gamepad >= 0 &&
        static_cast<size_t>(guide->gamepad) < app->input.controllers.size())
    {
        guide_name(app, static_cast<uint32_t>(guide->gamepad), InputAction::ui_reset, false, quick->reset_button);
    }
    // The windows' settings rows (SETTINGS, INPUT...): the same, in the window that has the focus.
    // (The desktop's QUICK MENU window has such rows too: PICTURE's, CORE OPTIONS'.)
    bool rows_up = ui_up && (!quick_up || quick->window) && !image_up && !params_up;
    settings_ui_set_reset(rows_up && reset_tap, rows_up && reset_held);

    // ALTERNATE on the desktop's menu bar: its first menu, when the bar is up
    // and nothing else is open on top of it. Not for the START that just joined a port.
    bool bar_alone = ui_top(&app->ui) == UiLayer::main_menu && !ui_toolkit_has_popup();
    if (bar_alone && frame->joined_port == INPUT_NO_PORT && alternate_pressed && !app->phone_ui)
    {
        app->menus.open_first_menu = true;
    }
    // ...on the phone's HOME it opens ☰ (as its button does).
    MobileHome* home = &app->input_state.mobile_home;
    if (bar_alone && app->phone_ui && !game_running(app) && !home->menu_open && frame->joined_port == INPUT_NO_PORT &&
        alternate_pressed)
    {
        MobileHomeAction open = {};
        open.open_menu = true;
        mobile_home_apply(home, &open);
    }
    // The CONTINUE card, while nothing covers it: the directions move its
    // focus (buttons, the shelf's tiles or the list's rows), ACCEPT / Enter presses
    // the button (RESUME over a newer save: held) or chooses the tile that has it.
    if (bar_alone && !app->phone_ui && frame->joined_port == INPUT_NO_PORT && !ui_toolkit_wants_text() &&
        continue_card_active(app) && app->continue_panel.preview != ContinuePreview::phone)
    {
        ContinuePanel* panel = &app->continue_panel;
        if (frame->pressed[static_cast<uint32_t>(InputAction::ui_up)])
        {
            continue_panel_key(panel, ContinueKey::up);
        }
        if (frame->pressed[static_cast<uint32_t>(InputAction::ui_down)])
        {
            continue_panel_key(panel, ContinueKey::down);
        }
        if (frame->pressed[static_cast<uint32_t>(InputAction::ui_left)])
        {
            continue_panel_key(panel, ContinueKey::left);
        }
        if (frame->pressed[static_cast<uint32_t>(InputAction::ui_right)])
        {
            continue_panel_key(panel, ContinueKey::right);
        }
        uint32_t accept = static_cast<uint32_t>(InputAction::ui_accept);
        bool holds = continue_panel_focused_holds(panel);
        // (It starts with a press on it, not with a key held since before.)
        bool held = holds && frame->held[accept] && (frame->pressed[accept] || panel->hold.since_ms != 0);
        if (input_hold_update(&panel->hold, held, SDL_GetTicks(), INPUT_LONG_PRESS_MS))
        {
            continue_card_press(app, ContinueViewButton::resume);
        }
        if (frame->pressed[accept] && !holds)
        {
            if (panel->focus_tile >= 0)
            {
                continue_card_choose(app, static_cast<uint32_t>(panel->focus_tile));
            }
            else
            {
                continue_card_press(app, continue_panel_focused_button(panel));
            }
        }
    }
    else
    {
        input_hold_reset(&app->continue_panel.hold);
    }
}

// MAP CONTROLLER offered: once per session for a controller SDL doesn't
// know (it can't be used otherwise), and the first time a known one joins
// (unless mapped or declined before). Its results go to the status line
// and input.cfg.
static void offer_mapping(App* app, const InputFrame* frame)
{
    MapWindow* map = &app->input_state.map_window;
    uint64_t now = SDL_GetTicks();
    // During a game, or with the remapper open, a controller's arrival opens
    // nothing (Andrés, 2026-12-04: only the card); an unknown one is offered
    // once the game is over.
    bool may_offer = remapper_controller_event(&app->input_state.remapper, game_running(app), UINT32_MAX).may_open;
    if (may_offer && !map_window_open_now(map))
    {
        for (size_t u = 0; u < app->input_state.input_sdl.unmapped.size(); u++)
        {
            uint32_t joystick = app->input_state.input_sdl.unmapped[u];
            bool offered = false;
            for (size_t o = 0; o < app->input_state.map_offered.size(); o++)
            {
                offered = offered || app->input_state.map_offered[o] == joystick;
            }
            if (!offered)
            {
                app->input_state.map_offered.push_back(joystick);
                map_window_offer(map, joystick, true, &app->files.layouts, &app->input, now);
                break;
            }
        }
    }
    if (may_offer && !map_window_open_now(map) && frame->joined_controller >= 0)
    {
        uint32_t device_id = app->input.controllers[static_cast<size_t>(frame->joined_controller)].device_id;
        const InputDevice* device = input_devices_find_const(&app->input.devices, device_id);
        if (device != nullptr && device->kind == InputDeviceKind::gamepad)
        {
            const InputProfile* profile = input_profile(&app->input, device->guid);
            uint32_t joystick = input_sdl_joystick_of(&app->input_state.input_sdl, device_id);
            if ((profile == nullptr || profile->appearance.empty()) && joystick != 0)
            {
                map_window_offer(map, joystick, false, &app->files.layouts, &app->input, now);
            }
        }
    }
    if (app->input_state.input_window.map_request != 0 && !map_window_open_now(map))
    {
        map_window_open(map, app->input_state.input_window.map_request, &app->files.layouts, &app->input);
    }
    app->input_state.input_window.map_request = 0;
    if (!map->result.empty())
    {
        SDL_Log("Map: %s", map->result.c_str());   // (the MAP window showed it: no message)
        map->result.clear();
    }
    if (map->profiles_dirty && !app->files.input_config_path.empty())
    {
        save_input_config(app);
        map->profiles_dirty = false;
    }
}

// The ports' cursors for the core: from the part of the frame on screen to
// the whole frame (a crop shows less of it). And the mouse grabbed while a
// port's core device is a mouse with a mouse on it (no UI up, not let go
// with MOUSE GRAB).
static void update_cursors(App* app, const InputFrame* frame, bool ui_up)
{
    for (uint32_t p = 0; p < INPUT_PORT_COUNT && p < LIBRETRO_MAX_PORTS; p++)
    {
        LibretroCursorState* cursor = &app->input_state.cursor_input.cursor[p];
        float x = (static_cast<float>(frame->cursor_x[p]) / 32767.0f + 1.0f) * 0.5f;
        float y = (static_cast<float>(frame->cursor_y[p]) / 32767.0f + 1.0f) * 0.5f;
        bool on_view = true;
        if (app->views.shown)
        {
            // The game's views: the point on whichever view is under it, in the core's frame.
            float window_x = app->input.view_x + x * app->input.view_width;
            float window_y = app->input.view_y + y * app->input.view_height;
            on_view = app_views_cursor(app, window_x, window_y, &x, &y);
        }
        else if (app->picture.view_frame[0] > 0 && app->picture.view_frame[1] > 0 && app->picture.view_source[2] > 0 && app->picture.view_source[3] > 0)
        {
            x = (static_cast<float>(app->picture.view_source[0]) + x * static_cast<float>(app->picture.view_source[2])) /
                static_cast<float>(app->picture.view_frame[0]);
            y = (static_cast<float>(app->picture.view_source[1]) + y * static_cast<float>(app->picture.view_source[3])) /
                static_cast<float>(app->picture.view_frame[1]);
        }
        cursor->x = static_cast<int16_t>(x * 65534.0f - 32767.0f);
        cursor->y = static_cast<int16_t>(y * 65534.0f - 32767.0f);
        cursor->off_screen = frame->cursor_off[p] || app->input.view_width <= 0.0f || !on_view;
        cursor->mouse_dx = frame->mouse_dx[p];
        cursor->mouse_dy = frame->mouse_dy[p];
        bool on_card = app->picture.fps_search_held || app->picture.fps_level_held || app->picture.fps_drag.held;
        cursor->buttons = on_card ? 0 : frame->mouse_buttons[p];   // (the same bits: left, right, middle, wheel, reload, the lightgun's)
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_grab_mouse)])
    {
        app->input_state.mouse_released = !app->input_state.mouse_released;
    }
    bool mouse_port = false;
    for (uint32_t p = 0; game_running(app) && p < INPUT_PORT_COUNT; p++)
    {
        if ((app->session.host->port_devices[p] & RETRO_DEVICE_MASK) != RETRO_DEVICE_MOUSE)
        {
            continue;
        }
        for (size_t m = 0; m < app->input.ports[p].size(); m++)
        {
            uint32_t controller = app->input.ports[p][m];
            const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[controller].device_id);
            mouse_port = mouse_port || (device != nullptr && device->kind == InputDeviceKind::mouse);
        }
    }
    bool grab = mouse_port && !ui_up && !app->input_state.mouse_released && app->window_focused;
    if (grab != app->input_state.mouse_grabbed)
    {
        SDL_SetWindowRelativeMouseMode(app->shell.window, grab);
        app->input_state.mouse_grabbed = grab;
    }
}

constexpr int16_t  GUIDE_STICK = 8000;          // a stick past this is input
constexpr uint64_t GUIDE_KEYBOARD_MS = 2000;    // a phone's keyboard is looked for this often

// --- The button guide ---------------------------------------------------------

// A gamepad that can drive the menus: connected and in GUI (whatever port it plays).
static bool drives_ui(const App* app, int32_t controller)
{
    if (controller < 0 || static_cast<size_t>(controller) >= app->input.controllers.size())
    {
        return false;
    }
    return input_controller_in_gui(&app->input, static_cast<uint32_t>(controller));
}

// Who drives the menus now (the line at the bottom, and the help bars).
static void follow_ui_driver(App* app, const InputFrame* frame)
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
    for (size_t c = 0; c < app->input.controllers.size() && use.gamepad_there < 0; c++)
    {
        use.gamepad_there = drives_ui(app, static_cast<int32_t>(c)) ? static_cast<int32_t>(c) : -1;
    }
    button_guide_follow(guide, &use);
    bool nav = guide->driver == ButtonGuideDriver::gamepad || guide->driver == ButtonGuideDriver::keyboard;
    // (MENU > DEBUG's pretend controller: as if it drove.)
    if (app->debug.guide_preview != ButtonGuidePreview::none)
    {
        nav = app->debug.guide_preview != ButtonGuidePreview::mouse;
    }
    // A phone too: a tap shows the row's help in the bar, never a tooltip
    // (Andrés, 2026-12-20: the bar in place of tooltips on mobile).
    ui_toolkit_set_help_bar(nav || app->phone_ui);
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

static void guide_name(const App* app, uint32_t controller, InputAction action, bool keyboard, char* out)
{
    input_window_action_label(&app->input, &app->input_state.input_sdl, &app->files.layouts, controller, action, out,
                              BUTTON_GUIDE_NAME_MAX);
    if (keyboard)
    {
        button_guide_short_key(out, BUTTON_GUIDE_NAME_MAX);
    }
}

// A gamepad connected here, whether it joined or not (not the on-screen pad,
// nor the network's, nor what only looks like one): its controller, or -1.
static int32_t physical_gamepad(const App* app)
{
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device != nullptr && device->connected && device->kind == InputDeviceKind::gamepad && !device->game_only &&
            !device->retropad && !input_devices_ignored(device))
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
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device != nullptr && device->connected && device->kind == InputDeviceKind::gamepad && !device->game_only &&
            !device->retropad && !input_devices_ignored(device) &&
            input_controller_port(&app->input, static_cast<uint32_t>(c)) == INPUT_NO_PORT)
        {
            return static_cast<int32_t>(c);
        }
    }
    return -1;
}

// PRESS ENTER OR START TO PLAY's names. (His words where a control has none.)
static void guide_play_names(const App* app, bool keyboard, int32_t gamepad, ButtonGuideBarState* state)
{
    int32_t keys = keyboard ? keyboard_controller(app) : -1;
    if (keyboard)
    {
        if (keys >= 0)
        {
            guide_name(app, static_cast<uint32_t>(keys), InputAction::pad_start, true, state->play_keyboard);
        }
        if (state->play_keyboard[0] == '\0')
        {
            std::snprintf(state->play_keyboard, sizeof(state->play_keyboard), "ENTER");
        }
    }
    if (gamepad >= 0)
    {
        guide_name(app, static_cast<uint32_t>(gamepad), InputAction::pad_start, false, state->play_gamepad);
        if (state->play_gamepad[0] == '\0')
        {
            std::snprintf(state->play_gamepad, sizeof(state->play_gamepad), "START");
        }
    }
}

// PRESS ESC OR HOLD B TO RESUME's names: the keyboard's menu key (no
// modifier on the menu bar), the gamepad's back (held there, it goes to the game).
static void guide_resume_names(const App* app, bool keyboard, int32_t gamepad, ButtonGuideBarState* state)
{
    int32_t keys = keyboard ? keyboard_controller(app) : -1;
    if (keyboard)
    {
        if (keys >= 0)
        {
            guide_name(app, static_cast<uint32_t>(keys), InputAction::hotkey_menu, true, state->play_keyboard);
        }
        if (state->play_keyboard[0] == '\0')
        {
            std::snprintf(state->play_keyboard, sizeof(state->play_keyboard), "ESC");
        }
    }
    if (gamepad >= 0)
    {
        guide_name(app, static_cast<uint32_t>(gamepad), InputAction::ui_back, false, state->play_gamepad);
        if (state->play_gamepad[0] == '\0')
        {
            std::snprintf(state->play_gamepad, sizeof(state->play_gamepad), "B");
        }
    }
}

// What counts as input for the line: anything but the sticks' noise.
static bool is_input(const SDL_Event* event)
{
    switch (event->type)
    {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        return true;
    case SDL_EVENT_JOYSTICK_HAT_MOTION:
        return event->jhat.value != SDL_HAT_CENTERED;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        return event->gaxis.value > GUIDE_STICK || event->gaxis.value < -GUIDE_STICK;
    default:
        return false;
    }
}

// The line for this frame, with a control that isn't touch. Over PORT MANAGER too (its close and REMAP held: the same
// line on every platform), not over the DVR (its own hints) nor while a control is being read for a binding.
static bool adjust_panel_up(const App* app)
{
    return ui_top(&app->ui) == UiLayer::image_settings || ui_top(&app->ui) == UiLayer::shader_params ||
           debug_preview_shows_panel(&app->debug.debug_previews);
}

RemapperDriver app_remapper_driver(const App* app, uint32_t* controller)
{
    const ButtonGuide* guide = &app->input_state.button_guide;
    const Remapper* remapper = &app->input_state.remapper;
    *controller = remapper->controller;
    int32_t driving = -1;
    if (guide->driver == ButtonGuideDriver::gamepad && guide->gamepad >= 0 &&
        static_cast<size_t>(guide->gamepad) < app->input.controllers.size())
    {
        driving = guide->gamepad;
    }
    else if (guide->driver == ButtonGuideDriver::keyboard)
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

void app_input_keyboard_key_name(const App* app, InputAction action, char* out, size_t out_size)
{
    out[0] = '\0';
    int32_t keyboard = keyboard_controller(app);
    if (keyboard < 0 || (app->phone_ui && !app->input_state.keyboard_there))
    {
        return;
    }
    char name[BUTTON_GUIDE_NAME_MAX] = {};
    guide_name(app, static_cast<uint32_t>(keyboard), action, true, name);
    std::snprintf(out, out_size, "%s", name);
}

void app_input_driver_key_name(const App* app, InputAction action, char* out, size_t out_size)
{
    out[0] = '\0';
    const ButtonGuide* guide = &app->input_state.button_guide;
    int32_t pad = -1;
    if (guide->driver == ButtonGuideDriver::gamepad && guide->gamepad >= 0 &&
        static_cast<size_t>(guide->gamepad) < app->input.controllers.size())
    {
        pad = guide->gamepad;
    }
    else if (guide->driver != ButtonGuideDriver::keyboard && app->phone_ui && !app->input_state.keyboard_there)
    {
        // A finger on a phone without a keyboard: the pad that can drive the menus, if any.
        for (size_t c = 0; c < app->input.controllers.size() && pad < 0; c++)
        {
            pad = drives_ui(app, static_cast<int32_t>(c)) ? static_cast<int32_t>(c) : -1;
        }
    }
    if (pad < 0)
    {
        app_input_keyboard_key_name(app, action, out, out_size);
        return;
    }
    char name[BUTTON_GUIDE_NAME_MAX] = {};
    guide_name(app, static_cast<uint32_t>(pad), action, false, name);
    std::snprintf(out, out_size, "%s", name);
}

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
    bool preview = app->debug.guide_preview != ButtonGuidePreview::none;
    int32_t pad = physical_gamepad(app);
    bool keyboard_there = !app->phone_ui || app->input_state.keyboard_there;
    // MAP CONTROLLER taking inputs (its grab): the line still shows (Andrés,
    // 2026-12-04: it was empty), its own way (ButtonGuidePlace::mapping).
    bool mapping = top == UiLayer::map_controller && grab_now(app) == UiGrab::mapping;
    // The remapper's REMAP ALL listening (its grab): the line shows too.
    const Remapper* remapper = &app->input_state.remapper;
    bool remapping = top == UiLayer::remapper && remap_wizard_listening(&remapper->wizard);
    bool there = preview || button_guide_there(app->phone_ui, pad >= 0, keyboard_there);
    state->shown = menu && there && settings_get_bool(&app->settings, PICCOLO_BUTTON_GUIDE) &&
                   (grab_now(app) == UiGrab::none || mapping || remapping) && !app->input_state.onscreen_pad.editor.active;
    // (The phone UI, and IMAGE SETTINGS or PARAMETERS on any, keep its place while a control is read: nothing moves.)
    state->strip = menu && there && (app->phone_ui || adjust_panel_up(app)) && settings_get_bool(&app->settings, PICCOLO_BUTTON_GUIDE) &&
                   !app->input_state.onscreen_pad.editor.active;
    int32_t shown_pad = guide->gamepad;
    if (app->phone_ui && (guide->driver == ButtonGuideDriver::mouse || guide->driver == ButtonGuideDriver::none))
    {
        // A finger has no line of its own: the pad that can drive, else the keyboard.
        shown_pad = -1;
        for (size_t c = 0; c < app->input.controllers.size() && shown_pad < 0; c++)
        {
            shown_pad = drives_ui(app, static_cast<int32_t>(c)) ? static_cast<int32_t>(c) : -1;
        }
        state->driver = shown_pad >= 0   ? ButtonGuideDriver::gamepad
                        : keyboard_there ? ButtonGuideDriver::keyboard
                                         : ButtonGuideDriver::none;
    }
    if (pad < 0 && state->driver == ButtonGuideDriver::gamepad && shown_pad >= 0)
    {
        pad = shown_pad;   // a pad that drives the menus counts too, whatever it looks like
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
        guide_play_names(app, false, waiting, state);   // the pad's START only: the keyboard needs no hint
    }
    else if (hint == ButtonGuideHint::resume)
    {
        guide_resume_names(app, keyboard_there, pad, state);
    }
    debug_guide_preview(app, state);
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
                          static_cast<unsigned>(remap_wizard_seconds_left(&remapper->wizard, &app->input, SDL_GetTicks())));
            state->note_ring = remap_wizard_skip_progress(&remapper->wizard, &app->input, SDL_GetTicks());
        }
    }
    else if (top == UiLayer::remapper && remapper->page == RemapperPage::menu && !ui_toolkit_has_popup())
    {
        state->place = ButtonGuidePlace::remapper_menu;
    }
    else if (ui_toolkit_has_popup())
    {
        state->place = ButtonGuidePlace::list_open;
    }
    else if (quick_menu_drawn_here(app) || debug_preview_shows_quick(&app->debug.debug_previews))
    {
        state->place = ButtonGuidePlace::quick_menu;
    }
    else if (top == UiLayer::ports)
    {
        state->place = ButtonGuidePlace::ports;
        state->facts.remap = game_running(app);   // the remapper's wizard needs a game
        // MULTIPORT: Y on the pick (LINK held, a tap to its next copy), as
        // the board does it: on a port or OUT, never a remote pad's (it
        // moves from its own device's DEVICES).
        const PortsView* ports_view = &app->input_state.ports_widget.view;
        int32_t pick_port = 0;
        if (ports_view_picked_column(ports_view, &pick_port) && !ports_view->done_focus)
        {
            const std::vector<PortsViewChip>* chips =
                pick_port >= 0 ? &ports_view->ports[pick_port].chips : &ports_view->out.chips;
            for (size_t i = 0; i < chips->size(); i++)
            {
                const PortsViewChip* chip = &(*chips)[i];
                const InputDevice* device =
                    chip->key < app->input.controllers.size()
                        ? input_devices_find_const(&app->input.devices, app->input.controllers[chip->key].device_id)
                        : nullptr;
                if (chip->key == ports_view->picked && !chip->gone && device != nullptr && !device->game_only)
                {
                    state->facts.link = true;
                    state->facts.adds = chip->adds;
                    state->facts.linked = chip->linked;
                }
            }
        }
        // The grid's cursor: A grabs the chip under it; carrying, A drops it.
        state->facts.carrying = ports_view->grabbed;
        state->facts.grab = ports_view->has_pick && !ports_view->done_focus && !ports_view->grabbed;
        // The cursor on a console card: its chip's word (a dimmed START says nothing).
        bool on_card = ports_view->cursor_free && ports_view->console_focus && !ports_view->done_focus &&
                       ports_view->cursor_port >= 0 && ports_view->cursor_port < static_cast<int32_t>(PORTS_VIEW_MAX_PORTS);
        PortsViewConsole card = on_card ? ports_view->ports[ports_view->cursor_port].console : PortsViewConsole::none;
        state->facts.console_start = card == PortsViewConsole::start;
        state->facts.console_stop = card == PortsViewConsole::owned;
        // GUI: UP held on the pick, where it can change (never the last one out).
        state->facts.gui = !ports_view->done_focus && ports_widget_gui_can_toggle(&app->input_state.ports_widget, &app->input);
        // The keyboard's hold is always SPLIT for itself, whatever is picked
        // (ports_widget_board_update): the word says what the press does.
        if (state->driver == ButtonGuideDriver::keyboard && !ports_view->done_focus)
        {
            state->facts.link = true;
            state->facts.adds = true;
        }
        // A finger or the mouse: where to tap (r2a046).
        bool picked = app->input_state.ports_widget.view.has_pick;
        std::snprintf(state->note, sizeof(state->note), "%s",
                      piccolo_text(&app->strings, picked ? Str::ports_tap_new_port : Str::ports_tap_device));
    }
    else if (top == UiLayer::screen_manager)
    {
        // PORT MANAGER's line: its arrows (UP / DOWN upright, where the cards
        // are rows), ACCEPT, QUICK SWITCH and its close; a finger or the mouse: where to tap.
        state->place = ButtonGuidePlace::screen_manager;
        float screen_width = 0.0f;
        float screen_height = 0.0f;
        ui_toolkit_screen_size(&screen_width, &screen_height);
        state->facts.rows = screen_height > screen_width;
        std::snprintf(state->note, sizeof(state->note), "%s", piccolo_text(&app->strings, Str::screen_manager_tap));
    }
    else if (adjust_panel_up(app))
    {
        state->place = ButtonGuidePlace::adjust_panel;
        state->facts.original = true;   // ALTERNATE held: HIDE, the panel away (the split always shows)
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
    // menu bar, the phone's ☰ from HOME, SHARE's mark.
    bool bar = state->place == ButtonGuidePlace::menu_bar || state->place == ButtonGuidePlace::menu_bar_game;
    if (bar && top == UiLayer::main_menu)
    {
        state->facts.alternate = true;
        state->facts.alternate_word = ButtonGuideWord::menu;
    }
    else if (top == UiLayer::share && state->place == ButtonGuidePlace::window)
    {
        state->facts.alternate = true;
        state->facts.alternate_word = ButtonGuideWord::actions;
    }
    else if (alternate_filters(app) && state->place == ButtonGuidePlace::window)
    {
        state->facts.alternate = true;
        state->facts.alternate_word = ButtonGuideWord::filter;
    }
    state->facts.home = app->phone_ui;
    state->facts.row = app->phone_ui && app->input_state.mobile_home.row_focused;
    state->facts.no_shader = state->place == ButtonGuidePlace::quick_menu && quick_menu_drawn_here(app) &&
                             app->modes.quick_menu.preset_focused;
    state->facts.page_up = ui_top_has_page(app);
    state->facts.opens = top == UiLayer::choose_folder && app->settings_state.picker.folder_focused;
    state->facts.tabs = ui_top_has_tabs(app) || (top == UiLayer::share && app->share.file_manager_window.one_list);
    state->facts.over = app->ui.count > 1;
    // PORT MANAGER reads its own CANCEL hold (ports_widget_board_update).
    uint64_t back_since_ms = top == UiLayer::ports ? app->input_state.ports_widget.back_since_ms : app->input_state.ui_back_since_ms;
    if (top == UiLayer::ports && back_since_ms != 0)
    {
        uint64_t close_ms = piccolo_settings_close_ms(&app->settings);
        state->held = static_cast<float>(SDL_GetTicks() - back_since_ms) / static_cast<float>(close_ms);
        state->held = state->held < 0.01f ? 0.01f : state->held > 1.0f ? 1.0f : state->held;
    }
    else if (app->input_state.ui_back_since_ms != 0 && !app->input_state.ui_back_done)
    {
        uint64_t close_ms = piccolo_settings_close_ms(&app->settings);   // HOLD TO CLOSE WINDOW, as drive_ui_with_gamepads
        state->held = static_cast<float>(SDL_GetTicks() - app->input_state.ui_back_since_ms) / static_cast<float>(close_ms);
        state->held = state->held < 0.01f ? 0.01f : state->held > 1.0f ? 1.0f : state->held;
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
        // UP held for GUI: its own ring.
        const std::vector<InputTapHold>* gui_buttons = &app->input_state.ports_widget.gui_buttons;
        for (size_t c = 0; c < gui_buttons->size(); c++)
        {
            const InputTapHold* gui = &(*gui_buttons)[c];
            if (gui->down && !gui->hold.fired && gui->hold.since_ms != 0 && SDL_GetTicks() >= gui->hold.since_ms)
            {
                float done = static_cast<float>(SDL_GetTicks() - gui->hold.since_ms) / static_cast<float>(INPUT_LONG_PRESS_MS);
                done = done < 0.01f ? 0.01f : (done > 1.0f ? 1.0f : done);
                state->gui_held = done > state->gui_held ? done : state->gui_held;
            }
        }
        // LINK's button (Y; the keyboard's SPLIT) held: its own ring.
        for (const InputTapHold& link : app->input_state.ports_widget.link_buttons)
        {
            if (link.down && !link.hold.fired && link.hold.since_ms != 0 && SDL_GetTicks() >= link.hold.since_ms)
            {
                float done = static_cast<float>(SDL_GetTicks() - link.hold.since_ms) / static_cast<float>(INPUT_LONG_PRESS_MS);
                done = done < 0.01f ? 0.01f : (done > 1.0f ? 1.0f : done);
                state->link_held = done > state->link_held ? done : state->link_held;
            }
        }
        const std::vector<InputHold>* holds = &app->input_state.ports_widget.remap_holds;
        for (size_t c = 0; c < holds->size(); c++)
        {
            const InputHold* hold = &(*holds)[c];
            if (hold->since_ms != 0 && !hold->fired)
            {
                float done = static_cast<float>(SDL_GetTicks() - hold->since_ms) / static_cast<float>(INPUT_LONG_PRESS_MS);
                done = done < 0.01f ? 0.01f : (done > 1.0f ? 1.0f : done);
                state->remap_held = done > state->remap_held ? done : state->remap_held;
            }
        }
    }
    bool keyboard = state->driver == ButtonGuideDriver::keyboard;
    int32_t controller = keyboard ? keyboard_controller(app) : shown_pad;
    if (app->debug.guide_preview != ButtonGuidePreview::none || controller < 0 || state->driver == ButtonGuideDriver::mouse ||
        static_cast<size_t>(controller) >= app->input.controllers.size())
    {
        return;
    }
    uint32_t index = static_cast<uint32_t>(controller);
    state->retropad = !keyboard && input_window_retropad_names(&app->input, &app->input_state.input_sdl, &app->files.layouts, index);
    guide_name(app, index, InputAction::ui_accept, keyboard, state->names.accept);
    guide_name(app, index, InputAction::ui_back, keyboard, state->names.back);
    guide_name(app, index, InputAction::ui_page_left, keyboard, state->names.page_left);
    guide_name(app, index, InputAction::ui_page_right, keyboard, state->names.page_right);
    guide_name(app, index, InputAction::ui_alternate, keyboard, state->names.original);
    guide_name(app, index, InputAction::ui_reset, keyboard, state->names.reset);
    guide_name(app, index, InputAction::hotkey_remap, keyboard, state->names.remap);
    // The face buttons' colors (r2a074): a gamepad's A / B / X / Y.
    if (!keyboard)
    {
        const ButtonGuideFace faces[5] = {ButtonGuideFace::none, ButtonGuideFace::a, ButtonGuideFace::b, ButtonGuideFace::x,
                                          ButtonGuideFace::y};
        state->names.accept_face = faces[input_window_action_face(&app->input, index, InputAction::ui_accept)];
        state->names.back_face = faces[input_window_action_face(&app->input, index, InputAction::ui_back)];
        state->names.original_face = faces[input_window_action_face(&app->input, index, InputAction::ui_alternate)];
        state->names.reset_face = faces[input_window_action_face(&app->input, index, InputAction::ui_reset)];
    }
}

// --- The controllers, once per loop -----------------------------------------

// Is a connected gamepad (local or remote) on any port?
bool gamepad_on_a_port(const App* app)
{
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device != nullptr && device->connected && device->kind == InputDeviceKind::gamepad &&
            input_controller_port(&app->input, static_cast<uint32_t>(c)) != INPUT_NO_PORT)
        {
            return true;
        }
    }
    return false;
}

// PAUSE WHEN CONTROLLERS DISCONNECT: notes whether a local gamepad played
// last (a RetroPad input held in the game), or something that never
// disconnects that way: the keyboard, a mouse, a device's pad over the
// network, the on-screen pad (ui_derive's CONTROLLERS cause).
static void follow_what_plays(App* app)
{
    uint32_t pad_actions = static_cast<uint32_t>(InputAction::pad_turbo);   // the RetroPad's buttons and sticks
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputController* controller = &app->input.controllers[c];
        if (controller->layer != InputLayer::game)
        {
            continue;
        }
        bool playing = false;
        for (uint32_t a = 0; a < pad_actions && !playing; a++)
        {
            playing = controller->held_last[a];
        }
        const InputDevice* device = input_devices_find_const(&app->input.devices, controller->device_id);
        if (playing && device != nullptr)
        {
            app->game.played_with_gamepad = device->kind == InputDeviceKind::gamepad && !device->game_only && !device->retropad;
        }
    }
}

// The remote pads' ping in the ports' tabs and DEVICES: read from the
// network (ENet's round trip) twice a second while they show.
constexpr uint64_t PORT_PING_EVERY_MS = 500;

static void update_port_pings(App* app)
{
    uint64_t now = SDL_GetTicks();
    if (!ports_widget_showing(&app->input_state.ports_widget) || !app->net.running || now - app->input_state.ports_ping_ms < PORT_PING_EVERY_MS)
    {
        return;
    }
    app->input_state.ports_ping_ms = now;
    bool known[NET_MAX_PEERS] = {};
    uint32_t ping_ms[NET_MAX_PEERS] = {};
    net_service_lock(&app->net_service);
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        NetLinkStats stats;
        known[peer] = net_access_peer_stats(&app->net_service.access, peer, &stats);
        ping_ms[peer] = stats.round_trip_ms;
    }
    net_service_unlock(&app->net_service);
    ports_widget_set_pings(&app->input_state.ports_widget, &app->input, &app->net.input_net, known, ping_ms);
}

// A controller layout by its shown name (touch_pad_style keeps the name),
// or nullptr (RETROPAD, AUTO's "" or a layout that's gone: the RetroPad).
const InputLayout* find_layout_by_name(const InputLayouts* layouts, const char* name)
{
    for (size_t i = 0; name[0] != '\0' && i < layouts->layouts.size(); i++)
    {
        if (layouts->layouts[i].name == name)
        {
            return &layouts->layouts[i];
        }
    }
    return nullptr;
}

// STYLE's AUTO ("", the default): the layout listing the running game's
// extension (layouts/*.cfg extensions =; "Game.sfc", or the file inside an
// archive, "snes.7z#USA/Game.sfc"), or nullptr (the RetroPad).
const InputLayout* auto_layout(const App* app)
{
    if (!core_session_running(&app->session))
    {
        return nullptr;
    }
    std::string path = !app->files.marker_content_path.empty() ? app->files.marker_content_path : app->session.host->content_path;
    size_t cut = path.find_last_of("/\\#");
    std::string file = cut == std::string::npos ? path : path.substr(cut + 1);
    size_t dot = file.find_last_of('.');
    if (dot == std::string::npos)
    {
        return nullptr;
    }
    std::string extension = file.substr(dot + 1);
    for (size_t i = 0; i < extension.size(); i++)
    {
        extension[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(extension[i])));
    }
    return input_layouts_for_extension(&app->files.layouts, extension.c_str());
}

// --- GAME FOCUS (the keyboard's) ---------------------------------------------

// The core asks for a keyboard: its keyboard callback, or a keyboard on a port.
static bool core_wants_keyboard(const App* app)
{
    const LibretroHost* host = app->session.host;
    if (host->keyboard_callback != nullptr)
    {
        return true;
    }
    for (unsigned port = 0; port < LIBRETRO_MAX_PORTS; port++)
    {
        if ((host->port_devices[port] & RETRO_DEVICE_MASK) == RETRO_DEVICE_KEYBOARD)
        {
            return true;
        }
    }
    return false;
}

static void set_game_focus(App* app, bool on)
{
    if (app->input_state.game_focus == on)
    {
        return;
    }
    app->input_state.game_focus = on;
    set_status(app, piccolo_text(&app->strings, on ? Str::status_game_focus_on : Str::status_game_focus_off));
}

// On by itself as the core starts asking for a keyboard, off as it stops;
// off without a word when the game closes.
static void follow_game_focus(App* app)
{
    AppInputState* state = &app->input_state;
    if (!game_running(app))
    {
        state->game_focus = false;
        state->game_focus_wanted = false;
        return;
    }
    bool wanted = core_wants_keyboard(app);
    if (wanted != state->game_focus_wanted)
    {
        state->game_focus_wanted = wanted;
        set_game_focus(app, wanted);
    }
}

// GAME FOCUS is on and the game has the keyboard: every key is the game's.
static bool game_focus_now(const App* app)
{
    return app->input_state.game_focus && game_has_keyboard(app);
}

// Once per loop, after the events: what the controllers say (ports,
// hotkeys), handed to the core session before it runs frames.
void app_update_input(App* app)
{
    // The mode first (windows that opened or closed themselves, widgets,
    // grabs), then what it means for the router.
    if (!game_running(app))
    {
        ui_game_stopped(&app->ui);
    }
    ui_sync_windows(app);
    ui_follow_grabs(app);
    app->ui_derived = app_derive(app);
    bool ui_up = app->ui_derived.interface_layer;
    piccolo_settings_input(&app->settings, &app->input.settings);   // SETTINGS > INPUT, per core / game too
    app->input.settings.ui_active = ui_up;   // the INTERFACE layer: the core gets no input
    app->input.settings.keyboard_hotkeys_free = app->ui_derived.keyboard_hotkeys_free;   // MAIN MENU: no Shift
    follow_game_focus(app);
    app->input.settings.keyboard_game_focus = game_focus_now(app);
    text_input_set_osk(&app->shell.text_input, piccolo_settings_osk(&app->settings) ? TextInputOsk::on : TextInputOsk::off);
    // The core and the device on each port: a controller's bindings for them.
    app->input.core_name = game_running(app) ? app->game.core_name : "";
    app->input.game_name = game_running(app) ? app->game.game_name : "";   // a game's own remaps
    for (unsigned port = 0; port < LIBRETRO_MAX_PORTS; port++)
    {
        app->input.port_devices[port] = app->session.host->port_devices[port];
    }
    // The touch gamepad: a controller while SHOW allows it; what its parts
    // hold (played in onscreen_pad_update) goes to the router while a game plays.
    OnscreenPadShow show = static_cast<OnscreenPadShow>(piccolo_settings_touch_pad(&app->settings));
    // Never in the browser: the page has its own (web_pad.h), with a button of its own to show it.
    bool onscreen_on = onscreen_pad_enabled(&app->input_state.onscreen_pad, show) && !PICCOLO_BROWSER;
    // A finger or the mouse held on a HUD card with an action holds it as its
    // button would (hud_action.h), in GAME; the card takes that finger before the pad.
    app->input_state.hud_finger = 0;
    app->picture.fps_search_held = false;
    app->picture.fps_level_held = false;
    app->picture.fps_drag.held = false;
    if (ui_top(&app->ui) == UiLayer::none)
    {
        float block = static_cast<float>(app->hud_scale > 0 ? app->hud_scale : 1);   // HUD SIZE's
        app->input_state.hud_finger = hud_view_finger_hold(&app->picture.hud, &app->picture.hud_area,
                                                           &app->input_state.onscreen_pad.fingers, block);
        if (menu_button_update(&app->input_state.menu_button, &app->input_state.onscreen_pad))
        {
            app_open_quick_menu(app);
        }
        statistics_fingers_update(app);
    }
    uint32_t remap_finger = app->input_state.hud_finger - HUD_PRESS_REMAP;
    app->input_state.remap_prompt.finger_card = app->input_state.hud_finger >= HUD_PRESS_REMAP ? static_cast<int32_t>(remap_finger) : -1;
    app_overlay_update(app);
    onscreen_pad_update(&app->input_state.onscreen_pad, &app->input_state.touch_device, &app->input, onscreen_on, show,
                        app->ui_derived.overlay_active);
    // MAP CONTROLLER holds one controller: the others drive its buttons.
    app->input.suspended_device = 0;
    for (size_t d = 0; app->input.suspended_one && d < app->input.devices.devices.size(); d++)
    {
        uint32_t id = app->input.devices.devices[d].id;
        uint32_t joystick = input_sdl_joystick_of(&app->input_state.input_sdl, id);
        if (joystick != 0 && joystick == app->input_state.map_window.joystick_id)
        {
            app->input.suspended_device = id;
        }
    }
    InputFrame frame = {};
    input_update(&app->input, SDL_GetTicks(), &frame);
    app_overlay_merge(app, &frame);   // the touch gamepad's loose buttons and menus
    if (rewind_measuring(app))
    {
        frame = InputFrame{};   // MEASURE AGAIN: no input is taken
    }
    follow_ui_driver(app, &frame);
    app_link_ui_start(app, &frame, ui_up);   // START on a link console's port: its choice
    // A join by START: the keyboard, the mouse and the touch pad sit on port 1 from the start without one.
    app->input_state.someone_joined = app->input_state.someone_joined || frame.joined_port != INPUT_NO_PORT;
    offer_mapping(app, &frame);
    update_cursors(app, &frame, ui_up);
    if (frame.profiles_changed && !app->files.input_config_path.empty())
    {
        save_input_config(app);   // a turbo's speed, by taps (in the game)
    }
    // Joins and disconnects: the ports' tabs show them (no status line); logged.
    char message[300] = {};
    if (frame.joined_port != INPUT_NO_PORT && frame.joined_controller >= 0)
    {
        std::snprintf(message, sizeof(message), piccolo_text(&app->strings, Str::input_joined),
                      input_controller_label(&app->input, static_cast<uint32_t>(frame.joined_controller)).c_str(), frame.joined_port + 1);
        SDL_Log("%s", message);
    }
    if (frame.left_port != INPUT_NO_PORT && frame.left_controller >= 0)
    {
        std::snprintf(message, sizeof(message), piccolo_text(&app->strings, Str::input_left),
                      input_controller_label(&app->input, static_cast<uint32_t>(frame.left_controller)).c_str(), frame.left_port + 1);
        SDL_Log("%s", message);
        // The ports' tabs show who left; the game goes on (joining again is
        // just START). Only when that was the last gamepad and nobody was
        // playing with the keyboard or the on-screen pad (played_with_gamepad)
        // does it pause (the setting) and CONTROLS (the ports' board) open,
        // where a controller joins again (Andrés, testing round 3; no message).
        // (ui_derive's CONTROLLERS cause; it lifts by itself when one is back.)
        // During a game only the card (Andrés, 2026-12-04): PORT MANAGER no
        // longer opens by itself; the pause (the setting) stays.
        RemapperEventRule rule = remapper_controller_event(&app->input_state.remapper, game_running(app),
                                                           static_cast<uint32_t>(frame.left_controller));
        if (game_running(app) && settings_get_bool(&app->settings, PICCOLO_PAUSE_ON_DISCONNECT) &&
            app->game.played_with_gamepad && !gamepad_on_a_port(app))
        {
            SDL_Log("Paused: the last gamepad playing went away");
            if (rule.may_open && ui_top(&app->ui) == UiLayer::none && app->input_state.ports_widget.port_count > 0)
            {
                app_open_widget(app, UiLayer::ports);
            }
        }
    }
    follow_what_plays(app);
    // The ports' tabs and DEVICES: its moves first (each controller reads
    // its own buttons), then who is where.
    bool board_was_open = ui_top(&app->ui) == UiLayer::ports;
    app_link_ui_ports(app);   // each port's console card (the link cable), before the board reads the pads
    if (board_was_open)
    {
        ports_widget_board_update(&app->input_state.ports_widget, &app->input, SDL_GetTicks(), piccolo_settings_close_ms(&app->settings));
    }
    else if (app->input_state.ports_widget.open)
    {
        ports_widget_follow_buttons(&app->input_state.ports_widget, &app->input);   // covered (the remapper over it)
    }
    // Without a game, the PORTS setting's: a pad joining at the menu (START)
    // makes the tabs rise too, as in a game (Andrés: that's what shows a join).
    uint32_t shown_ports = game_running(app) ? piccolo_settings_ports(&app->settings, app->session.host->input_info.port_count)
                                             : piccolo_settings_ports(&app->settings, 0);
    // A link console's port (console N on port N at first): shown even when the core has fewer ports.
    uint32_t second_ports = app_second_ports(app);
    // With a cable (EXPERIMENTAL FEATURES), as many ports as it has consoles:
    // a one-port core (a GBA) still shows PORT 2, where a pad starts GBA 2.
    uint32_t cable_ports = app_second_max_consoles(app);
    second_ports = second_ports < cable_ports ? cable_ports : second_ports;
    shown_ports = shown_ports < second_ports ? second_ports : shown_ports;
    // (While the remapper is open, other controllers' joins and leaves show no card.)
    bool quiet = remapper_open_now(&app->input_state.remapper);
    ports_widget_update(&app->input_state.ports_widget, &app->input, &app->net.input_net, &frame, shown_ports, quiet, SDL_GetTicks());
    if (app->input_state.ports_widget.held_closed)
    {
        app->input_state.ports_widget.held_closed = false;
        ui_hold_back(app);   // CANCEL held: to the game
    }
    app_link_ui_follow(app);   // a console card pressed: the choice, STOP
    // HOLD START TO REMAP: its cards watch REMAP held (in GAME); holding it
    // opens the remapper widget for that controller (Andrés, 2026-12-02).
    RemapPromptResult remap = remap_prompt_update(&app->input_state.remap_prompt, &app->input, game_running(app),
                                                  ui_top(&app->ui) == UiLayer::none, app->remote.headless.on, SDL_GetTicks());
    if (remap.save && !app->files.input_config_path.empty())
    {
        save_input_config(app);   // a RetroPad remembered as decided
    }
    if (remap.open_remap)
    {
        app_open_remapper(app, remap.port, remap.controller, false);
    }
    // The link cable's HOLD START card: P1 holding START opens LINK CABLE.
    app_link_ui_request(app);
    // PORT MANAGER: a controller holding START opens the remapper for itself.
    if (app->input_state.ports_widget.wizard_controller >= 0)
    {
        uint32_t controller = static_cast<uint32_t>(app->input_state.ports_widget.wizard_controller);
        int32_t port = app->input_state.ports_widget.wizard_port;   // (the picked copy's, MULTIPORT)
        app->input_state.ports_widget.wizard_controller = -1;
        app->input_state.ports_widget.wizard_port = -1;
        if (port >= 0)
        {
            app_open_remapper(app, static_cast<uint32_t>(port), controller, false);
        }
    }
    // PORT MANAGER's SPLIT (the keyboard's LINK): one more player on that
    // keyboard, on the next empty port; no window opens (REMAP gives it
    // keys, Andrés 2026-12-16).
    if (app->input_state.ports_widget.split)
    {
        app->input_state.ports_widget.split = false;
        uint32_t controller = input_window_split(&app->input, app->input_state.ports_widget.split_device);
        if (controller != UINT32_MAX)
        {
            ports_widget_place_split(&app->input_state.ports_widget, &app->input, controller);
            if (!app->files.input_config_path.empty())
            {
                save_input_config(app);
            }
        }
    }
    // The remapper widget: REMAP ALL reads its controllers itself (the
    // listening, the UI actions), so the pads don't drive the menus then; its
    // other pages are standard navigation. What it writes goes to input.cfg.
    Remapper* remapper = &app->input_state.remapper;
    bool remapper_top = ui_top(&app->ui) == UiLayer::remapper;
    bool wizard_was_open = remapper_top && remapper->page == RemapperPage::wizard;
    if (remapper_top)
    {
        remapper_update(remapper, &app->input, SDL_GetTicks(), piccolo_settings_close_ms(&app->settings));
    }
    remap_trip(app, remapper_top);
    if (remapper->dirty || app->input_state.remapper_config.input_dirty)
    {
        remapper->dirty = false;
        app->input_state.remapper_config.input_dirty = false;
        if (!app->files.input_config_path.empty())
        {
            save_input_config(app);
        }
    }
    // A pairing request's card (in GAME): START held opens its window (the
    // game pauses then, as for a request that opens it by itself).
    if (pair_window_hold_accept(&app->share.pair_window, &app->share.pairing, pair_request_in_game(app),
                                pair_accept_held(app) || app->input_state.hud_finger == HUD_PRESS_PAIR, SDL_GetTicks()))
    {
        SDL_Log("Network: pairing request accepted from the game: its window opens");
    }
    // The debug window's fake request card: the same hold, nothing accepted.
    debug_preview_hold_request(&app->debug.debug_previews, game_has_keyboard(app),
                               pair_accept_held(app) || app->input_state.hud_finger == HUD_PRESS_PAIR, SDL_GetTicks());
    update_port_pings(app);
    // Escape on the DVR opened over a menu: back to that menu (Andrés,
    // 2026-12-21: PORT MANAGER's DVR); over the game, to the game as before.
    uint32_t escape = static_cast<uint32_t>(InputAction::ui_back);
    if (frame.keyboard_pressed[escape] && ui_up)
    {
        app->input_state.escape_since_ms = SDL_GetTicks();   // a hold starts, whatever the tap does
    }
    if (ui_top(&app->ui) == UiLayer::dvr && app->ui.count > 1 && app->game.dvr.open && !app->game.dvr.asking &&
        frame.keyboard_pressed[escape])
    {
        app_close_to_under(app, UiLayer::dvr);   // BACK TO NOW
        frame.keyboard_pressed[escape] = false;   // (this press is done)
    }
    // The DVR reads its buttons itself (before the hotkeys: the one that
    // opens it doesn't act in it the same frame).
    bool dvr_was_open = ui_top(&app->ui) == UiLayer::dvr;
    bool asking = app->game.dvr.asking;   // (its question, before this frame's buttons)
    uint64_t played_from_ms =
        dvr_was_open || !app->game.dvr.open ? dvr_widget_update(&app->game.dvr, &app->game.rewind, &frame, SDL_GetTicks()) : 0;
    if (played_from_ms != 0)
    {
        app->game.played_from_ms = played_from_ms;
    }
    if (!asking && app->game.dvr.asking)
    {
        input_hold_until_released(&app->input);   // the button that asked doesn't answer (the toolkit's keys stay down)
    }
    app_handle_hotkeys(app, &frame);
    // DEVICES reads the pads itself: they don't drive the menus meanwhile, and
    // its BACK (Escape too) only closes it. The DVR the same.
    UiLayer top = ui_top(&app->ui);
    bool board = board_was_open || dvr_was_open || wizard_was_open || top == UiLayer::ports || top == UiLayer::dvr ||
                 (top == UiLayer::remapper && remapper->page == RemapperPage::wizard);
    drive_ui_with_gamepads(app, &frame, ui_up && (!board || asking));   // the DVR's question is the toolkit's
    // Escape in the UI: a tap goes back a page (an open list or popup is the
    // toolkit's: it closes on the same key); held, back to the game (Andrés,
    // 2026-12-21).
    uint32_t back_index = static_cast<uint32_t>(InputAction::ui_back);
    // (The wizard reads its own BACK; a field being typed in takes Escape.)
    if (frame.keyboard_pressed[back_index] && !board_was_open && !dvr_was_open && !wizard_was_open &&
        !ui_toolkit_has_popup() && !ui_toolkit_wants_text())
    {
        ui_do_back(app);
    }
    if (!frame.held[back_index])
    {
        app->input_state.escape_since_ms = 0;
    }
    else if (app->input_state.escape_since_ms != 0 &&
             SDL_GetTicks() - app->input_state.escape_since_ms >= piccolo_settings_close_ms(&app->settings))
    {
        app->input_state.escape_since_ms = 0;   // once per hold
        if (game_running(app))
        {
            ui_hold_back(app);   // (no game: the tap's step is all)
        }
    }
    // PAGE LEFT / RIGHT change tabs (not while typing in a field).
    int page = 0;
    if (ui_up && !ui_toolkit_wants_text())
    {
        page = frame.pressed[static_cast<uint32_t>(InputAction::ui_page_right)] ? 1
             : frame.pressed[static_cast<uint32_t>(InputAction::ui_page_left)]  ? -1 : 0;
    }
    // SCREEN MANAGER: PAGE LEFT / RIGHT are QUICK SWITCH's (Page Up / Page Down), the primary view back and on.
    if (page != 0 && ui_top(&app->ui) == UiLayer::screen_manager)
    {
        app_views_quick_switch(app, page);
        page = 0;
    }
    ui_toolkit_page_request(page);
    core_session_set_pads(&app->session, frame.pad_buttons, frame.analog);
    bool net_fast_forward = false;
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        net_fast_forward = net_fast_forward || app->remote.fast_forward[i];
    }
    app->session.fast_forward_held =
        game_running(app) && (frame.held[static_cast<uint32_t>(InputAction::hotkey_fast_forward)] || net_fast_forward);
    if (app->session.host != nullptr)
    {
        input_sdl_rumble(&app->input_state.input_sdl, &app->input, app->session.host->rumble, LIBRETRO_MAX_PORTS);
    }
}

// --- Events -----------------------------------------------------------------

bool app_hud_touch(const App* app)
{
    ButtonGuideDriver driver = app->input_state.button_guide.driver;
    return app->input_state.onscreen_pad.touch_screen && driver != ButtonGuideDriver::gamepad && driver != ButtonGuideDriver::keyboard;
}

void app_handle_events(App* app)
{
    SDL_Event event;
    if (app->phone_ui && SDL_GetTicks() >= app->input_state.keyboard_asked_ms)
    {
        app->input_state.keyboard_asked_ms = SDL_GetTicks() + GUIDE_KEYBOARD_MS;
        app->input_state.keyboard_there = piccolo_window_has_keyboard();
    }
    while (SDL_PollEvent(&event))
    {
        debug_ui_zoom_event(&event);   // --resolution: the pointer in the zoomed screen's pixels
        if (is_input(&event))
        {
            app->input_state.last_input_ms = SDL_GetTicks();
        }
        // A link dropped on the window, or Android's (PiccoloActivity hands a
        // link to the running app as a dropped file).
        if ((event.type == SDL_EVENT_DROP_TEXT || event.type == SDL_EVENT_DROP_FILE) && event.drop.data != nullptr)
        {
            app_links_push(&app->links, event.drop.data);
        }
        // The keyboard's Escape always cancels an input grab (SET, MAP
        // CONTROLLER, the macro recorder), before anything else sees it:
        // the router is off or reading raw controls meanwhile.
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE && grab_now(app) != UiGrab::none)
        {
            SDL_Log("Escape: input grab cancelled");
            cancel_grabs(app);
            continue;
        }
        // Android's back button is the app's, before a core that has the keyboard.
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_AC_BACK)
        {
            if (!event.key.repeat)
            {
                SDL_Log("Back button");   // (a gamepad's too, while a menu is up: PiccoloActivity)
                app_back_button(app);
            }
            continue;
        }
        if (event.type == SDL_EVENT_KEY_UP && event.key.scancode == SDL_SCANCODE_AC_BACK)
        {
            continue;
        }
        // GAME FOCUS's key, Scroll Lock: never the game's (nor the router's,
        // unless a binding waits for a key); turns it on and off while the game
        // has the keyboard.
        bool scroll_lock = (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) &&
                           event.key.scancode == SDL_SCANCODE_SCROLLLOCK;
        if (scroll_lock && grab_now(app) == UiGrab::none)
        {
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && game_has_keyboard(app))
            {
                set_game_focus(app, !app->input_state.game_focus);
            }
            continue;
        }
        if (core_session_handle_event(&app->session, &app->shell, &event, game_has_keyboard(app)))
        {
            continue;
        }
        // While INPUT waits for a key (SET), keys are the binding's, not the menus'.
        bool key_event = event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_TEXT_INPUT;
        if (!(key_event && (app->input_state.bind_capture.active || app->modes.remap_capture.active || rewind_measuring(app))))
        {
            app_shell_process_event(&app->shell, &event);
        }
        input_sdl_handle_event(&app->input_state.input_sdl, &app->input, &event);
        float screen_width = 0.0f;
        float screen_height = 0.0f;
        ui_toolkit_screen_size(&screen_width, &screen_height);
        onscreen_pad_event(&app->input_state.onscreen_pad, &event, screen_width, screen_height);

        if ((event.type == SDL_EVENT_AUDIO_DEVICE_ADDED || event.type == SDL_EVENT_AUDIO_DEVICE_REMOVED) &&
            !event.adevice.recording)
        {
            refresh_audio_devices(app);
        }
        if (event.type == SDL_EVENT_QUIT)
        {
            app->running = false;
        }
        // Android: the BACKGROUND pause cause (SDL keeps running a little while
        // the app is behind another one).
        // The device turned (Android's sensor; no such event on the
        // desktop): on the phone UI in a game, a ROTATE chip for a few
        // seconds if the window no longer matches.
        if (event.type == SDL_EVENT_DISPLAY_ORIENTATION && event.display.data1 != SDL_ORIENTATION_UNKNOWN)
        {
            bool upright = event.display.data1 == SDL_ORIENTATION_PORTRAIT ||
                           event.display.data1 == SDL_ORIENTATION_PORTRAIT_FLIPPED;
            float width = 0.0f;
            float height = 0.0f;
            ui_toolkit_screen_size(&width, &height);
            rotate_widget_device_turned(&app->input_state.rotate_widget, upright, height > width,
                                        app->phone_ui && game_has_keyboard(app), SDL_GetTicks());
        }
        if (event.type == SDL_EVENT_DID_ENTER_BACKGROUND)
        {
            app->game.android_background = true;
            if (game_running(app))
            {
                // Android may kill piccolo back there without a quit: the
                // game saved, and that end counts as a proper one (no SAFE
                // START, the AUTO state loads next time).
                save_state_on_exit(app);
                remove_running_marker(app);
            }
        }
        if (event.type == SDL_EVENT_WILL_ENTER_FOREGROUND || event.type == SDL_EVENT_DID_ENTER_FOREGROUND)
        {
            if (app->game.android_background && game_running(app))
            {
                write_running_marker(app);   // running again
            }
            app->game.android_background = false;
        }
        if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED || event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
        {
            app->window_focused = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
        }
        if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(app->shell.window))
        {
            app->running = false;
        }
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !game_focus_now(app))   // GAME FOCUS: the game's keys
        {
            switch (rewind_measuring(app) ? SDLK_UNKNOWN : event.key.key)
            {
                case SDLK_F11:
                    toggle_fullscreen(app);
                    break;
                case SDLK_F12:
                    if (app->testing)
                    {
                        app_next_theme(app);   // TESTING AID (--testing; Andrés, 2026-12-05): the next built-in theme
                    }
                    break;
                case SDLK_RETURN:
                    if (event.key.mod & SDL_KMOD_ALT)
                    {
                        toggle_fullscreen(app);
                    }
                    break;
                default:
                    break;
            }
        }
    }
}

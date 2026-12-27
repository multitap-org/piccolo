// Input, once per loop: the hotkeys, gamepads driving the UI, what the
// controllers say to the core session, and SDL's events.

#include "app_input.h"
#include "android_activity.h"
#include "app_overlay.h"
#include "debug_ui.h"   // debug_ui_zoom_event

#include "app.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "app_links.h"
#include "app_shell.h"
#include "continue_panel.h"
#include "core_config_window.h"
#include "core_session.h"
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
#include "platform.h"
#include "settings_ui.h"
#include "settings.h"
#include "text_input.h"
#include "ui_mode.h"

#include "app_button_guide.h"
#include "app_continue.h"
#include "app_files.h"
#include "app_game.h"
#include "app_menus.h"
#include "app_pair.h"
#include "app_picture.h"
#include "app_remapper.h"
#include "app_screenshots.h"
#include "app_settings.h"
#include "app_share.h"
#include "app_states.h"
#include "app_statistics.h"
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
        other = other || (frame->pressed[a] && action != InputAction::hotkey_rewind &&
                          action != InputAction::hotkey_fast_forward && action != InputAction::hotkey_slow_motion);
    }
    bool held = frame->held[static_cast<uint32_t>(InputAction::hotkey_rewind)] && game_has_keyboard(app) && !other;
    if (app_second_rewind_off(app))
    {
        // Linked: no rewind and no DVR (the game can't go back alone).
        if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_rewind)] && game_has_keyboard(app))
        {
            app_second_refuse_rewind(app);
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

// The hotkeys of this frame (input_bindings: the keyboard's F2 / F3 /
// F4 / Escape, or HOTKEY ENABLE + a button on a gamepad; the keyboard's
// without Shift in MAIN MENU).
static void app_handle_hotkeys(App* app, const InputFrame* frame)
{
    handle_rewind(app, frame);
    // One menu key (Andrés, 2026-12-06 and 2026-12-21): MENU opens the menu
    // that fits (QUICK MENU had a hotkey of its own before).
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_menu)])
    {
        if (app->remote.headless_noise)
        {
            app->remote.headless.back_asked = true;   // white noise: MENU brings the game back here first
        }
        else
        {
            app_menu_key(app);
        }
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
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_slots)])
    {
        app_toggle_widget(app, UiLayer::slots);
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
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_session)] && game_running(app))
    {
        session_widget_show(&app->input_state.session_widget, SDL_GetTicks());
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_statistics)] && game_running(app))
    {
        statistics_hotkey(app);
    }
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_touch_controls)] && game_running(app))
    {
        app_show_touch_controls(app, !touch_device_visible(&app->input_state.touch_device), false);
    }
    // (Not a letter typed in a text field.)
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_fullscreen)] && !ui_toolkit_wants_text())
    {
        toggle_fullscreen(app);
    }
    // RESET (testing round 3; nothing bound by default): the core's own reset.
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_reset)])
    {
        soft_reset(app);
    }
    // PAUSE: the player's own pause; what's up stays up.
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_pause)] && game_running(app))
    {
        toggle_user_pause(app);
    }
}

// --- Gamepads in the UI -----------------------------------------------------

// Gamepads drive the menus and dialogs as the keyboard does: their
// interface actions become the toolkit's move and activate keys; BACK
// closes an open list or popup, otherwise the topmost window (as Escape).
struct UiKey
{
    InputAction action;
    UiNavKey    key;
};

static const UiKey UI_KEYS[UI_KEY_COUNT] = {
    {InputAction::ui_up, UiNavKey::up},
    {InputAction::ui_down, UiNavKey::down},
    {InputAction::ui_left, UiNavKey::left},
    {InputAction::ui_right, UiNavKey::right},
    {InputAction::ui_accept, UiNavKey::accept},
};

void app_input_release_ui_keys(App* app)
{
    for (size_t i = 0; i < UI_KEY_COUNT; i++)
    {
        if (app->input_state.ui_keys_down[i])
        {
            ui_toolkit_nav_key(UI_KEYS[i].key, false);
            app->input_state.ui_keys_down[i] = false;
        }
    }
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
    if (alternate_pressed && app_filter_on_top(app) && !ui_toolkit_has_popup())
    {
        FilePicker* picker = ui_top(&app->ui) == UiLayer::choose_shader ? &app->shaders.picker : &app->settings_state.picker;
        picker->focus_filter = true;
    }
    // PICTURE SETTINGS and PARAMETERS on top: ALTERNATE held shows the picture
    // before the changes; RESET puts the focused row back, held every row (RESET ALL).
    bool panel_up = ui_up && !ui_toolkit_has_popup();
    bool image_up = panel_up && ui_top(&app->ui) == UiLayer::image_settings;
    bool params_up = panel_up && ui_top(&app->ui) == UiLayer::shader_params;
    AdjustPanel* image = &app->modes.image.panel;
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
        app_input_action_name(app, static_cast<uint32_t>(guide->gamepad), InputAction::ui_reset, false, quick->reset_button);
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
        continue_card_active(app))
    {
        ContinuePanel* panel = &app->continue_card.panel;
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
        input_hold_reset(&app->continue_card.panel.hold);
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
            const InputProfile* profile = input_profile(&app->input, device->guid.c_str());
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
    if (map->profiles_dirty)
    {
        save_input_config(app);
        map->profiles_dirty = false;
    }
}

static bool is_mouse(const App* app, uint32_t controller)
{
    const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[controller].device_id);
    return device != nullptr && device->connected && device->kind == InputDeviceKind::mouse;
}

bool mouse_on_port(const App* app, uint32_t port)
{
    for (size_t m = 0; m < app->input.ports[port].size(); m++)
    {
        if (is_mouse(app, app->input.ports[port][m]))
        {
            return true;
        }
    }
    return false;
}

// The ports with a mouse.
static uint32_t mice_playing(const App* app)
{
    uint32_t mice = 0;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        mice += mouse_on_port(app, p) ? 1u : 0u;
    }
    return mice;
}

// The linked console a port's mouse is for, its own player's (Andrés,
// 2026-12-27: with two mice, each acted on both). 0: any, for the only mouse,
// a free one (one pointer for all of them) or a finger.
static uint32_t cursor_console(const App* app, uint32_t port)
{
    if (!app->input_state.mouse_grabbed || !app_second_linked(app) || !mouse_on_port(app, port) || mice_playing(app) < 2)
    {
        return 0;
    }
    if (port == 0)
    {
        return 1;
    }
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        if (app_second_runs(app, console) && app_second_port(app, console) == port)
        {
            return console;
        }
    }
    return 0;
}

// Each of those mice stays on its console's screens; one that isn't there (it
// just joined, or the layout changed) goes to their middle.
static void keep_cursors_on_consoles(App* app)
{
    InputSystem* input = &app->input;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        input->cursor_area[p] = InputCursorArea{};
        uint32_t console = cursor_console(app, p);
        ScreenRect screens = {};
        if (console == 0 || input->view_width <= 1.0f || input->view_height <= 1.0f ||
            !app_views_console_area(app, console, &screens))
        {
            continue;
        }
        // Half a pixel in: on the edge itself it would be off the screen, or on the next console's.
        screens = ScreenRect{screens.x + 0.5f, screens.y + 0.5f, screens.width - 1.0f, screens.height - 1.0f};
        InputCursorArea area = {};
        area.left = std::clamp((screens.x - input->view_x) / input->view_width * 2.0f - 1.0f, -1.0f, 1.0f);
        area.top = std::clamp((screens.y - input->view_y) / input->view_height * 2.0f - 1.0f, -1.0f, 1.0f);
        area.right = std::clamp((screens.x + screens.width - input->view_x) / input->view_width * 2.0f - 1.0f, -1.0f, 1.0f);
        area.bottom = std::clamp((screens.y + screens.height - input->view_y) / input->view_height * 2.0f - 1.0f, -1.0f, 1.0f);
        input->cursor_area[p] = area;
        bool inside = input->cursor_x[p] >= area.left && input->cursor_x[p] <= area.right && input->cursor_y[p] >= area.top &&
                      input->cursor_y[p] <= area.bottom;
        if (!inside)
        {
            input->cursor_x[p] = (area.left + area.right) * 0.5f;
            input->cursor_y[p] = (area.top + area.bottom) * 0.5f;
            input->cursor_off[p] = false;
        }
    }
}

// The ports' cursors for the core: from the part of the frame on screen to
// the whole frame (a crop shows less of it).
static void update_cursors(App* app, const InputFrame* frame)
{
    for (uint32_t c = 0; c <= APP_LINK_CONSOLES_MAX; c++)
    {
        app->input_state.console_cursor[c] = LibretroCursorState{};
        app->input_state.console_cursor[c].off_screen = true;
    }
    for (uint32_t p = 0; p < INPUT_PORT_COUNT && p < LIBRETRO_MAX_PORTS; p++)
    {
        LibretroCursorState* cursor = &app->input_state.cursor_input.cursor[p];
        float x = (static_cast<float>(frame->cursor_x[p]) / 32767.0f + 1.0f) * 0.5f;
        float y = (static_cast<float>(frame->cursor_y[p]) / 32767.0f + 1.0f) * 0.5f;
        bool on_view = true;
        uint32_t console = 1;
        if (app->views.shown)
        {
            // The views: the point on whichever is under it, in the frame of the
            // console it belongs to (the game's, or a linked one's).
            float window_x = app->input.view_x + x * app->input.view_width;
            float window_y = app->input.view_y + y * app->input.view_height;
            on_view = app_views_point(app, window_x, window_y, &console, &x, &y);
            uint32_t own = cursor_console(app, p);
            if (own != 0 && console != own)
            {
                console = own;   // over another player's: off its own's screens
                on_view = false;
            }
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
        uint32_t* pressed = &app->input_state.pressed_console[p];
        if (cursor->buttons == 0)
        {
            *pressed = on_view ? console : 0;
        }
        else if (*pressed != 0 && *pressed != console)
        {
            console = *pressed;   // dragged out of the console it began on
            cursor->off_screen = true;
        }
        if (console == 1)
        {
            continue;
        }
        // Over a linked console: its cursor (several ports over one: the one that presses), and nothing for the game.
        LibretroCursorState* theirs = &app->input_state.console_cursor[console];
        if (theirs->off_screen || (theirs->buttons == 0 && cursor->buttons != 0))
        {
            *theirs = *cursor;
            theirs->mouse_dx = 0;   // (each of its frames would count the motion again)
            theirs->mouse_dy = 0;
        }
        cursor->off_screen = true;
        cursor->buttons = 0;
    }
}

// Where the next mouse's click joins: the first port without a mouse, of the
// linked consoles' when there are (each DS its own); port 1 with none left.
static uint32_t next_mouse_port(const App* app)
{
    bool linked = app_second_linked(app);
    uint32_t count = linked ? APP_LINK_CONSOLES_MAX : INPUT_PORT_COUNT;
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t console = i + 1;
        if (linked && console > 1 && !app_second_runs(app, console))
        {
            continue;
        }
        uint32_t port = linked && console > 1 ? app_second_port(app, console) : i;
        if (port < INPUT_PORT_COUNT && !mouse_on_port(app, port))
        {
            return port;
        }
    }
    return 0;
}

static void place_new_mice(App* app)
{
    uint32_t port = next_mouse_port(app);
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        if (is_mouse(app, controller) && input_controller_port(&app->input, controller) == INPUT_NO_PORT)
        {
            input_devices_find(&app->input.devices, app->input.controllers[c].device_id)->join_from = port;
        }
    }
}

// The mouse is grabbed (no UI up, the window in front) while a port's core
// device is a mouse with a mouse on it, or two mice play: the system only
// tells them apart then. One mouse for a pointer stays free (Andrés,
// 2026-12-27). MOUSE GRAB lets it go, or grabs it: that is how a second mouse
// comes in, as until then it is the same one to piccolo.
static void update_mouse_grab(App* app, const InputFrame* frame, bool ui_up)
{
    AppInputState* state = &app->input_state;
    bool playing = game_running(app);
    state->mouse_asked = state->mouse_asked && playing;
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_grab_mouse)] && playing && !ui_up)
    {
        state->mouse_released = state->mouse_grabbed;
        state->mouse_asked = !state->mouse_grabbed;
        if (state->mouse_asked)
        {
            char key[BUTTON_GUIDE_NAME_MAX] = {};
            char text[160] = {};
            app_input_keyboard_key_name(app, InputAction::hotkey_grab_mouse, key, sizeof(key));
            std::snprintf(text, sizeof(text), piccolo_text(&app->strings, Str::status_mouse_grabbed), key);
            set_status(app, text);
        }
        else
        {
            set_status(app, piccolo_text(&app->strings, Str::status_mouse_free));
        }
    }
    bool wanted = state->mouse_asked;
    for (uint32_t p = 0; playing && p < INPUT_PORT_COUNT; p++)
    {
        bool core_mouse = (app->session.host->port_devices[p] & RETRO_DEVICE_MASK) == RETRO_DEVICE_MOUSE;
        wanted = wanted || (core_mouse && mouse_on_port(app, p));
        if (frame->mouse_dx[p] != 0 || frame->mouse_dy[p] != 0 || frame->mouse_buttons[p] != 0)
        {
            state->pointer_moved_ms[p] = SDL_GetTicks();
        }
    }
    bool grab = playing && (wanted || mice_playing(app) >= 2) && !ui_up && !state->mouse_released && app->window_focused;
    if (grab != state->mouse_grabbed)
    {
        SDL_SetWindowRelativeMouseMode(app->shell.window, grab);
        state->mouse_grabbed = grab;
        app->input.settings.mouse_grabbed = grab;
    }
}

// The grabbed mouse is only the game's: where the system thinks it is, unseen,
// it would press the cards and buttons over the picture. (A release goes on:
// what it pressed before lets go.)
static bool grabbed_mouse_event(const App* app, const SDL_Event* event)
{
    return app->input_state.mouse_grabbed && (event->type == SDL_EVENT_MOUSE_MOTION ||
                                              event->type == SDL_EVENT_MOUSE_BUTTON_DOWN || event->type == SDL_EVENT_MOUSE_WHEEL);
}

constexpr int16_t  GUIDE_STICK = 8000;          // a stick past this is input
constexpr uint64_t GUIDE_KEYBOARD_MS = 2000;    // a phone's keyboard is looked for this often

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

void app_show_touch_controls(App* app, bool shown, bool squares_stay)
{
    if (PICCOLO_BROWSER)
    {
        return;   // the page has its own pad, with a button of its own
    }
    if (shown)
    {
        touch_device_show(&app->input_state.touch_device);
    }
    else
    {
        touch_device_hide(&app->input_state.touch_device, squares_stay);
    }
}

// The remote pads' ping in the ports' tabs, DEVICES and the session widget: read from the
// network (ENet's round trip) twice a second while they show.
constexpr uint64_t PORT_PING_EVERY_MS = 500;

static void update_port_pings(App* app)
{
    uint64_t now = SDL_GetTicks();
    bool showing = ports_widget_showing(&app->input_state.ports_widget) || app->input_state.session_widget.shown;
    if (!showing || !app->net.running || now - app->input_state.ports_ping_ms < PORT_PING_EVERY_MS)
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

void content_extension(const App* app, char* out, size_t out_size)
{
    out[0] = '\0';
    if (!core_session_running(&app->session))
    {
        return;
    }
    const char* path = !app->files.marker_content_path.empty() ? app->files.marker_content_path.c_str() : app->session.host->content_path;
    const char* dot = nullptr;   // the file name's last
    for (const char* at = path; *at != '\0'; at++)
    {
        if (*at == '/' || *at == '\\' || *at == '#')
        {
            dot = nullptr;
        }
        else if (*at == '.')
        {
            dot = at;
        }
    }
    bool known = dot != nullptr && std::strlen(dot + 1) < out_size;   // (no layout lists one that long)
    size_t length = 0;
    for (size_t i = 0; known && dot[1 + i] != '\0'; i++)
    {
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(dot[1 + i])));
        length = i + 1;
    }
    out[length] = '\0';
}

// STYLE's AUTO ("", the default): the layout listing the controller the core has
// on port 1, by the core's own name (Andrés, 2026-12-26: a DualShock and the
// first PlayStation's pad are two), else the one listing the running game's
// extension (layouts/*.cfg extensions =; "Game.sfc", or the file inside an
// archive, "snes.7z#USA/Game.sfc"), else the one listing the core (a bin, cue
// or chd says nothing), or nullptr (the RetroPad).
const InputLayout* auto_layout(const App* app)
{
    if (!core_session_running(&app->session))
    {
        return nullptr;
    }
    // (Every frame: no strings made.)
    const LibretroHost* host = app->session.host;
    const InputLayout* named =
        input_layouts_for_controller(&app->files.layouts, libretro_input_controller_name(&host->input_info, 0, host->port_devices[0]));
    if (named != nullptr)
    {
        return named;
    }
    char extension[CONTENT_EXTENSION_MAX] = {};
    content_extension(app, extension, sizeof(extension));
    const InputLayout* layout = input_layouts_for_extension(&app->files.layouts, extension);
    return layout != nullptr ? layout : input_layouts_for_core(&app->files.layouts, app->input.core_name.c_str());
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

bool keyboard_plays(const App* app)
{
    if (!game_has_keyboard(app))
    {
        return false;
    }
    if (piccolo_settings_osk(&app->settings) && app->session.host->text_input.mode == RETRO_EXT_TEXT_INPUT_KEYS)
    {
        return true;
    }
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device != nullptr && device->kind == InputDeviceKind::keyboard &&
            input_controller_port(&app->input, static_cast<uint32_t>(c)) != INPUT_NO_PORT)
        {
            return true;
        }
    }
    return false;
}

// GAME FOCUS is on and the keyboard plays: every key is the game's.
static bool game_focus_now(const App* app)
{
    return app->input_state.game_focus && keyboard_plays(app);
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
    uint64_t press_ms = piccolo_settings_press_ms(&app->settings);   // everything that waits for a press
    app->input_state.bind_capture.press_ms = press_ms;
    app->input_state.remapper_capture.press_ms = press_ms;
    app->input_state.remapper.wizard.capture.press_ms = press_ms;
    app->input_state.map_window.press_ms = press_ms;
    app->modes.remap_capture.press_ms = press_ms;
    app->input.settings.ui_active = ui_up;   // the INTERFACE layer: the core gets no input
    app->input.settings.keyboard_hotkeys_free = app->ui_derived.keyboard_hotkeys_free;   // MAIN MENU, the sheets: no Shift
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
        PadSquares* squares = &app->input_state.onscreen_pad.squares;
        switch (pad_squares_update(squares, &app->input_state.onscreen_pad))
        {
        case PadSquare::gamepad:
            app_show_touch_controls(app, !squares->touch_pressed, true);
            break;
        case PadSquare::rotate:
            piccolo_window_rotate(&app->window, app->shell.window);   // as the QUICK MENU's
            break;
        case PadSquare::statistics:
            statistics_toggle(app);
            break;
        case PadSquare::menu:
            app_open_widget(app, UiLayer::quick_menu);
            break;
        case PadSquare::arrow:
            settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_TOUCH_SQUARES_FOLDED, !squares->place.folded);
            save_settings(app);
            break;
        case PadSquare::none:
            break;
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
    place_new_mice(app);
    keep_cursors_on_consoles(app);
    input_update(&app->input, SDL_GetTicks(), &frame);
    app_overlay_merge(app, &frame);   // the touch gamepad's loose buttons and menus
    if (rewind_measuring(app))
    {
        frame = InputFrame{};   // MEASURE AGAIN: no input is taken
    }
    button_guide_update(app, &frame);
    app_link_ui_start(app, &frame, ui_up);   // START on a link console's port: its choice
    app->input_state.someone_joined = app->input_state.someone_joined || frame.joined_port != INPUT_NO_PORT;
    offer_mapping(app, &frame);
    update_cursors(app, &frame);
    update_mouse_grab(app, &frame, ui_up);
    if (frame.profiles_changed)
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
    // With a cable (EXPERIMENTAL FEATURES > LINK CABLE), as many ports as it has consoles:
    // a one-port core (a GBA) still shows PORT 2, where a pad starts GBA 2.
    uint32_t cable_ports = app_second_max_consoles(app);
    second_ports = second_ports < cable_ports ? cable_ports : second_ports;
    shown_ports = shown_ports < second_ports ? second_ports : shown_ports;
    // (While the remapper is open, other controllers' joins and leaves show no card.)
    bool quiet = remapper_open_now(&app->input_state.remapper);
    ports_widget_update(&app->input_state.ports_widget, &app->input, &app->net.input_net, &frame, shown_ports, quiet, SDL_GetTicks());
    session_widget_update(&app->input_state.session_widget, &app->input_state.ports_widget.view, &app->remote.people,
                          app_user_name(app), SDL_GetTicks());
    if (app->input_state.ports_widget.held_closed)
    {
        app->input_state.ports_widget.held_closed = false;
        ui_hold_back(app);   // CANCEL held: to the game
    }
    app_link_ui_follow(app);   // a console card pressed: the choice, STOP
    // HOLD START TO REMAP: its cards watch REMAP held (in GAME); holding it
    // opens the remapper widget for that controller (Andrés, 2026-12-02).
    RemapPromptResult remap = remap_prompt_update(&app->input_state.remap_prompt, &app->input, game_running(app),
                                                  ui_top(&app->ui) == UiLayer::none, headless_game_away(app), SDL_GetTicks());
    if (remap.save)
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
            save_input_config(app);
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
    app_remap_trip(app, remapper_top);
    if (remapper->dirty || app->input_state.remapper_config.input_dirty)
    {
        remapper->dirty = false;
        app->input_state.remapper_config.input_dirty = false;
        save_input_config(app);
    }
    // A pairing request's card (in GAME): START held opens its window (the
    // game pauses then, as for a request that opens it by itself).
    if (pair_window_hold_accept(&app->pair.window, &app->pair.pairing, pair_request_in_game(app),
                                pair_accept_held(app) || app->input_state.hud_finger == HUD_PRESS_PAIR, SDL_GetTicks()))
    {
        SDL_Log("Network: pairing request accepted from the game: its window opens");
    }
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
    bool net_slow_motion = false;
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        net_fast_forward = net_fast_forward || app->remote.fast_forward[i];
        net_slow_motion = net_slow_motion || app->remote.slow_motion[i];
    }
    bool fast_forward =
        game_running(app) && (frame.held[static_cast<uint32_t>(InputAction::hotkey_fast_forward)] || net_fast_forward);
    // A linked core may forbid it (melonDS DS: its consoles wait for each
    // other in real time).
    app->session.fast_forward_held = fast_forward && !app_second_refuse_fast_forward(app);
    app->session.slow_motion_held =
        game_running(app) && (frame.held[static_cast<uint32_t>(InputAction::hotkey_slow_motion)] || net_slow_motion);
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

// Space's press isn't the toolkit's when it is the keyboard's ALTERNATE: there
// it also pressed what has the focus (Enter does that). A field being typed in
// gets it, and the DVR (WATCH REPLAY, held).
static bool space_is_alternate(const App* app, const SDL_Event* event)
{
    if (event->type != SDL_EVENT_KEY_DOWN || event->key.scancode != SDL_SCANCODE_SPACE || ui_toolkit_wants_text() ||
        ui_top(&app->ui) == UiLayer::dvr)
    {
        return false;
    }
    InputSource space = {};
    space.type = InputSourceType::key;
    space.code = input_sdl_key_code(static_cast<uint32_t>(SDL_SCANCODE_SPACE));
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[c].device_id);
        if (device != nullptr && device->kind == InputDeviceKind::keyboard &&
            input_is_bound(&app->input.controllers[c].bindings, InputAction::ui_alternate, space))
        {
            return true;
        }
    }
    return false;
}

void app_handle_events(App* app)
{
    SDL_Event event;
    if (app->phone_ui && SDL_GetTicks() >= app->input_state.keyboard_asked_ms)
    {
        app->input_state.keyboard_asked_ms = SDL_GetTicks() + GUIDE_KEYBOARD_MS;
        app->input_state.keyboard_there = android_activity_has_keyboard();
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
        bool binding = app->input_state.bind_capture.active || app->modes.remap_capture.active || rewind_measuring(app);
        bool grabbed = grabbed_mouse_event(app, &event);
        if (!(key_event && binding) && !space_is_alternate(app, &event) && !grabbed)
        {
            app_shell_process_event(&app->shell, &event);
        }
        input_sdl_handle_event(&app->input_state.input_sdl, &app->input, &event);
        float screen_width = 0.0f;
        float screen_height = 0.0f;
        ui_toolkit_screen_size(&screen_width, &screen_height);
        if (!grabbed)
        {
            onscreen_pad_event(&app->input_state.onscreen_pad, &event, screen_width, screen_height);
        }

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
                case SDLK_F6:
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

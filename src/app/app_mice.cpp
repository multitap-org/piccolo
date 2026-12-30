// The mice: which port and linked console each plays on, the grab that tells
// several apart, and each one's pointer over the menus.

#include "app_mice.h"

#include "app.h"

#include <algorithm>
#include <cstdio>

#include "input_devices.h"
#include "input_sdl.h"
#include "key_text.h"
#include "libretro.h"
#include "libretro_host.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_window.h"
#include "settings.h"
#include "touch_device.h"
#include "ui_toolkit.h"

#include "app_button_guide.h"
#include "app_game.h"
#include "app_second.h"
#include "app_views.h"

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
uint32_t cursor_console(const App* app, uint32_t port)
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
void keep_cursors_on_consoles(App* app)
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

void place_new_mice(App* app)
{
    uint32_t port = next_mouse_port(app);
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        if (is_mouse(app, controller) && input_controller_port(&app->input, controller) == INPUT_NO_PORT)
        {
            input_devices_find(&app->input.devices, app->input.controllers[c].device_id)->join_from = static_cast<uint8_t>(port);
        }
    }
}

// The first port with a mouse; port 1 with none.
static uint32_t first_mouse_port(const App* app)
{
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        if (mouse_on_port(app, p))
        {
            return p;
        }
    }
    return 0;
}

bool menu_mouse_on_port(const App* app, uint32_t port)
{
    return app->input_state.menu_mice.shown && (mouse_on_port(app, port) || port == first_mouse_port(app));
}

// The menus' pointers, one a port with a mouse, start where its cursor is, or
// where the system's was if it was free until now (`grabbed_now`).
static void follow_menu_mice(App* app, const InputFrame* frame, bool shown, bool grabbed_now)
{
    MenuMice* menu = &app->input_state.menu_mice;
    if (shown != menu->shown)
    {
        *menu = MenuMice{};
        menu->shown = shown;
        // At the speed of the system's pointer over a menu; the game gets the motion as it is.
        SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, shown ? "1" : "0");
        float x = 0.0f;
        float y = 0.0f;
        SDL_GetMouseState(&x, &y);
        for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
        {
            menu->x[p] = grabbed_now ? x : app->input.view_x + (app->input.cursor_x[p] + 1.0f) * 0.5f * app->input.view_width;
            menu->y[p] = grabbed_now ? y : app->input.view_y + (app->input.cursor_y[p] + 1.0f) * 0.5f * app->input.view_height;
        }
        return;
    }
    // One that joins starts at the pointer it was moving until then.
    bool joined = shown && frame->joined_controller >= 0 && is_mouse(app, static_cast<uint32_t>(frame->joined_controller));
    for (uint32_t p = 0; joined && p < INPUT_PORT_COUNT; p++)
    {
        uint32_t port = static_cast<uint32_t>(frame->joined_port);
        if (p != port && mouse_on_port(app, p))
        {
            menu->x[port] = menu->x[p];
            menu->y[port] = menu->y[p];
            break;
        }
    }
}

// GRAB THE MOUSE IN FULLSCREEN (Andrés, 2026-12-27: "asi no hace falta presionar
// F1"), only with a game that reads one (Andrés, 2026-12-30: "solo sea por
// defecto si el juego pide retro_device_mouse"). Not while the touch controls
// are on the screen, for the mouse to press. A phone is touched, and a browser
// never tells two mice apart.
static bool fullscreen_grab(const App* app)
{
    bool fullscreen = (SDL_GetWindowFlags(app->shell.window) & SDL_WINDOW_FULLSCREEN) != 0 || piccolo_window_kms_drm();
    return !PICCOLO_MOBILE && !PICCOLO_BROWSER && fullscreen && game_running(app) &&
           libretro_host_reads_mouse(app->session.host) && settings_get_bool(&app->settings, PICCOLO_INPUT_FULLSCREEN_GRAB) &&
           !touch_device_visible(&app->input_state.touch_device);
}

// The system only tells two mice apart while the window has them grabbed. So
// they are, over the menus too, for any click to join a second one at any time
// (Andrés, 2026-12-27): in full screen with a game that reads a mouse, after
// MOUSE GRAB's key (which also lets go, and needs no game), and with two on ports. And in the game alone while a
// port's core device is a mouse with a mouse on it. Else, in a window, the
// only mouse stays free. Always with the window in front.
void update_mouse_grab(App* app, const InputFrame* frame, bool ui_up)
{
    AppInputState* state = &app->input_state;
    bool playing = game_running(app);
    if (frame->pressed[static_cast<uint32_t>(InputAction::hotkey_grab_mouse)])
    {
        state->mouse_released = state->mouse_grabbed;
        state->mouse_asked = !state->mouse_grabbed;
        if (state->mouse_asked)
        {
            char key[BUTTON_GUIDE_NAME_MAX] = {};
            char text[160] = {};
            app_input_keyboard_key_name(app, InputAction::hotkey_grab_mouse, key, sizeof(key));
            char marked[BUTTON_GUIDE_NAME_MAX + 2] = {};
            key_text_mark(marked, sizeof(marked), key);
            std::snprintf(text, sizeof(text), piccolo_text(&app->strings, Str::status_mouse_grabbed), marked);
            set_status(app, text);
        }
        else
        {
            set_status(app, piccolo_text(&app->strings, Str::status_mouse_free));
        }
    }
    bool game_wants = false;
    for (uint32_t p = 0; playing && p < INPUT_PORT_COUNT; p++)
    {
        bool core_mouse = (app->session.host->port_devices[p] & RETRO_DEVICE_MASK) == RETRO_DEVICE_MOUSE;
        game_wants = game_wants || (core_mouse && mouse_on_port(app, p));
        if (frame->mouse_dx[p] != 0 || frame->mouse_dy[p] != 0 || frame->mouse_buttons[p] != 0)
        {
            state->pointer_moved_ms[p] = SDL_GetTicks();
        }
    }
    bool any_time = state->mouse_asked || fullscreen_grab(app) || mice_playing(app) >= 2;
    bool grab = (any_time || (game_wants && !ui_up)) && !state->mouse_released && app->window_focused;
    bool grabbed_now = grab && !state->mouse_grabbed;
    if (grab != state->mouse_grabbed)
    {
        SDL_SetWindowRelativeMouseMode(app->shell.window, grab);
        state->mouse_grabbed = grab;
        app->input.settings.mouse_grabbed = grab;
    }
    follow_menu_mice(app, frame, grab && (ui_up || !playing), grabbed_now);
}

// The port of the mouse an event came from; INPUT_NO_PORT: it hasn't joined.
static int32_t event_port(const App* app, SDL_MouseID which)
{
    const InputSdl* sdl = &app->input_state.input_sdl;
    for (size_t m = 0; m < sdl->mice.size(); m++)
    {
        for (size_t c = 0; sdl->mice[m].which == which && c < app->input.controllers.size(); c++)
        {
            int32_t port = input_controller_port(&app->input, static_cast<uint32_t>(c));
            if (app->input.controllers[c].device_id == sdl->mice[m].device && port != INPUT_NO_PORT)
            {
                return port;
            }
        }
    }
    return INPUT_NO_PORT;
}

// Over a menu: the toolkit has one mouse, so it gets whichever is used, at its
// own pointer's place. While one holds a button the others only move theirs.
// One that hasn't joined moves the first pointer; its click joins it, and is
// the menu's too only if no other mouse has.
static uint32_t menu_mouse_events(App* app, SDL_MouseID which, const SDL_Event* event, SDL_Event* out)
{
    MenuMice* menu = &app->input_state.menu_mice;
    int32_t   joined = event_port(app, which);
    uint32_t  port = joined != INPUT_NO_PORT ? static_cast<uint32_t>(joined) : first_mouse_port(app);
    if (event->type == SDL_EVENT_MOUSE_MOTION)
    {
        float width = 0.0f;
        float height = 0.0f;
        ui_toolkit_screen_size(&width, &height);
        menu->x[port] = std::clamp(menu->x[port] + event->motion.xrel, 0.0f, std::max(width - 1.0f, 0.0f));
        menu->y[port] = std::clamp(menu->y[port] + event->motion.yrel, 0.0f, std::max(height - 1.0f, 0.0f));
    }
    bool button_event = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN || event->type == SDL_EVENT_MOUSE_BUTTON_UP;
    bool only_joins = button_event && joined == INPUT_NO_PORT && mouse_on_port(app, port);
    bool other_holds = menu->held != 0 && menu->held_port != port && menu_mouse_on_port(app, menu->held_port);
    if (only_joins || other_holds)
    {
        return 0;
    }
    if (button_event)
    {
        SDL_MouseButtonFlags button = SDL_BUTTON_MASK(event->button.button);
        menu->held_port = port;
        menu->held = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? menu->held | button : menu->held & ~button;
    }
    // Its place first: the last one used may have been another.
    out[0] = SDL_Event{};
    out[0].type = SDL_EVENT_MOUSE_MOTION;
    out[0].motion.timestamp = event->common.timestamp;
    out[0].motion.windowID = SDL_GetWindowID(app->shell.window);
    out[0].motion.x = menu->x[port];
    out[0].motion.y = menu->y[port];
    if (event->type == SDL_EVENT_MOUSE_MOTION)
    {
        out[0].motion.xrel = event->motion.xrel;
        out[0].motion.yrel = event->motion.yrel;
        out[0].motion.state = event->motion.state;
        return 1;
    }
    out[1] = *event;
    if (event->type == SDL_EVENT_MOUSE_WHEEL)
    {
        out[1].wheel.mouse_x = menu->x[port];
        out[1].wheel.mouse_y = menu->y[port];
    }
    else
    {
        out[1].button.x = menu->x[port];
        out[1].button.y = menu->y[port];
    }
    return 2;
}

uint32_t mice_ui_events(App* app, const SDL_Event* event, SDL_Event out[MICE_UI_EVENTS_MAX])
{
    SDL_MouseID which = 0;
    switch (event->type)
    {
    case SDL_EVENT_MOUSE_MOTION:
        which = event->motion.which;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        which = event->button.which;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        which = event->wheel.which;
        break;
    default:
        out[0] = *event;
        return 1;
    }
    bool finger = which == SDL_TOUCH_MOUSEID || which == SDL_PEN_MOUSEID;
    if (app->input_state.menu_mice.shown && !finger)
    {
        return menu_mouse_events(app, which, event, out);
    }
    // In the game a grabbed mouse is only the game's: where the system thinks
    // it is, unseen, it would press the cards and buttons over the picture. (A
    // release goes on: what it pressed before lets go.)
    if (app->input_state.mouse_grabbed && !app->input_state.menu_mice.shown && event->type != SDL_EVENT_MOUSE_BUTTON_UP)
    {
        return 0;
    }
    out[0] = *event;
    return 1;
}

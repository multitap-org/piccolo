// The first start's tour in the app (app_tour.h).

#include "app_tour.h"

#include "app.h"

#include <cmath>
#include <cstdio>

#include <SDL3/SDL.h>

#include "input_hold.h"
#include "key_text.h"
#include "mobile_home.h"
#include "onscreen_pad.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // the hold ring
#include "platform.h"
#include "ports_view.h"
#include "touch_device.h"
#include "tour.h"
#include "ui.h"
#include "ui_mode.h"
#include "ui_toolkit.h"

#include "app_button_guide.h"
#include "app_files.h"
#include "app_game.h"
#include "app_menus.h"
#include "app_net_remote.h"
#include "app_ui_modes.h"
#include "app_headless.h"

// It waits for this long with nothing else on the screen: a game given at the
// start may still be loading, and a game shows its first picture first.
constexpr uint64_t OPEN_AFTER_MS = 500;
constexpr uint64_t PLAY_AFTER_MS = 1500;
constexpr uint64_t RING_MS = 1400;   // the ring in the text, as if somebody held the button

// ---------------------------------------------------------------------------
// Opening and closing

static const char* seen_key(bool over_game)
{
    return over_game ? PICCOLO_PLAY_TOUR_SEEN : PICCOLO_TOUR_SEEN;
}

// Nothing to point at there: the step is left out.
static bool step_shown(const App* app, const TourStep* step)
{
    switch (step->target)
    {
    case TourTarget::menu_item:
        return app_game_menu_on_bar(app) || !game_running(app);   // (a console's game menu is the QUICK MENU)
    case TourTarget::guide:
        return settings_get_bool(&app->settings, PICCOLO_BUTTON_GUIDE);
    case TourTarget::phone_rotate:
        return app_screen_rotates(app);
    default:
        return true;
    }
}

// A phone played by touch; with a gamepad (a TV too) the ports' tabs are what to show.
static bool touch_controls_there(const App* app)
{
    OnscreenPadShow show = static_cast<OnscreenPadShow>(piccolo_settings_touch_pad(&app->settings));
    return app->phone_ui && onscreen_pad_enabled(&app->input_state.onscreen_pad, show) &&
           touch_device_visible(&app->input_state.touch_device);
}

static void tour_start(App* app, bool over_game)
{
    TourWidget* tour = &app->tour.widget;
    *tour = TourWidget{};
    tour->name = over_game ? (touch_controls_there(app) ? TourName::phone_play : TourName::play)
                           : (app->phone_ui ? TourName::phone_open : TourName::open);
    uint32_t count = 0;
    const TourStep* steps = tour_steps(tour->name, &count);
    for (uint32_t i = 0; i < count; i++)
    {
        if (step_shown(app, &steps[i]))
        {
            tour->steps[tour->count] = i;
            tour->count++;
        }
    }
    tour->open = tour->count > 0;
    app->tour.quiet_since_ms = 0;
    app->tour.skip_since_ms = 0;
    input_hold_until_released(&app->input);   // the button that opened it doesn't answer it
}

// Nothing asks nor covers what it explains.
static bool tour_may_open(const App* app)
{
    if (PICCOLO_BROWSER || app->tour.skipped || app->files.settings_unreadable || ui_toolkit_has_popup() ||
        rewind_measuring(app) || headless_game_away(app))
    {
        return false;   // (the browser's page has menus of its own)
    }
    if (settings_get_bool(&app->settings, seen_key(game_running(app))))
    {
        return false;
    }
    return game_running(app) ? game_has_keyboard(app)
                             : ui_top(&app->ui) == UiLayer::main_menu && !app->input_state.mobile_home.menu_open;
}

// Once per loop: the tours show by themselves the first time, and one ends
// when the game it was about (or there being none) is gone.
void app_tour_follow(App* app)
{
    AppTour* tour = &app->tour;
    if (tour->widget.open)
    {
        if (tour_over_game(tour->widget.name) != game_running(app))
        {
            app_tour_end(app);
        }
        return;
    }
    if (!tour_may_open(app))
    {
        tour->quiet_since_ms = 0;
        return;
    }
    uint64_t now_ms = SDL_GetTicks();
    tour->quiet_since_ms = tour->quiet_since_ms != 0 ? tour->quiet_since_ms : now_ms;
    if (now_ms - tour->quiet_since_ms >= (game_running(app) ? PLAY_AFTER_MS : OPEN_AFTER_MS))
    {
        tour_start(app, game_running(app));
    }
}

// HELP's SHOW THE TOUR AGAIN: what is up now is explained, and with no game
// the other one shows with the next.
void app_tour_again(App* app)
{
    app->debug.help_window.open = false;
    if (game_running(app))
    {
        app_enter_game(app);
        tour_start(app, true);
        return;
    }
    settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_PLAY_TOUR_SEEN, false);
    save_settings(app);
    app->input_state.mobile_home.menu_open = false;
    tour_start(app, false);
}

// Seen, whether it was skipped or read whole: it doesn't show by itself again.
void app_tour_end(App* app)
{
    TourWidget* tour = &app->tour.widget;
    if (!tour->open)
    {
        return;
    }
    tour->open = false;
    ui_toolkit_close_popups();
    input_hold_until_released(&app->input);   // the button that ended it does nothing in the game
    settings_set_bool(&app->settings, SettingLayer::global, seen_key(tour_over_game(tour->name)), true);
    save_settings(app);
    app->input_state.nobody_since_ms = 0;   // PRESS START TO PLAY has its whole time after it
}

// ---------------------------------------------------------------------------
// Its steps

static const TourStep* step_now(const TourWidget* tour)
{
    uint32_t count = 0;
    return &tour_steps(tour->name, &count)[tour->steps[tour->at]];
}

static void go_to_step(App* app, uint32_t at)
{
    app->tour.widget.at = at;
    ui_toolkit_close_popups();   // the menu this one showed
}

void app_tour_apply(App* app, TourPress press)
{
    TourWidget* tour = &app->tour.widget;
    if (!tour->open)
    {
        return;
    }
    switch (press)
    {
    case TourPress::none:
        break;
    case TourPress::skip:
        app_tour_end(app);
        break;
    case TourPress::back:
        go_to_step(app, tour->at > 0 ? tour->at - 1 : 0);
        break;
    case TourPress::next:
        if (tour->at + 1 < tour->count)
        {
            go_to_step(app, tour->at + 1);
        }
        else
        {
            app_tour_end(app);
        }
        break;
    }
}

// Android's back button: a step back, and on the first one the tour ends.
void app_tour_back(App* app)
{
    app_tour_apply(app, app->tour.widget.at > 0 ? TourPress::back : TourPress::skip);
}

// ACCEPT or RIGHT: NEXT. LEFT: BACK. Escape: SKIP; a gamepad's CANCEL as in
// every window, a tap goes back and held it closes. Nothing else reads the
// frame's keys while it is up.
void app_tour_input(App* app, InputFrame* frame)
{
    if (ui_top(&app->ui) != UiLayer::tour)
    {
        app->tour.skip_since_ms = 0;
        return;
    }
    uint32_t back = static_cast<uint32_t>(InputAction::ui_back);
    TourPress press = TourPress::none;
    if (frame->pressed[static_cast<uint32_t>(InputAction::ui_accept)] || frame->pressed[static_cast<uint32_t>(InputAction::ui_right)])
    {
        press = TourPress::next;
    }
    else if (frame->pressed[static_cast<uint32_t>(InputAction::ui_left)])
    {
        press = TourPress::back;
    }
    else if (frame->keyboard_pressed[back])
    {
        press = TourPress::skip;
    }
    uint64_t now_ms = SDL_GetTicks();
    uint64_t* since = &app->tour.skip_since_ms;
    if (frame->gamepad_held[back])
    {
        *since = *since != 0 ? *since : now_ms;
        press = now_ms - *since >= piccolo_settings_close_ms(&app->settings) ? TourPress::skip : press;
    }
    else if (*since != 0)
    {
        *since = 0;
        press = TourPress::back;   // let go before the ring was full
    }
    for (uint32_t a = 0; a < INPUT_ACTION_COUNT; a++)
    {
        frame->pressed[a] = false;
        frame->held[a] = false;
        frame->keyboard_pressed[a] = false;
        frame->gamepad_held[a] = false;
    }
    frame->gamepad_enable_alone = false;   // (it is no action: the loop above leaves it)
    app_tour_apply(app, press);
}

// The touch controls stay up under it: it explains them.
bool app_tour_shows_pad(const App* app)
{
    return app->tour.widget.open && app->tour.widget.name == TourName::phone_play && ui_top(&app->ui) == UiLayer::tour;
}

// ---------------------------------------------------------------------------
// What it shows

// The card's text, with the keys it names as chips.
static void step_text(const App* app, const TourStep* step, char* out, size_t out_size)
{
    bool pad = app->input_state.button_guide.driver == ButtonGuideDriver::gamepad;
    const TourText* words = tour_step_words(step, pad);
    bool names_enable = words->keys[0] == InputAction::hotkey_enable;   // "Hold SELECT and press ...": the others alone
    char names[TOUR_KEYS_MAX][2 * BUTTON_GUIDE_NAME_MAX] = {};
    const char* listed[TOUR_KEYS_MAX] = {};
    for (uint32_t k = 0; k < TOUR_KEYS_MAX; k++)
    {
        listed[k] = names[k];
        if (words->keys[k] == InputAction::count)
        {
            continue;
        }
        if (!names_enable)
        {
            app_input_driver_keys(app, words->keys[k], true, names[k], sizeof(names[k]));
            continue;
        }
        char name[BUTTON_GUIDE_NAME_MAX] = {};
        app_input_driver_key_name(app, words->keys[k], name, sizeof(name));
        if (name[0] != '\0')
        {
            key_text_mark(names[k], sizeof(names[k]), name);
        }
    }
    char ring[4] = {};
    pixel_font_imgui_hold_ring(static_cast<float>(SDL_GetTicks() % RING_MS) / static_cast<float>(RING_MS), ring);
    tour_step_text(&app->strings, step, pad, listed, ring, out, out_size);
}

// The menu of the bar with this item, or RETRO_UI_MENU_NONE.
static int32_t menu_with(const App* app, int32_t menu_count, int32_t item)
{
    for (int32_t m = 0; m < menu_count; m++)
    {
        const RetroUiMenu* menu = &app->menus.bar[static_cast<size_t>(m)];
        for (int32_t i = 0; i < menu->item_count; i++)
        {
            if (menu->items[i].id == item)
            {
                return m;
            }
        }
    }
    return RETRO_UI_MENU_NONE;
}

// The ports' tabs, whole.
static TourBox tabs_box(const App* app, const UiView* view)
{
    const PortsView* ports = &app->input_state.ports_widget.view;
    float block = static_cast<float>(app->ui_scale);
    float height = 0.0f;
    for (uint32_t p = 0; p < PORTS_VIEW_MAX_PORTS; p++)
    {
        height = std::fmax(height, ports->height[p]);
    }
    return TourBox{0.0f, view->screen_height - height * block, ports_view_tabs_right(ports) * block, height * block};
}

// The frame's view with the tour over it: the menu or the panel its step
// points into is open, whatever was there.
void app_tour_view(App* app, UiView* view)
{
    TourWidget* tour = &app->tour.widget;
    view->tour_shown = tour->open && ui_top(&app->ui) == UiLayer::tour;
    if (!view->tour_shown)
    {
        return;
    }
    const TourStep* step = step_now(tour);
    TourWidgetState* state = &view->tour;
    state->strings = &app->strings;
    state->target = step->target;
    state->item = static_cast<int32_t>(step->item);
    state->title = piccolo_text(&app->strings, step->title);
    step_text(app, step, state->text, sizeof(state->text));
    state->at = tour->at;
    state->count = tour->count;
    state->touch = app->phone_ui;
    state->now_ms = SDL_GetTicks();
    tour->spot = RetroUiSpot{};
    MobileHomeState* home = &view->mobile_home;
    switch (step->target)
    {
    case TourTarget::none:
    case TourTarget::menu_bar:
    case TourTarget::guide:
        break;
    case TourTarget::menu_item:
        view->menu_shown = true;
        view->open_menu = menu_with(app, view->menu_count, state->item);
        break;
    case TourTarget::tabs:
        view->ports_tabs.menu_shown = true;   // up as long as it points at them
        view->ports_tabs.waiting = true;
        state->box = tabs_box(app, view);
        break;
    case TourTarget::phone_menu:
        home->point = MobileHomePoint::menu;
        break;
    case TourTarget::phone_rotate:
        home->point = MobileHomePoint::rotate;
        break;
    case TourTarget::phone_load:
        home->point = MobileHomePoint::item;
        home->point_id = home->load_game_id;
        break;
    case TourTarget::phone_item:
        home->point = MobileHomePoint::item;
        home->point_id = state->item;
        home->menu_shown = true;
        mobile_home_show_level(&app->input_state.mobile_home, panel_tool_listed(step->item) ? PanelLevel::tools : PanelLevel::main_menu);
        break;
    case TourTarget::pad:
        onscreen_pad_bounds(&app->input_state.onscreen_pad, &state->box.x, &state->box.y, &state->box.width, &state->box.height);
        break;
    case TourTarget::squares:
        if (view->squares.shown)
        {
            const StatsHudRect* row = &view->squares.row;
            state->box = {row->x, row->y, row->width, row->height};
        }
        break;
    }
}

// The CONTINUE card's glue (app_continue.h).

#include "app_continue.h"

#include "app.h"

#include <cmath>
#include <cstddef>
#include <vector>

#include <SDL3/SDL.h>

#include "continue_card.h"
#include "continue_panel.h"
#include "continue_window.h"
#include "mobile_home.h"
#include "recent_games.h"
#include "retro_ui.h"
#include "touch_ui.h"
#include "ui_mode.h"
#include "ui_toolkit.h"

#include "app_game.h"

// ---------------------------------------------------------------------------
// The CONTINUE card (continue_panel.h): the last game closed. On the phone,
// part of HOME, and so on a console / TV, which starts from the phone's UI
// (Andrés, 2026-12-21). On the desktop (2026-12-04, "Desktop keeps windows")
// RECENT > SHOW RECENTS opens the RECENT GAMES window (continue_window.h),
// with the same card; a game starting closes it.
// ---------------------------------------------------------------------------

// The card on the phone's HOME may show.
static bool continue_home_wanted(const App* app)
{
    return app->phone_ui && !game_running(app) && ui_menu_shown(&app->ui) && !app->input_state.onscreen_pad.editor.active;
}

// The card's files and pictures are needed: HOME's card, or the desktop's window.
static bool continue_card_wanted(const App* app)
{
    return continue_home_wanted(app) || (app->continue_card.window.open && !game_running(app));
}

// HOME's shows this frame: it has a card to show.
static bool continue_card_shown(const App* app)
{
    return continue_home_wanted(app) && continue_panel_choice(&app->continue_card.panel).kind != ContinueKind::none;
}

// Nothing open over it: its buttons take taps.
static bool continue_card_active(const App* app)
{
    bool nothing_open = ui_top(&app->ui) == UiLayer::main_menu && !ui_toolkit_has_popup();
    return continue_card_shown(app) && nothing_open;
}

// What the card's button does: RESUME starts the game in the card (not
// necessarily RECENT's top) with its core (SAVE STATE ON EXIT loads the AUTO
// state); START / RESTART starts it without that.
void continue_card_press(App* app, ContinueViewButton button)
{
    if (button == ContinueViewButton::none)
    {
        return;
    }
    const RecentGame* game = continue_panel_card_game(&app->continue_card.panel);
    if (game == nullptr || game_running(app))
    {
        return;
    }
    request_start(app, game->core_path.c_str(), game->content_path.c_str());
    app->savestates.resume_skip = button == ContinueViewButton::start;
}

// A tile of the shelf chosen (a click, or ACCEPT / Enter on it): its game
// goes into the card. Nothing starts: that is RESUME or RESTART.
void continue_card_choose(App* app, uint32_t tile)
{
    continue_panel_choose(&app->continue_card.panel, tile);
}

// The same for a game of the phone's HOME list, by its position in the order.
void continue_card_choose_position(App* app, size_t position)
{
    continue_panel_choose_position(&app->continue_card.panel, position);
}

// Before the view: the files and the picture, scaled for its size on screen.
void continue_card_update(App* app, const UiView* view)
{
    ContinuePanel* panel = &app->continue_card.panel;
    if (app->phone_ui && game_running(app))
    {
        continue_panel_reset_order(panel);   // HOME comes back with the game just played in the card
    }
    if (game_running(app) || app->game.has_pending_start)
    {
        continue_window_close(&app->continue_card.window);
    }
    const ContinueRecord* record = continue_panel_record(panel, &app->files.continue_records);
    ContinueViewCard card = {};
    card.aspect_width = record->aspect_width;
    card.aspect_height = record->aspect_height;
    float width = 0.0f;
    float height = 0.0f;
    float tile_width = 0.0f;   // the shelf's pictures: only on the desktop
    float tile_height = 0.0f;
    // RECENT as shown: the panel keeps the order of its games from it. Copied
    // only while the card may show: the panel doesn't look at it otherwise.
    bool wanted = continue_card_wanted(app);
    std::vector<RecentGame> shown;
    for (size_t i = 0; wanted && i < app->menus.recent_shown.size(); i++)
    {
        shown.push_back(app->menus.recent.games[app->menus.recent_shown[i]]);
    }
    if (app->phone_ui)
    {
        // HOME's card (mobile_home.h), at the phone UI's scale. Upright its
        // picture may be drawn a little shorter when the list needs the
        // room: still sharp, a touch softer.
        float scale = static_cast<float>(app->ui_scale);
        float screen_width = std::floor(view->screen_width / scale);
        float screen_height = std::floor((view->screen_height - retro_ui_bottom_reserved()) / scale);
        if (screen_width > screen_height)
        {
            float box_width = 0.0f;
            float box_height = 0.0f;
            mobile_home_cover_box(screen_width, screen_height, &box_width, &box_height);
            continue_view_cover_picture_size(&card, box_width, box_height, &width, &height);
        }
        else
        {
            continue_view_card_picture_size(&card, mobile_home_card_width(screen_width), &width, &height);
        }
        width *= scale;
        height *= scale;
    }
    else if (app->continue_card.window.open)
    {
        // The desktop's window (continue_window.h): its picture box and tiles.
        float scale = static_cast<float>(app->ui_scale);
        continue_view_picture_size(card.aspect_width, card.aspect_height, CONTINUE_WINDOW_PICTURE_WIDTH * scale,
                                   CONTINUE_WINDOW_PICTURE_HEIGHT * scale, &width, &height);
        tile_width = CONTINUE_WINDOW_TILE_WIDTH * scale;
        tile_height = CONTINUE_WINDOW_TILE_HEIGHT * scale;
    }
    continue_panel_update(panel, &app->files.continue_records, &shown, wanted, width, height, tile_width, tile_height, SDL_GetTicks());
}

// The card on the phone's HOME, or in the desktop's window.
void continue_card_view(const App* app, UiView* view)
{
    bool window = app->continue_card.window.open;
    bool shown = continue_card_shown(app);
    view->continue_window.strings = &app->strings;
    view->continue_window.card = window ? &view->continue_card.card : nullptr;
    if (!shown && !window)
    {
        return;
    }
    SDL_Time now_time = 0;
    SDL_GetCurrentTime(&now_time);
    SDL_DateTime date = {};
    SDL_TimeToDateTime(now_time, &date, true);
    ContinueDate now = {};
    now.year = date.year;
    now.month = date.month;
    now.day = date.day;
    now.weekday = date.day_of_week;
    now.hour = date.hour;
    now.minute = date.minute;
    continue_panel_state(&view->continue_card, &app->continue_card.panel, &app->files.continue_records, &app->strings, &now, continue_card_active(app),
                         app->phone_ui);
    if (shown && view->mobile_home.home_shown &&
        app->continue_card.panel.order.size() == static_cast<size_t>(view->mobile_home.game_count))
    {
        view->mobile_home.order = app->continue_card.panel.order.data();
        view->mobile_home.card = &view->continue_card.card;
    }
}

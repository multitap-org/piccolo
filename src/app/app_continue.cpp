#include "app_continue.h"

#include "app.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

#include <SDL3/SDL.h>

#include "continue_card.h"
#include "continue_panel.h"
#include "continue_window.h"
#include "debug_preview.h"
#include "file_picker.h"
#include "mobile_home.h"
#include "recent_games.h"
#include "retro_ui.h"
#include "touch_ui.h"
#include "ui_mode.h"
#include "ui_toolkit.h"

#include "app_game.h"
#include "app_menus.h"

// ---------------------------------------------------------------------------
// The CONTINUE card (continue_panel.h): the last game closed. On the phone,
// part of HOME. On a console / TV (Andrés, 2026-11-30) a panel on the empty
// screen once RECENT > SHOW RECENTS opened it: behind every window, it takes
// the keys while nothing is open over it; Esc / back closes it (the last in
// Esc's chain), and so does a game starting. On the desktop (2026-12-04,
// "Desktop keeps windows") SHOW RECENTS opens the RECENT GAMES window
// instead (continue_window.h), with the same card; a game starting closes it.
// ---------------------------------------------------------------------------

// The panel (or the phone's card) may show: the phone's HOME, or SHOW
// RECENTS opened it on a console / TV.
static bool continue_panel_wanted(const App* app)
{
    return (app->phone_ui || app->continue_panel.opened) && !game_running(app) && ui_menu_shown(&app->ui) &&
           !app->input_state.onscreen_pad.editor.active;
}

// The card's files and pictures are needed: the panel, or the desktop's window.
static bool continue_card_wanted(const App* app)
{
    return continue_panel_wanted(app) || (app->continue_window.open && !game_running(app));
}

// Shown at all this frame (the real one has a card to show; a fake one
// from the debug window shows over a game too).
static bool continue_card_shown(const App* app)
{
    if (app->continue_panel.preview != ContinuePreview::none)
    {
        return true;
    }
    return continue_panel_wanted(app) && continue_panel_choice(&app->continue_panel).kind != ContinueKind::none;
}

// Nothing open over it: its first button is highlighted and takes ACCEPT (Enter).
bool continue_card_active(const App* app)
{
    if (app->continue_panel.preview == ContinuePreview::phone)
    {
        return true;   // over everything
    }
    bool nothing_open = ui_top(&app->ui) == UiLayer::main_menu && !ui_toolkit_has_popup();
    return continue_card_shown(app) && nothing_open;
}

// What the card's button does: RESUME starts the game in the card (not
// necessarily RECENT's top) with its core (SAVE STATE ON EXIT loads the AUTO
// state); START / RESTART starts it without that. A fake card's buttons only
// end the preview.
void continue_card_press(App* app, ContinueViewButton button)
{
    if (button == ContinueViewButton::none)
    {
        return;
    }
    if (app->continue_panel.preview != ContinuePreview::none)
    {
        continue_panel_preview(&app->continue_panel, ContinuePreview::none);
        return;
    }
    const RecentGame* game = continue_panel_card_game(&app->continue_panel);
    if (game == nullptr || game_running(app))
    {
        return;
    }
    app->game.pending_start = FilePickerChoice{};
    std::snprintf(app->game.pending_start.core_path, sizeof(app->game.pending_start.core_path), "%s", game->core_path.c_str());
    std::snprintf(app->game.pending_start.content_path, sizeof(app->game.pending_start.content_path), "%s",
                  game->content_path.c_str());
    app->game.has_pending_start = true;   // started at the top of the next loop, like RECENT
    app->savestates.resume_skip = button == ContinueViewButton::start;
}

// A tile / row of the shelf chosen (a click, or ACCEPT / Enter on it): its game
// goes into the card. Nothing starts: that is RESUME or RESTART.
void continue_card_choose(App* app, uint32_t tile)
{
    continue_panel_choose(&app->continue_panel, tile);
}

// The same for a game of the phone's HOME list, by its position in the order.
void continue_card_choose_position(App* app, size_t position)
{
    if (app->continue_panel.preview == ContinuePreview::none)
    {
        continue_panel_choose_position(&app->continue_panel, position);
    }
}

// Before the view: the files and the picture, scaled for its size on screen.
void continue_card_update(App* app, const UiView* view)
{
    ContinuePanel* panel = &app->continue_panel;
    if (app->phone_ui && game_running(app) && panel->preview == ContinuePreview::none)
    {
        continue_panel_reset_order(panel);   // HOME comes back with the game just played in the card
    }
    if (game_running(app) || app->game.has_pending_start)
    {
        panel->opened = false;   // back to the menu when the game closes, not to the card
        continue_window_close(&app->continue_window);
    }
    const ContinueRecord* record = continue_panel_record(panel, &app->files.continue_records);
    ContinueViewCard card = {};
    card.aspect_width = record->aspect_width;
    card.aspect_height = record->aspect_height;
    float width = 0.0f;
    float height = 0.0f;
    float tile_width = 0.0f;   // the shelf's / the list's pictures: only on the desktop
    float tile_height = 0.0f;
    bool as_list = false;
    // RECENT as shown: the panel keeps the order of its games from it.
    std::vector<RecentGame> shown;
    for (size_t i = 0; i < app->menus.recent_shown.size(); i++)
    {
        shown.push_back(app->menus.recent.games[app->menus.recent_shown[i]]);
    }
    if (panel->preview == ContinuePreview::phone)
    {
        int32_t touch_scale = touch_ui_scale_for(view->screen_width, view->screen_height);
        float phone = view->screen_width / static_cast<float>(touch_scale);
        phone = phone < 195.0f ? phone : 195.0f;
        continue_view_card_picture_size(&card, phone - 16.0f, &width, &height);
        width *= static_cast<float>(touch_scale);
        height *= static_cast<float>(touch_scale);
    }
    else if (app->phone_ui)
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
    else if (app->continue_window.open)
    {
        // The desktop's window (continue_window.h): its picture box and tiles.
        float scale = static_cast<float>(app->ui_scale);
        continue_view_picture_size(card.aspect_width, card.aspect_height, CONTINUE_WINDOW_PICTURE_WIDTH * scale,
                                   CONTINUE_WINDOW_PICTURE_HEIGHT * scale, &width, &height);
        tile_width = CONTINUE_WINDOW_TILE_WIDTH * scale;
        tile_height = CONTINUE_WINDOW_TILE_HEIGHT * scale;
    }
    else
    {
        // The sizes the panel will be drawn at (ui.cpp, the same call). It
        // shows only in MAIN MENU on the desktop, under the menu bar (the
        // view's menu_shown is set later this frame).
        float bar = retro_ui_menu_bar_height(app->ui_scale);
        ContinueViewPanelGeometry geometry;
        continue_view_panel_geometry(app->ui_scale, shown.size() > 1, bar, view->screen_width, view->screen_height,
                                     &geometry);
        continue_view_panel_picture_size(&card, &geometry, &width, &height);
        as_list = geometry.layout == ContinueViewLayout::side_list;
        tile_width = geometry.tile_width;
        tile_height = geometry.tile_height;
    }
    continue_panel_update(panel, &app->files.continue_records, &shown, continue_card_wanted(app), width, height, tile_width, tile_height, as_list,
                          SDL_GetTicks());
}

// The console's / TV's panel, the card on the phone's HOME, the desktop's
// window (or a fake one: in the window while it's open, else as the panel).
void continue_card_view(const App* app, UiView* view)
{
    bool fake = app->continue_panel.preview != ContinuePreview::none;
    bool window = app->continue_window.open;
    bool real = !fake && continue_card_shown(app);
    view->continue_card.shown = (fake && !window) || (real && !app->phone_ui);
    view->continue_window.strings = &app->strings;
    view->continue_window.card = window ? &view->continue_card.card : nullptr;
    if (!fake && !real && !window)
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
    continue_panel_state(&view->continue_card, &app->continue_panel, &app->files.continue_records, &app->strings, &now, continue_card_active(app),
                         app->phone_ui);
    if (real && app->phone_ui && view->mobile_home.home_shown &&
        app->continue_panel.order.size() == static_cast<size_t>(view->mobile_home.game_count))
    {
        view->continue_card.card.hint = "";   // the phone shows no keys
        view->mobile_home.order = app->continue_panel.order.data();
        view->mobile_home.card = &view->continue_card.card;
    }
}

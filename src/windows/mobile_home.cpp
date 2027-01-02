#include "mobile_home.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>   // SDL_GetTicks: the sidebar's slide

#include "imgui.h"   // the focus, shown

#include "menus.h"          // MenuAction: what MAIN MENU keeps
#include "panel_strip.h"
#include "retro_ui_controls.h"   // retro_ui_focus_next
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_MENU, _ROTATE
#include "touch_header.h"
#include "touch_list.h"
#include "side_panel.h"
#include "touch_ui.h"

// Layout, in retro pixels (piccoletto's HOME and quick menu).
constexpr float MARGIN       = 8.0f;
constexpr float CARD_PADDING = 10.0f;
constexpr float MAIN_BUTTON  = CONTINUE_VIEW_PHONE_BUTTON;   // LOAD GAME: as tall as the card's RESUME
constexpr float SMALL_BUTTON = 18.0f;   // CLEAR ALL
constexpr float GAME_ROW     = TOUCH_ROW_TWO_LINES;   // a recent game: two lines
constexpr float MENU_ROW     = TOUCH_ROW_ONE_LINE;    // an item of the ☰ panel
constexpr float ROW_GAP      = 4.0f;
constexpr float SIDE_COLUMN  = 120.0f;  // landscape HOME: LOAD GAME's column
constexpr int32_t HEADER_ICONS = 2;     // ROTATE, ☰
constexpr float COVER_SHARE  = 0.55f;   // sideways: the CONTINUE picture's widest, of the screen's content

static bool landscape(const TouchUi* ui)
{
    return touch_ui_width(ui) > touch_ui_height(ui);
}

// A menu item's label without the desktop's "..." (on a phone every row
// opens a page): "SOUND..." -> "SOUND".
static void page_label(const char* label, char* out, size_t out_size)
{
    std::snprintf(out, out_size, "%s", label);
    size_t length = std::strlen(out);
    if (length >= 3 && std::strcmp(out + length - 3, "...") == 0)
    {
        out[length - 3] = '\0';
    }
}

// ---------------------------------------------------------------------------
// HOME

// The next button takes the focus, when HOME just came or a game was sent to
// the card; `show` draws it (keys drive: a finger has none).
static void focus_first(MobileHome* home, bool show)
{
    if (home->focus_first)
    {
        home->focus_first = false;
        retro_ui_focus_next();
        if (show)
        {
            ImGui::SetNavCursorVisible(true);
        }
    }
}

// No recent games: one card that says so, LOAD GAME as its button
// (piccoletto's NO DEVICES YET).
// The last thing drawn is what somebody points at (MobileHomeState::point).
static void keep_spot(MobileHome* home)
{
    ImVec2 top = ImGui::GetItemRectMin();
    ImVec2 bottom = ImGui::GetItemRectMax();
    home->spot = RetroUiSpot{true, top.x, top.y, bottom.x - top.x, bottom.y - top.y};
}

static void keep_load_spot(MobileHome* home, const MobileHomeState* state)
{
    if (state->point == MobileHomePoint::item && state->point_id == state->load_game_id)
    {
        keep_spot(home);
    }
}

static bool draw_empty(MobileHome* home, const TouchUi* ui, bool keys, const Localization* strings, float x, float y, float width, float height)
{
    const RetroUiPalette* palette = &ui->palette;
    touch_ui_rect(ui, x, y, width, height, palette->panel_face);
    float inner_x = x + CARD_PADDING;
    float line = y + CARD_PADDING;
    touch_ui_text(ui, inner_x, line, piccolo_text(strings, Str::mobile_no_games), retro_ui_text_on(palette->panel_face), TouchText::normal);
    line += touch_ui_text_height(ui, TouchText::normal) + 8.0f;
    touch_ui_text(ui, inner_x, line, piccolo_text(strings, Str::mobile_no_games_hint), palette->text_disabled,
                  TouchText::normal);
    line += touch_ui_text_height(ui, TouchText::normal) + 6.0f;
    touch_ui_text(ui, inner_x, line, piccolo_text(strings, Str::mobile_no_games_more), palette->text_disabled,
                  TouchText::normal);
    float button_y = y + height - CARD_PADDING - MAIN_BUTTON;
    focus_first(home, keys);
    return touch_ui_button(ui, "##empty_load", inner_x, button_y, width - 2.0f * CARD_PADDING, MAIN_BUTTON,
                           piccolo_text(strings, Str::mobile_load_game), TouchButton::primary, TouchText::normal);
}

// The games' list: one column upright, two sideways without a card; scrolls
// when it doesn't fit. A row's tap sends its game to the card (Andrés: a game
// opening on a tap is bound for mistakes, a scroll or a stray touch).
// `first`: the first position listed (1 when the CONTINUE card shows order[0]).
static void draw_games(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, float x, float y, float width,
                       float height, int32_t first, int32_t columns, MobileHomeAction* action)
{
    float column_width = std::floor((width - static_cast<float>(columns - 1) * ROW_GAP) / static_cast<float>(columns));
    int32_t listed = state->game_count - first;
    int32_t rows = (listed + columns - 1) / columns;
    float content = static_cast<float>(rows) * (GAME_ROW + ROW_GAP);
    // Every row is submitted, the ones scrolled away too (clipped), so the
    // keyboard and gamepad can move onto them; the list follows the focus.
    TouchFocus focus;
    TouchUi list_ui = *ui;
    list_ui.focus = &focus;
    touch_ui_push_clip(ui, x, y, width, height);
    for (int32_t i = first; i < state->game_count; i++)
    {
        int32_t column = (i - first) % columns;
        int32_t line = (i - first) / columns;
        float row_x = x + static_cast<float>(column) * (column_width + ROW_GAP);
        float row_y = y + static_cast<float>(line) * (GAME_ROW + ROW_GAP) - home->scroll;
        const MobileGameRow* game = &state->games[state->order != nullptr ? state->order[i] : static_cast<uint32_t>(i)];
        char id[32];
        std::snprintf(id, sizeof(id), "##game%d", static_cast<int>(i));
        TouchRow row;
        row.name = game->name;
        row.detail = game->core;
        row.dim = game->dim;
        if (touch_ui_row(&list_ui, id, row_x, row_y, column_width, GAME_ROW, &row) == TouchRowTap::row)
        {
            action->chosen = i;
        }
    }
    home->row_focused = focus.has;
    if (!home->focus_moving)
    {
        touch_ui_keep_focus_in_view(&focus, y, height, &home->scroll);
    }
    touch_ui_drag_scroll(ui, &home->drag, x, y, width, height, content, &home->scroll);
    touch_ui_pop_clip();
}

float mobile_home_card_width(float width)
{
    return width - 2.0f * MARGIN;
}

// Sideways: where the content starts (under the header), and the CONTINUE
// picture's room under its name.
static float wide_content_y()
{
    return 6.0f + TOUCH_HEADER_ICON + 6.0f;   // touch_header_bottom sideways, then the gap
}

void mobile_home_cover_box(float width, float height, float* box_width, float* box_height)
{
    float top = wide_content_y() + SMALL_BUTTON + 6.0f;
    *box_width = std::floor((width - 2.0f * MARGIN) * COVER_SHARE);
    *box_height = height - MARGIN - top;
}

// A section's name at the left of a SMALL_BUTTON-tall row (RECENT GAMES,
// CONTINUE).
static void section_name(const TouchUi* ui, float x, float y, const char* name)
{
    touch_ui_text(ui, x + 2.0f, touch_ui_centered_text_y(ui, y, SMALL_BUTTON, TouchText::normal), name,
                  ui->palette.text_disabled, TouchText::normal);
}

// Sideways (Andrés's layout C): CONTINUE, and under it the picture as tall
// as the screen allows with the words on a band over it. Returns its width;
// its bottom goes to `bottom`.
static float draw_continue_cover(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, float x, float y,
                                 float* bottom, MobileHomeAction* action)
{
    section_name(ui, x, y, piccolo_text(state->strings, Str::mobile_continue));
    float box_width = 0.0f;
    float box_height = 0.0f;
    mobile_home_cover_box(touch_ui_width(ui), touch_ui_height(ui), &box_width, &box_height);
    float drawn = 0.0f;
    float tall = 0.0f;
    continue_view_cover_picture_size(state->card, box_width, box_height, &drawn, &tall);
    *bottom = y + SMALL_BUTTON + 6.0f + tall;
    focus_first(home, state->keys);
    ContinueViewButton pressed =
        continue_view_draw_cover(ui, state->card, x, y + SMALL_BUTTON + 6.0f, box_width, box_height, &drawn);
    if (pressed != ContinueViewButton::none)
    {
        action->continue_pressed = pressed;
    }
    float name = touch_ui_text_width(ui, piccolo_text(state->strings, Str::mobile_continue), TouchText::normal) + 4.0f;
    return drawn > name ? drawn : name;
}

// CONTINUE and its card at (x, y), `width` wide, no taller than `room`
// (its picture gets shorter first). Returns its bottom.
static float draw_continue(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, float x, float y, float width, float room,
                           MobileHomeAction* action)
{
    // Upright (sideways is draw_continue_cover).
    section_name(ui, x, y, piccolo_text(state->strings, Str::mobile_continue));
    float card_y = y + SMALL_BUTTON + 6.0f;
    room -= SMALL_BUTTON + 6.0f;
    ContinueViewCard card = *state->card;
    float tall = continue_view_card_height(ui, &card, width);
    if (tall > room)
    {
        float picture_width = 0.0f;
        float picture_height = 0.0f;
        continue_view_card_picture_size(&card, width, &picture_width, &picture_height);
        float picture = picture_height - (tall - room);
        card.picture_max_height = picture > 24.0f ? picture : 24.0f;
    }
    float drawn = 0.0f;
    focus_first(home, state->keys);
    ContinueViewButton pressed = continue_view_draw_card(ui, &card, x, card_y, width, &drawn);
    if (pressed != ContinueViewButton::none)
    {
        action->continue_pressed = pressed;
    }
    return card_y + drawn;
}

// The keys' places from spot `from` on, at the right, moved down `by` (they
// aren't scrolled, the list's are: as drawn, a row scrolled away could be
// nearer to LOAD GAME or CLEAR ALL than to the row next to it).
constexpr float KEYS_APART = 10000.0f;   // more than any list is tall
static void shift_spots(TouchColumns* columns, uint32_t from, float by)
{
    for (uint32_t i = from; i < columns->count; i++)
    {
        if (!columns->spots[i].tab)
        {
            columns->spots[i].y += by;
        }
    }
}

static void draw_home(MobileHome* home, const TouchUi* screen, const MobileHomeState* state, MobileHomeAction* action)
{
    const Localization* strings = state->strings;
    float width = touch_ui_width(screen);
    float height = touch_ui_height(screen);
    bool wide = landscape(screen);

    home->row_focused = false;
    // With the card the keys go by columns: sideways its buttons at the left,
    // the rest at the right (RESTART's right is the list, LOAD GAME's left the
    // card); upright one column.
    bool by_columns = state->front && state->card != nullptr && state->game_count > 0;
    TouchUi home_ui = *screen;
    const TouchUi* ui = &home_ui;
    if (by_columns)
    {
        touch_columns_begin(&home->columns);   // (RESUME and RESTART side by side are neighbours there)
        home_ui.columns = &home->columns;
        home->columns.part = TouchColumnsPart::header;
    }

    // The header: the name (a logo later) at the left, the icons at the right.
    touch_header_title(ui, "piccolo");
    if (touch_header_icon(ui, "##home_rotate", 0, HEADER_ICONS, PIXEL_FONT_UTF8_ROTATE))
    {
        action->rotate = true;
    }
    if (state->point == MobileHomePoint::rotate)
    {
        keep_spot(home);
    }
    if (touch_header_icon(ui, "##home_menu", 1, HEADER_ICONS, PIXEL_FONT_UTF8_MENU))
    {
        action->open_menu = true;
    }
    if (state->point == MobileHomePoint::menu)
    {
        keep_spot(home);
    }

    float content_y = wide ? wide_content_y() : touch_header_bottom(ui) + 12.0f;
    if (state->game_count == 0)
    {
        float empty_height = wide ? height - content_y - MARGIN : 120.0f;
        if (draw_empty(home, ui, state->keys, strings, MARGIN, content_y, width - 2.0f * MARGIN, empty_height))
        {
            action->picked = state->load_game_id;
        }
        keep_load_spot(home, state);
        return;
    }

    // Sideways LOAD GAME has its own column at the right (under the thumb);
    // upright it's across the bottom.
    float list_width = wide ? width - 3.0f * MARGIN - SIDE_COLUMN : width - 2.0f * MARGIN;
    float list_bottom = wide ? height - MARGIN : height - 2.0f * MARGIN - MAIN_BUTTON;
    float button_x = wide ? width - MARGIN - SIDE_COLUMN : MARGIN;
    float button_width = wide ? SIDE_COLUMN : width - 2.0f * MARGIN;

    // The CONTINUE card first (the mockup): upright above the games, leaving
    // room for two of them. Sideways the picture at the left, as tall as the
    // screen allows, and the games at its right with LOAD GAME under them.
    float list_x = MARGIN;
    float list_y = content_y;
    int32_t first = 0;
    int32_t columns = wide ? 2 : 1;
    if (state->card != nullptr)
    {
        first = 1;   // the card's game
        if (wide)
        {
            float card_bottom = 0.0f;
            home->columns.part = TouchColumnsPart::side;
            float card_width = draw_continue_cover(home, ui, state, list_x, content_y, &card_bottom, action);
            home->columns.part = TouchColumnsPart::header;
            list_x += card_width + MARGIN;
            list_width = width - MARGIN - list_x;
            // LOAD GAME ends where the card does; under a low one, after two games.
            float two_games = content_y + SMALL_BUTTON + 6.0f + 2.0f * (GAME_ROW + ROW_GAP);
            list_bottom = card_bottom - MAIN_BUTTON - MARGIN;
            list_bottom = list_bottom > two_games ? list_bottom : two_games;
            float lowest = height - 2.0f * MARGIN - MAIN_BUTTON;
            list_bottom = list_bottom < lowest ? list_bottom : lowest;
            button_x = list_x;
            button_width = list_width;
            columns = 1;
        }
        else
        {
            float room = list_bottom - content_y - 8.0f - SMALL_BUTTON - 6.0f - 2.0f * (GAME_ROW + ROW_GAP);
            home->columns.part = TouchColumnsPart::list;
            list_y = draw_continue(home, ui, state, list_x, content_y, list_width, room, action) + 8.0f;
            home->columns.part = TouchColumnsPart::header;
        }
    }

    // RECENT GAMES, CLEAR ALL at its right.
    const char* clear = piccolo_text(strings, Str::menu_clear_recents);
    float clear_width = touch_ui_text_width(ui, clear, TouchText::normal) + 12.0f;
    section_name(ui, list_x, list_y, piccolo_text(strings, Str::mobile_recent_games));
    uint32_t clear_spot = home->columns.count;
    if (touch_ui_button(ui, "##clear_recents", list_x + list_width - clear_width, list_y, clear_width, SMALL_BUTTON,
                        clear, TouchButton::normal, TouchText::normal))
    {
        action->picked = state->clear_recents_id;
    }
    list_y += SMALL_BUTTON + 6.0f;
    if (by_columns)
    {
        // Over every row, the ones scrolled up too: going up from a row is the row before it.
        shift_spots(&home->columns, 0, -KEYS_APART);
        if (!wide && clear_spot < home->columns.count)
        {
            // Upright CLEAR ALL is between the card and the list: going down from
            // RESTART must not land on it. By keys it's at the right of the first game.
            home->columns.spots[clear_spot].y = list_y - home->scroll;
            home->columns.spots[clear_spot].height = GAME_ROW;
            home->columns.spots[clear_spot].x = list_x + list_width;
        }
    }
    home->columns.part = TouchColumnsPart::list;
    draw_games(home, ui, state, list_x, list_y, list_width, list_bottom - list_y, first, columns, action);

    float button_y = wide && state->card != nullptr ? list_bottom + MARGIN : height - MARGIN - MAIN_BUTTON;
    uint32_t load_spot = home->columns.count;
    if (touch_ui_button(ui, "##load_game", button_x, button_y, button_width, MAIN_BUTTON,
                        piccolo_text(strings, Str::mobile_load_game), TouchButton::primary, TouchText::normal))
    {
        action->picked = state->load_game_id;
    }
    keep_load_spot(home, state);
    if (by_columns)
    {
        shift_spots(&home->columns, load_spot, KEYS_APART);   // ... and under every row
        if (home->columns.focused == home->columns.spots[load_spot].id)
        {
            home->columns.side_focused = 0;   // its left is the card's lowest button, not where the card was left
        }
    }
}

// ---------------------------------------------------------------------------
// The ☰ panel: MAIN MENU and TOOLS, two levels of the one panel
// (panel_levels.h; Andrés, 2026-12-20)

// What an item does, as the bar's id: a MenuAction (recent games and
// separators aside).
static MenuAction item_action(const RetroUiMenuItem* item)
{
    if (item->id < 0 || item->id >= static_cast<int32_t>(MenuAction::submenu))
    {
        return MenuAction::none;
    }
    return static_cast<MenuAction>(item->id);
}

// One row of the list: a heading (a line of the bar, a menu's name) or an item.
struct PanelRow
{
    const RetroUiMenuItem* item = nullptr;   // nullptr: a heading
    const char*            heading = "";
};

constexpr uint32_t PANEL_ROWS_MAX = MOBILE_PANEL_ROWS;

// The rows a menu adds: its items MAIN MENU keeps (panel_main_menu_listed),
// a line between two of them as a heading (the bar's line has the group's
// name); QUIT is kept apart, for the end.
static void add_menu_rows(const RetroUiMenu* menu, const char* heading, PanelRow* rows, uint32_t* count,
                          const RetroUiMenuItem** quit)
{
    const char* pending = heading;   // shown before the next item kept
    for (int32_t i = 0; i < menu->item_count; i++)
    {
        const RetroUiMenuItem* item = &menu->items[i];
        if (item->id == RETRO_UI_MENU_SEPARATOR)
        {
            pending = item->label;
            continue;
        }
        MenuAction action = item_action(item);
        if (action == MenuAction::quit)
        {
            *quit = item;
            continue;
        }
        if (!panel_main_menu_listed(action) || *count + 2 > PANEL_ROWS_MAX)
        {
            continue;
        }
        if (pending != nullptr && pending[0] != '\0' && *count > 0)
        {
            rows[*count] = PanelRow{nullptr, pending};
            (*count)++;
        }
        pending = nullptr;
        rows[*count] = PanelRow{item, ""};
        (*count)++;
    }
}

// MAIN MENU's rows: the bar's menus after RECENT (HOME has the games), what
// the phone keeps of them, QUIT at the end. MISC is headed PICCOLO there, as
// it takes QUIT too (the mockup).
static uint32_t main_menu_rows(const MobileHomeState* state, PanelRow* rows)
{
    uint32_t count = 0;
    const RetroUiMenuItem* quit = nullptr;
    int32_t last = state->menu_count;
    for (int32_t m = 1; m < last; m++)
    {
        const RetroUiMenu* menu = &state->menus[m];
        bool misc = false;
        for (int32_t i = 0; i < menu->item_count; i++)
        {
            misc = misc || item_action(&menu->items[i]) == MenuAction::about;
        }
        const char* heading = misc ? piccolo_text(state->strings, Str::panel_heading_piccolo) : menu->label;
        add_menu_rows(menu, heading, rows, &count, &quit);
    }
    if (quit != nullptr && count < PANEL_ROWS_MAX)
    {
        rows[count] = PanelRow{quit, ""};
        count++;
    }
    return count;
}

// TOOLS' rows: the tools that need no game, from the bar's menus.
static uint32_t tools_rows(const MobileHomeState* state, PanelRow* rows)
{
    uint32_t count = 0;
    for (int32_t m = 1; m < state->menu_count; m++)
    {
        const RetroUiMenu* menu = &state->menus[m];
        for (int32_t i = 0; i < menu->item_count && count < PANEL_ROWS_MAX; i++)
        {
            if (panel_tool_listed(item_action(&menu->items[i])))
            {
                rows[count] = PanelRow{&menu->items[i], ""};
                count++;
            }
        }
    }
    return count;
}

// SETTINGS' rows: its pages (panel_settings_rows), as menu items of the
// bar's ids, so a pick opens the page as the bar's item does.
static uint32_t settings_rows(const MobileHomeState* state, RetroUiMenuItem* items, PanelRow* rows)
{
    PanelSettingsRow pages[PANEL_SETTINGS_ROWS_MAX];
    uint32_t count = panel_settings_rows(pages);
    for (uint32_t i = 0; i < count; i++)
    {
        items[i].label = piccolo_text(state->strings, pages[i].name);
        items[i].id = static_cast<int32_t>(pages[i].action);
        items[i].enabled = true;
        rows[i] = PanelRow{&items[i], ""};
    }
    return count;
}

constexpr float PANEL_HEADING = 12.0f;   // a heading's line

// The strip: SETTINGS has the tabs of the level under it (MAIN MENU and
// TOOLS none: Andrés, 2026-12-21), then the foot. On a low screen the foot
// is the toggle, and the strip shows the foot's tabs or the QUICK MENU's
// (panel_strip_needs_toggle).
static void draw_strip(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, PanelLevel level,
                       SidePanelFrame* frame, float top, MobileHomeAction* action)
{
    PanelStripPlan plan = panel_strip_plan(&home->strip_group, frame, level, top, state->strip.count, PANEL_STRIP_TOUCH,
                                           PANEL_TAB_TOUCH);
    float y = side_panel_strip_begin(ui, &home->panel, frame, top, plan.width) + SIDE_PANEL_GAP;
    if (plan.foot_group)
    {
        y = panel_strip_draw_foot_up(ui, &home->panel, frame, state->strings, &plan, y, &action->foot);
    }
    else if (plan.toggle || level == PanelLevel::settings)
    {
        y = panel_strip_draw_tabs(ui, &home->panel, frame, &state->strip, y, plan.width, plan.tab_height, &action->level_tab);
    }
    side_panel_strip_end(ui, &home->panel, frame, plan.width, y);
    panel_strip_draw_foot(ui, &home->panel, frame, state->strings, &plan, &home->strip_group, &action->foot);
}

static Str level_title(PanelLevel level)
{
    switch (level)
    {
        case PanelLevel::tools:
            return Str::menu_tools;
        case PanelLevel::settings:
            return Str::settings_title;
        default:
            return Str::panel_main_menu;
    }
}

// A page drawn in the panel (SETTINGS' or INPUT's): SETTINGS' level, the
// page's name in the header with ◀ back to the list, the strip, and the
// list's place for the page's window (home->host). Left begun: the help bar
// and the end are mobile_home_draw_end's, after the page.
static void begin_hosting_panel(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, uint64_t now_ms,
                                MobileHomeAction* action)
{
    home->panel.host = true;
    home->panel.focus_first = false;   // the page has the focus, not the panel's first item
    SidePanelFrame* frame = &home->frame;
    if (side_panel_begin(ui, "##mobile_menu", &home->panel, now_ms, true, frame))
    {
        action->close_menu = true;
    }
    TouchSidebarTap header = side_panel_header(ui, frame, state->hosted_title, true);
    if (header == TouchSidebarTap::back)
    {
        action->page_back = true;
    }
    else if (header == TouchSidebarTap::close)
    {
        action->close_menu = true;
    }
    float top = side_panel_top(ui);
    draw_strip(home, ui, state, PanelLevel::settings, frame, top, action);
    bool entered = side_panel_host(&home->panel, frame, "##page", top);
    // Window pixels, on the retro pixels' grid as the panel is drawn.
    float block = static_cast<float>(ui->scale);
    float left = frame->x + frame->strip_width;
    home->host.on = true;
    home->host.x = left * block;
    home->host.y = top * block;
    home->host.width = (frame->x + frame->width - left) * block;
    home->host.height = (frame->list_bottom - top) * block;
    home->host.panel_x = frame->x * block;
    home->host.header = top * block;
    home->host.take_focus = entered;
    home->panel_begun = true;
}

static void draw_panel(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, uint64_t now_ms,
                       MobileHomeAction* action)
{
    if (state->hosted)
    {
        begin_hosting_panel(home, ui, state, now_ms, action);
        return;
    }
    home->panel.host = false;
    PanelRow rows[PANEL_ROWS_MAX];
    RetroUiMenuItem settings_items[PANEL_SETTINGS_ROWS_MAX];
    uint32_t count = 0;
    if (home->level == PanelLevel::settings)
    {
        count = settings_rows(state, settings_items, rows);
    }
    else if (state->menu_count > 0)
    {
        count = home->level == PanelLevel::tools ? tools_rows(state, rows) : main_menu_rows(state, rows);
    }
    // The labels without the desktop's "...", kept while the frame is drawn
    // (the help bar names the focused one at its end).
    for (uint32_t i = 0; i < count && i < MOBILE_PANEL_ROWS; i++)
    {
        if (rows[i].item != nullptr)
        {
            page_label(rows[i].item->label, home->labels[i], sizeof(home->labels[i]));
        }
    }
    count = count < MOBILE_PANEL_ROWS ? count : MOBILE_PANEL_ROWS;

    // Opened by a gamepad or the keyboard: the focus shows at once (a finger
    // hides it again with its first tap).
    if (state->keys && home->panel.focus_first)
    {
        ImGui::SetNavCursorVisible(true);
    }
    // It slides in over the screen; a tap beside it closes everything.
    SidePanelFrame frame;
    if (side_panel_begin(ui, "##mobile_menu", &home->panel, now_ms, true, &frame))
    {
        action->close_menu = true;
    }
    const char* title = piccolo_text(state->strings, level_title(home->level));
    TouchSidebarTap header = side_panel_header(ui, &frame, title, state->panel_back);
    if (header == TouchSidebarTap::back)
    {
        action->panel_back = true;
    }
    else if (header == TouchSidebarTap::close)
    {
        action->close_menu = true;
    }

    float top = side_panel_top(ui);
    draw_strip(home, ui, state, home->level, &frame, top, action);
    float y = side_panel_list_begin(ui, &home->panel, &frame, top) + SIDE_PANEL_GAP;
    float x = frame.x + PANEL_STRIP_TOUCH + MARGIN;
    float width = frame.width - PANEL_STRIP_TOUCH - 2.0f * MARGIN;
    bool first = true;
    for (uint32_t i = 0; i < count; i++)
    {
        if (rows[i].item == nullptr)
        {
            // A heading: the group's name in the accent color, as the mockup's.
            y += ROW_GAP;
            touch_ui_text(ui, x, y, rows[i].heading, ui->palette.highlight, TouchText::help);
            y += PANEL_HEADING;
            continue;
        }
        char id[32];
        std::snprintf(id, sizeof(id), "##item%u", i);
        SidePanelItem entry;
        entry.label = home->labels[i];
        entry.enabled = rows[i].item->enabled;
        entry.opens = home->level == PanelLevel::settings;   // ▶: a page at the panel's place
        entry.focus_now = first && entry.enabled;
        first = first && !entry.enabled;
        if (side_panel_item(ui, &home->panel, &frame, id, x, y, width, MENU_ROW, &entry))
        {
            action->picked = rows[i].item->id;
        }
        if (state->point == MobileHomePoint::item && state->point_id == rows[i].item->id)
        {
            keep_spot(home);
            // (Below the list's end: it scrolls there for the next frame.)
            float under = y + MENU_ROW - frame.list_bottom;
            home->panel.scroll += under > 0.0f ? std::ceil(under) : 0.0f;
        }
        y += MENU_ROW + ROW_GAP;
    }
    side_panel_list_end(ui, &home->panel, &frame, y);
    side_panel_help_bar(ui, &home->panel, &frame);
    side_panel_end();
}

// ---------------------------------------------------------------------------

void mobile_home_draw(MobileHome* home, const MobileHomeState* state, RetroUiFont* pixel_font, int32_t scale,
                      MobileHomeAction* action)
{
    *action = MobileHomeAction{};
    if (state->home_shown && !home->home_was_shown)
    {
        home->focus_first = true;
        home->scroll = 0.0f;
    }
    home->home_was_shown = state->home_shown;
    home->spot = RetroUiSpot{};
    home->focus_moving = home->focus_first;   // this frame a row of the list may still have it
    // The panel slides in whenever it starts showing: from ☰ or over
    // a paused game. In place of another level of
    // the one panel (the QUICK MENU, a SETTINGS page) it is already in.
    uint64_t now_ms = SDL_GetTicks();
    // (Filled again when a page is drawn in the panel this frame.)
    home->host.on = false;
    home->host.take_focus = false;
    home->host.left_edge = false;
    home->host.help_text[0] = '\0';
    home->panel_begun = false;
    if (state->menu_shown && !home->sidebar_was_shown)
    {
        if (state->panel_was_up)
        {
            side_panel_open_in_place(&home->panel, now_ms);
        }
        else
        {
            side_panel_open(&home->panel, now_ms);
        }
    }
    home->sidebar_was_shown = state->menu_shown;
    if (!state->home_shown && !state->menu_shown)
    {
        return;
    }
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = scale;
    ui.palette = *retro_ui_palette();
    if (state->home_shown)
    {
        touch_ui_begin_screen(&ui, "##mobile_home");
        draw_home(home, &ui, state, action);
        touch_ui_end_screen();
    }
    if (state->menu_shown)
    {
        retro_ui_push_theme(pixel_font, scale);   // tooltips are the theme's
        draw_panel(home, &ui, state, now_ms, action);   // its own overlay
        if (!home->panel_begun)
        {
            retro_ui_pop_theme();   // (a page in it: at mobile_home_draw_end)
        }
    }
}

void mobile_home_draw_end(MobileHome* home, RetroUiFont* pixel_font, int32_t scale)
{
    if (!home->panel_begun)
    {
        return;
    }
    home->panel_begun = false;
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = scale;
    ui.palette = *retro_ui_palette();
    // The page's LEFT at its left edge: the strip's open tab on the next frame.
    if (home->host.left_edge)
    {
        side_panel_host_leave(&home->panel);
    }
    // The page's help in the panel's bar.
    SidePanelFrame* frame = &home->frame;
    if (home->host.help_text[0] != '\0')
    {
        frame->help_name = home->host.help_name;
        frame->help_text = home->host.help_text;
        frame->help_why = home->host.help_why;
    }
    side_panel_help_bar(&ui, &home->panel, frame);
    side_panel_end();
    retro_ui_pop_theme();
}

void mobile_home_apply(MobileHome* home, const MobileHomeAction* action)
{
    if (action->chosen >= 0)
    {
        // The card's buttons next; the game that was there is the list's first.
        home->focus_first = true;
        home->scroll = 0.0f;
        home->drag = TouchDrag{};
    }
    if (action->open_menu)
    {
        home->menu_open = true;
        mobile_home_first_page(home);
    }
    // A pick leaves it as it is: what opens goes over it.
    if (action->close_menu)
    {
        home->menu_open = false;
        mobile_home_first_page(home);   // it opens on MAIN MENU every time
    }
}

void mobile_home_show_level(MobileHome* home, PanelLevel level)
{
    if (level != PanelLevel::main_menu && level != PanelLevel::settings && level != PanelLevel::tools)
    {
        return;
    }
    if (home->level != level)
    {
        side_panel_page(&home->panel);   // from its first row
    }
    home->level = level;
}

void mobile_home_first_page(MobileHome* home)
{
    home->level = PanelLevel::main_menu;
}

#include "mobile_home.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>   // SDL_GetTicks: the sidebar's slide

#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_MENU, _ROTATE
#include "touch_header.h"
#include "touch_list.h"
#include "touch_sidebar.h"
#include "touch_ui.h"

// Layout, in retro pixels (piccoletto's HOME and quick menu).
constexpr float MARGIN       = 8.0f;
constexpr float CARD_PADDING = 10.0f;
constexpr float MAIN_BUTTON  = 36.0f;   // LOAD GAME
constexpr float SMALL_BUTTON = 18.0f;   // CLEAR ALL
constexpr float GAME_ROW     = TOUCH_ROW_TWO_LINES;   // a recent game: two lines
constexpr float MENU_ROW     = TOUCH_ROW_ONE_LINE;    // an item in the sidebar
constexpr float ROW_GAP      = 4.0f;
constexpr float SECTION_GAP  = 8.0f;    // above a menu's name in the sidebar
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

// A recent game's row: its name, the core under it. A tap only selects it
// (Andrés: a game opening on a tap is bound for mistakes, a scroll or a
// stray touch): the selected row is outlined and has RESUME at its right,
// which starts the game (its automatic state, if it has one). Returns the
// row tapped; *resume RESUME.
static bool draw_game(const TouchUi* ui, const MobileGameRow* game, int32_t index, float x, float y, float width,
                      bool selected, const char* resume_label, bool* resume)
{
    char id[32];
    std::snprintf(id, sizeof(id), "##game%d", static_cast<int>(index));
    TouchRow row;
    row.name = game->name;
    row.detail = game->core;
    row.selected = selected;
    row.action = resume_label;
    TouchRowTap tap = touch_ui_row(ui, id, x, y, width, GAME_ROW, &row);
    *resume = tap == TouchRowTap::action;
    return tap == TouchRowTap::row;
}

// No recent games: one card that says so, LOAD GAME as its button
// (piccoletto's NO DEVICES YET).
static bool draw_empty(const TouchUi* ui, const Localization* strings, float x, float y, float width, float height)
{
    const RetroUiPalette* palette = &ui->palette;
    touch_ui_rect(ui, x, y, width, height, palette->panel_face);
    float inner_x = x + CARD_PADDING;
    float line = y + CARD_PADDING;
    touch_ui_text(ui, inner_x, line, piccolo_text(strings, Str::mobile_no_games), palette->text_highlight, TouchText::normal);
    line += touch_ui_text_height(ui, TouchText::normal) + 8.0f;
    touch_ui_text(ui, inner_x, line, piccolo_text(strings, Str::mobile_no_games_hint), palette->text_disabled,
                  TouchText::normal);
    line += touch_ui_text_height(ui, TouchText::normal) + 6.0f;
    touch_ui_text(ui, inner_x, line, piccolo_text(strings, Str::mobile_no_games_more), palette->text_disabled,
                  TouchText::normal);
    float button_y = y + height - CARD_PADDING - MAIN_BUTTON;
    return touch_ui_button(ui, "##empty_load", inner_x, button_y, width - 2.0f * CARD_PADDING, MAIN_BUTTON,
                           piccolo_text(strings, Str::mobile_load_game), TouchButton::primary, TouchText::normal);
}

// The games' list: one column upright, two sideways; scrolls when it doesn't fit.
// `first`: the first game listed (1 when the CONTINUE card shows games[0]);
// `columns`: two sideways, one when the card takes half the room.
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
    const char* resume_label = piccolo_text(state->strings, Str::continue_resume);
    touch_ui_push_clip(ui, x, y, width, height);
    for (int32_t i = first; i < state->game_count; i++)
    {
        int32_t column = (i - first) % columns;
        int32_t row = (i - first) / columns;
        float row_x = x + static_cast<float>(column) * (column_width + ROW_GAP);
        float row_y = y + static_cast<float>(row) * (GAME_ROW + ROW_GAP) - home->scroll;
        bool resume = false;
        if (draw_game(&list_ui, &state->games[i], i, row_x, row_y, column_width, home->selected == i, resume_label,
                      &resume))
        {
            home->selected = i;
        }
        if (resume)
        {
            action->picked = state->first_game_id + i;
        }
    }
    touch_ui_keep_focus_in_view(&focus, y, height, &home->scroll);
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
// as the screen allows with the words on a band over it. Returns its width.
static float draw_continue_cover(const TouchUi* ui, const MobileHomeState* state, float x, float y,
                                 MobileHomeAction* action)
{
    section_name(ui, x, y, piccolo_text(state->strings, Str::mobile_continue));
    float box_width = 0.0f;
    float box_height = 0.0f;
    mobile_home_cover_box(touch_ui_width(ui), touch_ui_height(ui), &box_width, &box_height);
    float drawn = 0.0f;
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
static float draw_continue(const TouchUi* ui, const MobileHomeState* state, float x, float y, float width, float room,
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
    ContinueViewButton pressed = continue_view_draw_card(ui, &card, x, card_y, width, &drawn);
    if (pressed != ContinueViewButton::none)
    {
        action->continue_pressed = pressed;
    }
    return card_y + drawn;
}

static void draw_home(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, MobileHomeAction* action)
{
    const Localization* strings = state->strings;
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    bool wide = landscape(ui);

    // The header: the name (a logo later) at the left, the icons at the right.
    touch_header_title(ui, "piccolo");
    if (touch_header_icon(ui, "##home_rotate", 0, HEADER_ICONS, PIXEL_FONT_UTF8_ROTATE))
    {
        action->rotate = true;
    }
    if (touch_header_icon(ui, "##home_menu", 1, HEADER_ICONS, PIXEL_FONT_UTF8_MENU))
    {
        action->open_menu = true;
    }

    float content_y = wide ? wide_content_y() : touch_header_bottom(ui) + 12.0f;
    if (state->game_count == 0)
    {
        float empty_height = wide ? height - content_y - MARGIN : 120.0f;
        if (draw_empty(ui, strings, MARGIN, content_y, width - 2.0f * MARGIN, empty_height))
        {
            action->picked = state->load_game_id;
        }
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
            float card_width = draw_continue_cover(ui, state, list_x, content_y, action);
            list_x += card_width + MARGIN;
            list_width = width - MARGIN - list_x;
            list_bottom = height - 2.0f * MARGIN - MAIN_BUTTON;
            button_x = list_x;
            button_width = list_width;
            columns = 1;
        }
        else
        {
            float room = list_bottom - content_y - SMALL_BUTTON - 6.0f - 2.0f * (GAME_ROW + ROW_GAP);
            list_y = draw_continue(ui, state, list_x, content_y, list_width, room, action) + 8.0f;
        }
    }

    // RECENT GAMES, CLEAR ALL at its right.
    const char* clear = piccolo_text(strings, Str::menu_clear_recents);
    float clear_width = touch_ui_text_width(ui, clear, TouchText::normal) + 12.0f;
    section_name(ui, list_x, list_y, piccolo_text(strings, Str::mobile_recent_games));
    if (touch_ui_button(ui, "##clear_recents", list_x + list_width - clear_width, list_y, clear_width, SMALL_BUTTON,
                        clear, TouchButton::normal, TouchText::normal))
    {
        action->picked = state->clear_recents_id;
    }
    list_y += SMALL_BUTTON + 6.0f;
    draw_games(home, ui, state, list_x, list_y, list_width, list_bottom - list_y, first, columns, action);

    float button_y = height - MARGIN - MAIN_BUTTON;
    // With the CONTINUE card RESUME is the main action, not LOAD GAME.
    TouchButton load_style = state->card != nullptr ? TouchButton::normal : TouchButton::primary;
    if (touch_ui_button(ui, "##load_game", button_x, button_y, button_width, MAIN_BUTTON,
                        piccolo_text(strings, Str::mobile_load_game), load_style, TouchText::normal))
    {
        action->picked = state->load_game_id;
    }
}

// ---------------------------------------------------------------------------
// The ☰ sidebar: the menus' names, then one menu's items (Andrés,
// 2026-11-25: "tap on game you get on the game menu and a back button to go
// back to the list")

// The sidebar's list just came: entry `which` (from 1; 0: RESUME, first when
// it's there) takes the focus if it's the one asked for, or any when the first
// is asked for.
static void focus_entry(MobileHome* home, int32_t which)
{
    if (home->focus_menu == 0 || (home->focus_menu > 0 && home->focus_menu == which))
    {
        touch_ui_focus_next();
        home->focus_menu = -1;
    }
}

// A row with a name and ▶ at its right: opens that menu's items.
static bool draw_menu_row(const TouchUi* ui, const char* id, const char* label, float x, float y, float width)
{
    TouchRow row;
    row.name = label;
    row.opens = true;
    return touch_ui_row(ui, id, x, y, width, MENU_ROW, &row) == TouchRowTap::row;
}

// One menu's items, a row each; a greyed item is drawn dim and takes no
// taps; separators are a gap; one that opens a menu has ▶. Returns the y under them.
static float draw_menu_items(MobileHome* home, const TouchUi* ui, const RetroUiMenu* menu, float x, float y, float width,
                             MobileHomeAction* action)
{
    for (int32_t i = 0; i < menu->item_count; i++)
    {
        const RetroUiMenuItem* item = &menu->items[i];
        if (item->id == RETRO_UI_MENU_SEPARATOR)
        {
            y += SECTION_GAP;
            continue;
        }
        char label[200];
        page_label(item->label, label, sizeof(label));
        char id[32];
        std::snprintf(id, sizeof(id), "##item%d", static_cast<int>(i));
        TouchRow row;
        row.name = label;
        row.enabled = item->enabled;
        row.opens = item->submenu > 0;
        if (item->enabled)
        {
            focus_entry(home, i + 1);
        }
        if (touch_ui_row(ui, id, x, y, width, MENU_ROW, &row) == TouchRowTap::row)
        {
            if (item->submenu > 0)
            {
                action->open_submenu = item->submenu;
                action->open_row = i + 1;
            }
            else
            {
                action->picked = item->id;
            }
        }
        y += MENU_ROW + ROW_GAP;
    }
    return y;
}

static void draw_sidebar(MobileHome* home, const TouchUi* ui, const MobileHomeState* state, uint64_t now_ms,
                         MobileHomeAction* action)
{
    float height = touch_ui_height(ui);
    int32_t open = state->menu_count > 0 ? home->submenu : 0;

    // It slides in over the screen, dimmed: a tap there closes it.
    float side_x = 0.0f;
    float side_width = 0.0f;
    if (touch_sidebar_begin(ui, "##mobile_menu", &home->sidebar, now_ms, &side_x, &side_width))
    {
        action->close_menu = true;
    }

    // Its header where the screen's is: MENU, or ◀ and the open menu's name;
    // X at the right closes it (Andrés, 2026-12-02).
    const char* title = open > 0 ? state->menus[open].label : piccolo_text(state->strings, Str::mobile_menu);
    TouchSidebarTap header = touch_sidebar_header(ui, side_x, side_width, title, open > 0, TouchSidebarClose::cross);
    if (header == TouchSidebarTap::back)
    {
        action->submenu_back = true;
    }
    else if (header == TouchSidebarTap::close)
    {
        action->close_menu = true;
    }

    float top = touch_sidebar_top(ui);
    float list_height = height - top;
    float x = side_x + MARGIN;
    float row_width = side_width - 2.0f * MARGIN;
    touch_ui_push_clip(ui, side_x, top, side_width, list_height);
    float y = top + SECTION_GAP - home->menu_scroll;
    // The keyboard's or gamepad's focus: the list scrolls to keep it in view.
    TouchFocus focus;
    TouchUi list_ui = *ui;
    list_ui.focus = &focus;

    if (open == 0)
    {
        // Over a paused game: back to it first (the pad is hidden while the
        // menu is up; Andrés, 2026-11-25: "no way to show it again"), a row
        // like the others in the highlight color.
        if (state->menu_in_game)
        {
            focus_entry(home, 0);
            if (touch_ui_button(&list_ui, "##menu_resume", x, y, row_width, MENU_ROW,
                                piccolo_text(state->strings, Str::menu_resume), TouchButton::primary, TouchText::normal))
            {
                action->close_menu = true;
            }
            y += MENU_ROW + SECTION_GAP;
        }
        // The menus by name, RECENT left out (it is HOME).
        for (int32_t m = 1; m < state->menu_count; m++)
        {
            char id[32];
            std::snprintf(id, sizeof(id), "##menu%d", static_cast<int>(m));
            focus_entry(home, m);
            if (draw_menu_row(&list_ui, id, state->menus[m].label, x, y, row_width))
            {
                action->open_submenu = m;
                action->open_row = m;
            }
            y += MENU_ROW + ROW_GAP;
        }
    }
    else
    {
        y = draw_menu_items(home, &list_ui, &state->menus[open], x, y, row_width, action);
    }
    float content = y + home->menu_scroll - top + MARGIN;
    touch_ui_keep_focus_in_view(&focus, top, list_height, &home->menu_scroll);
    touch_ui_drag_scroll(ui, &home->menu_drag, side_x, top, side_width, list_height, content, &home->menu_scroll);
    touch_ui_pop_clip();
    touch_sidebar_end();
}

// ---------------------------------------------------------------------------

void mobile_home_draw(MobileHome* home, const MobileHomeState* state, RetroUiFont* pixel_font, int32_t scale,
                      MobileHomeAction* action)
{
    *action = MobileHomeAction{};
    if (!state->home_shown || home->selected >= state->game_count)
    {
        home->selected = -1;   // a game runs (the list changes when it closes), or the list got shorter
    }
    // The sidebar slides in whenever it starts showing: from ☰, over a
    // paused game, or MENU > DEBUG's preview.
    uint64_t now_ms = SDL_GetTicks();
    if (state->menu_shown && !home->sidebar_was_shown)
    {
        home->focus_menu = 0;
        touch_sidebar_open(&home->sidebar, now_ms);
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
        draw_sidebar(home, &ui, state, now_ms, action);   // its own overlay
    }
}

void mobile_home_apply(MobileHome* home, const MobileHomeAction* action)
{
    if (action->open_menu)
    {
        home->menu_open = true;
        home->menu_scroll = 0.0f;
    }
    if (action->open_submenu > 0)
    {
        if (home->under_count < MOBILE_MENU_DEPTH)
        {
            home->under[home->under_count] = MobileMenuPage{home->submenu, action->open_row};
            home->under_count++;
        }
        home->submenu = action->open_submenu;
        home->focus_menu = 0;   // its first entry, not the row the focus was on
        home->menu_scroll = 0.0f;
    }
    if (action->submenu_back)
    {
        mobile_home_page_up(home);
    }
    // A pick leaves it as it is: what opens goes over it.
    if (action->close_menu)
    {
        home->menu_open = false;
        mobile_home_first_page(home);   // it opens on the menus' names every time
    }
}

bool mobile_home_page_up(MobileHome* home)
{
    if (home->under_count == 0)
    {
        return false;
    }
    home->under_count--;
    home->focus_menu = home->under[home->under_count].row;   // back on the row that opened it
    home->submenu = home->under[home->under_count].menu;
    home->menu_scroll = 0.0f;
    return true;
}

void mobile_home_first_page(MobileHome* home)
{
    home->submenu = 0;
    home->under_count = 0;
    home->menu_scroll = 0.0f;
}

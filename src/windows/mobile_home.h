#pragma once

// piccolo on a phone (PICCOLO_MOBILE, or --mobile on the desktop): HOME and
// the ☰ sidebar, in piccoletto's look (Andrés, 2026-11-25; mockup:
// https://claude.ai/artifact/JEs4eBAEwF6XthZ4PjPHS2).
//
//   HOME     the screen while no game runs, in place of the menu bar: the
//            header (piccolo at the left, ROTATE and ☰ at the right), the
//            CONTINUE card with the last game played (above the others, beside
//            them sideways), the other recent games as big rows, LOAD GAME at
//            the bottom. A row starts nothing: its game goes to the card with
//            its picture, the card's becomes the list's first; RESUME and
//            RESTART are only in the card (Andrés, 2026-12-03). No recent
//            games: a card that says so, with LOAD GAME.
//   ☰        a sidebar from the right with the menu bar's menus (the same
//            RetroUiMenu data app_menus.cpp builds for the bar, so items show,
//            grey and hide by the same rules), RECENT left out: it is HOME.
//            First the menus' names (GAME, SETTINGS, TOOLS, MISC); tapping
//            one shows its items, with ◀ back to the names.
//            Over a paused game (MAIN MENU with a game, nothing open) it is
//            always up, RESUME first; a tap outside or › goes back to the game.
//
// The windows the items open are the desktop's own, drawn as full-screen
// pages (retroui's page mode). A pick returns the menu bar's own item id, so
// app_ui.cpp applies it exactly as a pick on the bar.
//
// Split like every window: app_ui.cpp fills MobileHomeState (no GUI),
// mobile_home_draw draws and records what was tapped, mobile_home_apply
// follows it (no GUI); app_ui.cpp acts on the pick.

#include <cstdint>

#include "continue_view.h"
#include "localization.h"
#include "retro_ui.h"   // RetroUiMenu

#include "retro_ui_font.h"
#include "touch_columns.h"
#include "touch_list.h"      // TouchDrag
#include "touch_sidebar.h"   // TouchSidebar

// A page of ☰ under the one shown: back goes there, onto `row`.
struct MobileMenuPage
{
    int32_t menu = 0;
    int32_t row  = 0;
};

constexpr uint32_t MOBILE_MENU_DEPTH = 8;

struct MobileHome
{
    bool    menu_open   = false;   // the ☰ sidebar over HOME
    int32_t submenu     = 0;       // 0: the menus' names; else the menu open (its index in the menus)
    MobileMenuPage under[MOBILE_MENU_DEPTH];   // the pages it was reached through, the first one first
    uint32_t under_count = 0;
    int32_t focus_menu = -1;   // the sidebar's list just came: 0 its first entry, or that menu's row (back from it)
    float   scroll      = 0.0f;    // HOME's list, retro pixels
    float   menu_scroll = 0.0f;    // the sidebar's
    TouchDrag drag;                // HOME's list
    TouchColumns columns;          // sideways by keys: the card's buttons, the list
    bool home_was_shown = false;   // HOME showed last frame (its first button takes the focus when it starts showing)
    bool focus_first = false;      // the card's first button (no games: LOAD GAME) takes the focus
    bool focus_moving = false;     // ... this frame: the list doesn't follow the row that had it
    bool row_focused = false;      // the focus is on a game of the list (the button guide says PICK)
    TouchDrag menu_drag;           // the sidebar's
    TouchSidebar sidebar;          // the ☰ sidebar: it slides in each time it shows (78% upright, 62% sideways)
    bool sidebar_was_shown = false;   // it showed last frame (it slides in when it starts showing)
};

// A recent game's two lines.
struct MobileGameRow
{
    const char* name = "";   // "Super Mario World (USA)", or NO GAME for a core alone
    const char* core = "";   // "snes9x"
};

struct MobileHomeState
{
    const Localization* strings = nullptr;
    bool home_shown = false;    // HOME (no game runs)
    bool menu_shown = false;    // the ☰ sidebar
    bool menu_in_game = false;  // ... over a paused game: RESUME first, a tap outside resumes

    const MobileGameRow* games = nullptr;   // most recent first
    int32_t game_count = 0;
    int32_t load_game_id = 0;               // LOAD GAME's id
    int32_t clear_recents_id = 0;           // CLEAR ALL's id

    const RetroUiMenu* menus = nullptr;     // the menu bar's; menus[0] is RECENT (left out); after
                                            // menu_count, the ones items open
    int32_t menu_count = 0;

    // games[] in the order shown: order[0] in the card, the others in the
    // list (continue_panel.h); nullptr: as they are.
    const uint32_t* order = nullptr;
    // The CONTINUE card (continue_panel.h) of games[order[0]]; nullptr: none
    // this frame, every game is in the list.
    const ContinueViewCard* card = nullptr;
    bool front = false;  // nothing over HOME: the arrows are its own
    bool keys = false;   // a gamepad or a keyboard drives: HOME gives the focus (a finger has none)
};

struct MobileHomeAction
{
    int32_t picked = RETRO_UI_MENU_NONE;   // a menu item's, CLEAR ALL's or LOAD GAME's id
    int32_t chosen = -1;                   // a game of the list, to the card: its position in the order
    bool    rotate = false;                // the header's ROTATE
    bool    open_menu = false;             // the header's ☰
    bool    close_menu = false;            // ›, a tap outside, RESUME
    int32_t open_submenu = 0;              // a menu's name tapped, or an item that opens one: its index
    int32_t open_row     = 0;              // ... and the row tapped
    bool    submenu_back = false;          // ◀ in the sidebar's header: back to the names
    ContinueViewButton continue_pressed = ContinueViewButton::none;   // the CONTINUE card's button
};

// The CONTINUE card's width on HOME upright, for a screen `width` wide
// (touch retro pixels).
float mobile_home_card_width(float width);
// Sideways: the room for its picture (continue_view_cover_picture_size) on a
// `width` x `height` screen.
void mobile_home_cover_box(float width, float height, float* box_width, float* box_height);

// Draws HOME and the sidebar, each when shown. `scale`: the touch scale
// (touch_ui_scale_for).
void mobile_home_draw(MobileHome* home, const MobileHomeState* state, RetroUiFont* pixel_font, int32_t scale,
                      MobileHomeAction* action);

// Follows `action` (a game chosen for the card is the caller's). The sidebar opens with ☰ and closes with ›, X or a tap outside (a pick's
// window goes over it); a menu's name opens its items, ◀ goes back.
void mobile_home_apply(MobileHome* home, const MobileHomeAction* action);
// ☰ up a page: a menu's items back to the menu or the names that opened it.
// False: on its first page.
bool mobile_home_page_up(MobileHome* home);
// ☰ back on its first page (the menus' names).
void mobile_home_first_page(MobileHome* home);

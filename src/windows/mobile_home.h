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
//   ☰        the one panel's MAIN MENU, SETTINGS and TOOLS levels
//            (panel_levels.h): the QUICK MENU's side panel, its header,
//            strip, help bar and guide. MAIN MENU lists what the phone keeps
//            of the menu bar's GAME and MISC items (panel_main_menu_listed) in
//            full-width rows (the same RetroUiMenu data app_menus.cpp builds
//            for the bar, so items show, grey and hide by the same rules),
//            with headings where the bar has lines; SETTINGS its pages
//            (panel_settings_rows), the strip with the tabs of the level
//            under it; TOOLS the tools that need no game, in rows. The
//            strip's foot has MAIN MENU, SETTINGS and TOOLS.
//            Over a game (MAIN MENU or TOOLS picked in the QUICK MENU) ◀
//            goes back to the QUICK MENU; × and a tap beside it, to the game.

// The windows the items open are the desktop's own, drawn as full-screen
// pages (retroui's page mode). A pick returns the menu bar's own item id, so
// app_ui.cpp applies it exactly as a pick on the bar.
//
// Split like every window: app_ui.cpp fills MobileHomeState (no GUI),
// mobile_home_draw draws and records what was tapped, mobile_home_apply
// follows it (no GUI); app_ui.cpp acts on the pick.

#include <cstddef>
#include <cstdint>

#include "continue_view.h"
#include "localization.h"
#include "panel_levels.h"
#include "retro_ui.h"   // RetroUiMenu

#include "retro_ui_font.h"
#include "touch_columns.h"
#include "side_panel.h"
#include "touch_list.h"      // TouchDrag

constexpr uint32_t MOBILE_PANEL_ROWS = 64;    // the ☰ panel's rows, its headings included
constexpr size_t   MOBILE_PANEL_LABEL = 96;

struct MobileHome
{
    bool    menu_open   = false;   // the ☰ panel over HOME
    PanelLevel level    = PanelLevel::main_menu;   // ... on MAIN MENU, SETTINGS or TOOLS
    float   scroll      = 0.0f;    // HOME's list, retro pixels
    TouchDrag drag;                // HOME's list
    TouchColumns columns;          // sideways by keys: the card's buttons, the list
    bool home_was_shown = false;   // HOME showed last frame (its first button takes the focus when it starts showing)
    bool focus_first = false;      // the card's first button (no games: LOAD GAME) takes the focus
    bool focus_moving = false;     // ... this frame: the list doesn't follow the row that had it
    bool row_focused = false;      // the focus is on a game of the list (the button guide says PICK)
    SidePanel panel;               // the ☰ panel: it slides in each time it shows
    char labels[MOBILE_PANEL_ROWS][MOBILE_PANEL_LABEL] = {};   // its rows' labels this frame, without "..."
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
    bool menu_shown = false;    // the ☰ panel
    bool menu_in_game = false;  // ... over a paused game: × and a tap outside resume
    bool panel_back = false;    // ... with a level under it (the QUICK MENU): ◀ in its header
    bool panel_was_up = false;  // the one panel showed another level last frame: this one takes its place (no slide)
    PanelStrip strip;           // SETTINGS: the tabs of the level under it up the strip (the QUICK MENU's)

    const MobileGameRow* games = nullptr;   // most recent first
    int32_t game_count = 0;
    int32_t load_game_id = 0;               // LOAD GAME's id
    int32_t clear_recents_id = 0;           // CLEAR ALL's id

    const RetroUiMenu* menus = nullptr;     // the menu bar's; menus[0] is RECENT (left out: it is
                                            // HOME); after menu_count, the ones items open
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
    bool    close_menu = false;            // ×, a tap outside: everything closes
    bool    panel_back = false;            // ◀ in the panel's header: the level under it
    PanelLevel foot = PanelLevel::none;    // a tab of the strip's foot: that level
    int32_t level_tab = -1;                // SETTINGS: a tab of the level under it, that level on that page (PanelStripTab::page)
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

// Follows `action` (a game chosen for the card is the caller's; a foot tab
// and ◀ too: app_panel_switch). The panel opens with ☰ and closes with ×
// or a tap outside (a pick's window goes over it).
void mobile_home_apply(MobileHome* home, const MobileHomeAction* action);
// The ☰ panel on MAIN MENU, SETTINGS or TOOLS, from its first row.
void mobile_home_show_level(MobileHome* home, PanelLevel level);
// ☰ back on its first level (MAIN MENU).
void mobile_home_first_page(MobileHome* home);

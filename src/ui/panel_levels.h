#pragma once

// A phone's one panel (Andrés, 2026-12-20; mockup piccolo-agents
// docs/mockups/one-panel): on a phone the QUICK MENU, MAIN MENU, SETTINGS
// (with INPUT) and TOOLS are one panel, the QUICK MENU's side panel. Each is
// a level of it, with the same header, strip of tabs, help bar and button
// guide. Three tabs sit at the strip's foot whatever is open, MAIN MENU,
// SETTINGS and TOOLS, and switch between the levels; the open level's is lit.
//
//   QUICK MENU   a game runs: the panel opens here, its own tabs up the strip
//   SETTINGS     the gear at the foot: a list of SETTINGS' pages (GENERAL,
//                INTERFACE, VIDEO, LATENCY, SOUND, NETWORK, INPUT), one row
//                each, in the desktop menu's order (Andrés, 2026-12-21). A
//                row opens its page at the panel's place, ◀ comes back to the
//                list; a page with pages of its own (VIDEO, INPUT) has a PAGE
//                combo at its top that picks among them (settings_rail.h).
//                The strip keeps the level it came from (the QUICK MENU's tabs)
//   TOOLS        the tools that need no game, a plain list like MAIN MENU's,
//                no tabs of its own (Andrés, 2026-12-21); each opens its window,
//                as from the menu bar. PORT MANAGER, SCREEN MANAGER and GAME DVR
//                stay the QUICK MENU's (its GAME tab), as widgets of their own;
//                PAIR too (its REMOTE PLAY tab)
//   MAIN MENU    no tabs of its own: LOAD GAME, CLOSE GAME, the PICCOLO
//                group (DEBUG, ABOUT) and QUIT; the game's actions are the
//                QUICK MENU's (Andrés, 2026-12-21)
//
// Every level is drawn in the same frame: the side panel (side_panel.h),
// its header, strip, foot and help bar; a level that takes the place of
// another doesn't slide in again (side_panel_open_in_place), and SETTINGS'
// pages and INPUT's are drawn inside it, in its list's place (RetroUiHost,
// Andrés 2026-12-21: "todo es un solo stack"): one header, strip and help bar.
//
// Without a game HOME stays, and ☰ opens the panel on MAIN MENU.
// What is drawn where: the QUICK MENU (quick_menu.cpp), MAIN MENU, SETTINGS'
// list and TOOLS (mobile_home.cpp), the panel around SETTINGS' pages and
// INPUT's too, which their windows draw in its list's place. How a
// foot tab switches: app_ui_modes.cpp, app_panel_switch. No GUI here.

#include <cstdint>

#include "menus.h"          // MenuAction
#include "piccolo_text.h"   // Str

enum class PanelLevel
{
    none,
    quick_menu,
    main_menu,
    settings,
    tools,
};

constexpr uint32_t PANEL_FOOT_TABS = 3;   // MAIN MENU, SETTINGS, TOOLS
constexpr uint32_t PANEL_GLYPH_SIZE = 9;  // a glyph's rows (and columns)

struct PanelFootTab
{
    PanelLevel         level = PanelLevel::none;
    Str                name = Str::panel_main_menu;
    Str                help = Str::panel_main_menu_help;
    const char* const* glyph = nullptr;   // 9 rows of 9, '#' lit
};

// The strip a level drawn as a page shows (SETTINGS and INPUT on a phone,
// settings_rail.h): the tabs of the level it came from up the strip (the
// QUICK MENU's, Andrés 2026-12-20: SETTINGS is the gear at the foot, not a
// tab per page), then the foot when `foot`. A tab tapped goes back to that
// level on its page (`page`: the QUICK MENU's QuickMenuPage).
constexpr uint32_t PANEL_STRIP_TABS_MAX = 12;

struct PanelStripTab
{
    const char* const* glyph = nullptr;   // 9 rows of 9, '#' lit
    bool               enabled = true;
    int32_t            page = 0;
};

struct PanelStrip
{
    PanelStripTab tabs[PANEL_STRIP_TABS_MAX];
    uint32_t      count = 0;
    bool          foot = false;   // MAIN MENU, SETTINGS (lit) and TOOLS at its foot
};

// The strip's toggle (⇅): at its foot in place of the three tabs when they
// and the tabs above don't fit (panel_strip.h).
extern const char* const PANEL_GLYPH_TOGGLE[PANEL_GLYPH_SIZE];

// The foot's tab at `index` (0 .. PANEL_FOOT_TABS - 1), top to bottom.
PanelFootTab panel_foot_tab(uint32_t index);

// The foot tab that is lit while `level` is open (-1: none, the QUICK MENU).
int32_t panel_foot_lit(PanelLevel level);

// TOOLS on a phone lists the tools that need no game: false for the game's
// widgets (PORT MANAGER, SCREEN MANAGER, GAME DVR), which the QUICK MENU's
// GAME tab opens (Andrés, 2026-12-20), for PAIR, which its REMOTE PLAY tab
// has (2026-12-21), and for whatever isn't a tool.
bool panel_tool_listed(MenuAction action);

// MAIN MENU on a phone keeps LOAD GAME, CLOSE GAME, QUIT and the PICCOLO
// group (DEBUG, ABOUT) (Andrés, 2026-12-21): the game's actions and CORE
// SETTINGS are the QUICK MENU's.
bool panel_main_menu_listed(MenuAction action);

// SETTINGS' list on a phone: its pages in the desktop menu's order.
struct PanelSettingsRow
{
    MenuAction action = MenuAction::general;   // what it opens (as the menu bar's item)
    Str        name = Str::menu_general;
};
constexpr uint32_t PANEL_SETTINGS_ROWS = 7;
// Fills rows[PANEL_SETTINGS_ROWS]; returns how many.
uint32_t panel_settings_rows(PanelSettingsRow* rows);

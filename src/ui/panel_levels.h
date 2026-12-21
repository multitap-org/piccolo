#pragma once

// A phone's one panel (Andrés, 2026-12-20; mockup piccolo-agents
// docs/mockups/one-panel): on a phone the QUICK MENU, MAIN MENU, SETTINGS
// (with INPUT) and TOOLS are one panel, the QUICK MENU's side panel. Each is
// a level of it, with the same header, strip of tabs, help bar and button
// guide. Three tabs sit at the strip's foot whatever is open, MAIN MENU,
// SETTINGS and TOOLS, and switch between the levels; the open level's is lit.
//
//   QUICK MENU   a game runs: the panel opens here, its own tabs up the strip
//   SETTINGS     the gear at the foot; the strip keeps the level it came from
//                (the QUICK MENU's tabs), a PAGE combo picks SETTINGS' and
//                INPUT's pages (settings_rail.h)
//   TOOLS        the tools that need no game; each opens its window, as from
//                the menu bar. PORT MANAGER, SCREEN MANAGER and GAME DVR stay
//                the QUICK MENU's (its GAME tab), as widgets of their own
//   MAIN MENU    no tabs of its own: today's ☰ list, in full-width rows
//
// Without a game HOME stays, and ☰ opens the panel on MAIN MENU.
// What is drawn where: the QUICK MENU (quick_menu.cpp), MAIN MENU and TOOLS
// (mobile_home.cpp), SETTINGS and INPUT (their windows, as pages at the
// panel's place: retroui's rail draws the strip there). How a foot tab
// switches: app_ui_modes.cpp, app_panel_switch. No GUI here.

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

// The foot's tab at `index` (0 .. PANEL_FOOT_TABS - 1), top to bottom.
PanelFootTab panel_foot_tab(uint32_t index);

// The foot tab that is lit while `level` is open (-1: none, the QUICK MENU).
int32_t panel_foot_lit(PanelLevel level);

// TOOLS on a phone lists the tools that need no game: false for the game's
// widgets (PORT MANAGER, SCREEN MANAGER, GAME DVR), which the QUICK MENU's
// GAME tab opens (Andrés, 2026-12-20), and for whatever isn't a tool.
bool panel_tool_listed(MenuAction action);

// A tool's glyph in TOOLS' strip (nullptr: none).
const char* const* panel_tool_glyph(MenuAction action);

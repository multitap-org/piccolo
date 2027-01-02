#pragma once

// The menu bar: its data (the menus in the current language, RECENT) and
// what picking an item does.
// (app_menus.cpp; each function's comment is at its definition.)

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "libretro.h"
#include "menus.h"
#include "mobile_home.h"
#include "recent_games.h"
#include "retro_ui.h"

struct App;

// The menu bar's item ids: a MenuAction's number, or this plus the index of
// a game in RECENT.
constexpr int32_t MENU_ID_RECENT = 1000;

// Where they are on the bar: RECENT, then menus.h's.
constexpr int32_t MENU_BAR_RECENT = 0;
constexpr int32_t MENU_BAR_GAME = 1 + MENU_GAME;

// What the menus show of the app: built again when one of these changes (menus_update).
struct MenuFacts
{
    bool     running = false;       // a game runs (GAME's items, GAME DVR)
    bool     touch_shown = false;   // the touch controls show (GAME's HIDE INPUT OVERLAY)
    uint32_t statistics = 0;        // STATISTICS' level, the one with the check
    bool     rotates = false;       // the screen can turn (ROTATE enabled)
    bool     ports = false;         // the core has ports to show (TOOLS > PORT MANAGER enabled)
    bool     views = false;         // the game's views are laid out (TOOLS > SCREEN MANAGER enabled)
    bool     quick_used = false;    // the quick slot holds a state (QUICK LOAD greyed out if not)
    bool     undo_save = false;     // UNDO SAVE STATE enabled
    bool     undo_load = false;     // UNDO LOAD STATE too
};

// The menu bar and RECENT: what app_menus.cpp keeps between frames (app->menus.bar).
struct AppMenus
{
    int32_t     open_menu = RETRO_UI_MENU_NONE;   // the bar's menu to open now (MENU_BAR_...)
    // The RECENT menu: the games (<settings>/recent.cfg) and their labels,
    // rebuilt when the list or the language changes (not every frame).
    RecentGames              recent = {};
    std::string              recent_path;
    std::vector<std::string> recent_labels;
    std::vector<const char*> recent_label_pointers;
    std::vector<size_t>      recent_shown;   // RECENT's items: their index in recent.games
    std::vector<std::string>   recent_names;   // the phone's HOME: each game's name and core apart
    std::vector<std::string>   recent_cores;
    std::vector<MobileGameRow> recent_rows;
    // The menu bar as retroui draws it (rebuilt with the labels: language, RECENT).
    std::vector<std::string>     texts;   // the translated labels the items point to
    std::vector<RetroUiMenuItem> items;   // every menu's items, back to back
    std::vector<RetroUiMenu>     bar;     // the bar's (1 + menus_count()), then the menus their items open
    MenuFacts built;   // what they were built from
};

// The menu bar's data and RECENT
void menus_update(App* app);
// VIDEO > DISPLAY's full screen rows show (`panel_differs`: PiccoloWindow's).
bool display_screen_rows(bool panel_differs);
void refresh_recent_labels(App* app);
void remember_recent(App* app, const char* core_path, const char* content_path);

// What a pick does
void handle_menu_action(App* app, MenuAction action);
bool menu_action_usable(const App* app, MenuAction action);
void apply_menu_pick(App* app, int32_t picked);

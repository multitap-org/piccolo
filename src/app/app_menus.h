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

// The menu bar and RECENT: what app_menus.cpp keeps between frames (app->menus.bar).
struct AppMenus
{
    bool        open_first_menu = false;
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
    bool       built_paused = false;    // GAME > PAUSE read RESUME when the menus were built
    bool       built_menu_pauses = false;   // ...the menu paused the game (PAUSE WHILE THE MENU IS OPEN)
    bool       built_ports = false;     // the core had ports to show (TOOLS > PORT MANAGER enabled)
    bool       built_views = false;     // the game's views were laid out (TOOLS > SCREEN MANAGER enabled)
    bool       built_running = false;   // a game ran when the menus were built (GAME's items, GAME DVR)
    bool       built_experimental = false;    // MENU > DEBUG > EXPERIMENTAL FEATURES was on
    bool       built_panel_differs = false;   // Android: the panel's size and Android's differed (DISPLAY shown)
    bool       built_quick_used = false;   // the quick slot held a state then (QUICK LOAD greyed out if not)
    bool       built_undo_save = false;    // UNDO SAVE STATE was enabled when the menus were built
    bool       built_undo_load = false;    // UNDO LOAD STATE too
};

// The menu bar's data and RECENT
void build_menus(App* app);
// VIDEO > DISPLAY is listed (`panel_differs`: PiccoloWindow's).
bool display_page_listed(bool panel_differs);
// The menu pauses the game (PAUSE WHILE THE MENU IS OPEN; not when headless):
// GAME > PAUSE reads RESUME then and only goes back (Andrés, 2026-12-15).
bool menu_pauses_game(const App* app);
void refresh_recent_labels(App* app);
void remember_recent(App* app, const char* core_path, const char* content_path);

// What a pick does
void handle_menu_action(App* app, MenuAction action);
void apply_menu_pick(App* app, int32_t picked);

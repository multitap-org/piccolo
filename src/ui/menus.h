#pragma once

// What piccolo's menus contain: menus, their items and the action each item
// triggers. Only data; retro_ui.h draws it. What runs decides what shows
// (testing round 1, Andrés 2026-11-25; the order of the desktop round, 2026-12-15):
//
//   GAME, no game     LOAD GAME, START CORE (the desktop), CLOSE GAME (greyed),
//                     ---, QUIT
//   GAME, a game      RESUME, QUICK SAVE, QUICK LOAD, SAVE SLOTS, UNDO SAVE
//                     STATE, UNDO LOAD STATE (greyed with nothing to undo), TAKE
//                     SCREENSHOT, ---, SHOW / HIDE STATISTICS, SHOW / HIDE INPUT
//                     OVERLAY, ROTATE (Andrés, 2026-12-28), ---, CORE SETTINGS,
//                     CONTROLS, PICTURE (the QUICK MENU's pages, a window each
//                     on the desktop), ---, RESET, RELOAD, ---, LOAD GAME,
//                     START CORE, CLOSE GAME, ---, QUIT. On the desktop
//                     this is what the menu key opens, in the QUICK MENU's place
//                     (Andrés, 2026-12-27)
//   SETTINGS          GENERAL, INTERFACE, VIDEO (a menu of its own: PICTURE,
//                     DISPLAY with SYNC's rows), LATENCY, SOUND, NETWORK, INPUT:
//                     a window each. A phone, a console or a TV has one SETTINGS
//                     item, which opens its list of pages (panel_levels.h)
//   TOOLS             PORT MANAGER, SCREEN MANAGER, GAME DVR, INPUT OVERLAY
//                     MANAGER (the overlay's editor): the game's, greyed when
//                     they don't apply (the QUICK MENU's rules), ---, CORE MANAGER, CORE SETTINGS MANAGER, FILE
//                     MANAGER, ---, PAIR, NETPLAY
//   MISC              HELP, DEBUG, ABOUT
//
// A --- is a line between items.
// RECENT (app_menus.cpp builds it: the games, then CLEAR ALL) comes first.

#include <cstdint>

#include "piccolo_text.h"   // Str

enum class MenuAction
{
    none,
    resume,        // GAME > RESUME: back to the game, running, everything else closed
    load_game,
    start_core,    // GAME > START CORE (the desktop): STANDALONE CORES, a core started without a game
    close_game,    // GAME > CLOSE GAME (also QUICK MENU's)
    reset,         // GAME > RESET: the core's own reset
    hard_reset,    // GAME > RELOAD: the core and the game loaded again
    quick_save,    // GAME > QUICK SAVE: the quick slot (QUICK MENU's too)
    quick_load,    // GAME > QUICK LOAD
    save_state,    // the selected slot (the save / load hotkeys, a remote device's)
    load_state,
    save_slots,    // GAME > SAVE SLOTS (as its hotkey)
    save_file,     // GAME > SAVE FILE: which of its saves the game is played with
    undo_save_state,   // GAME > UNDO SAVE STATE: the slot saved last back as before (also its hotkey, a device's)
    undo_load_state,   // GAME > UNDO LOAD STATE: the game back as before the last state load
    screenshot,    // GAME > TAKE SCREENSHOT (also the screenshot hotkey)
    quit,
    general,
    interface,
    picture,       // SETTINGS > VIDEO >
    display,       // ... with SYNC's rows (Andrés, 2026-12-20)
    latency,
    sound,
    input,             // SETTINGS > INPUT (its GENERAL page on a phone or a console)
    input_interface,   // ... the others there, pages of their own
    input_hotkeys,
    input_devices,
    input_overlay,
    help,          // MISC > HELP (F1)
    tour,          // HELP's SHOW THE TOUR AGAIN
    about,
    debug_window,  // MISC > DEBUG
    recent_game,   // from the RECENT menu (see retro_ui_menu_bar)
    clear_recents, // RECENT > CLEAR ALL
    show_recents,  // RECENT > SHOW RECENTS (the desktop: the CONTINUE card)
    game_dvr,      // TOOLS > GAME DVR (the rewind DVR; also QUICK MENU's)
    port_manager,  // TOOLS > PORT MANAGER (as its hotkey; also QUICK MENU's)
    screen_manager,    // TOOLS > SCREEN MANAGER (as its hotkey; also QUICK MENU's)
    options_manager,   // TOOLS > CORE SETTINGS MANAGER (stored core options)
    cores,         // TOOLS > CORE MANAGER (the core downloader)
    share,         // TOOLS > FILE MANAGER (files with another piccolo)
    pair,          // TOOLS > PAIR... (both ways: with a host, with a client)
    guests,        // TOOLS > NETPLAY (the open rooms, and one for the running game)
    devices,       // TOOLS > DEVICES (connected and paired devices; was in SETTINGS > NETWORK)
    network,       // SETTINGS > NETWORK (listener, pairing, paired devices)
    game_core_settings,   // GAME > CORE SETTINGS, CONTROLS, PICTURE: the QUICK MENU's pages, for the game that runs
    game_controls,
    game_picture,
    touch_controls,   // GAME > SHOW / HIDE INPUT OVERLAY (also QUICK MENU's, as ROTATE)
    edit_layout,      // TOOLS > INPUT OVERLAY MANAGER
    rotate,
    statistics_off,   // GAME > STATISTICS >: its levels, in PICCOLO_STATISTICS_*'s order
    statistics_fps,
    statistics_detailed,
    statistics_timing,
    submenu,       // not an action: opens a menu (menus_item_submenu)
    separator,     // not an action: a line between items (its label isn't shown)
};

// When an item shows, by whether a game runs.
enum class MenuShown
{
    always,
    with_game,       // hidden while no game runs
    greyed_no_game,  // greyed out while no game runs (people see where it is)
    with_core_manager,   // listed only where the platform has a CORE MANAGER (platform.h)
    desktop,             // listed only on the desktop (not the phone's ☰, a console's or a TV's menu)
    pages,               // listed only where `desktop` isn't (the phone's ☰, a console's or a TV's menu)
    greyed_no_ports,     // greyed out while the core has no ports to show (PORT MANAGER's hotkey refuses then too)
    with_game_rotate,    // with a game; greyed out while the screen can't turn (a full screen on the desktop)
    greyed_no_views,     // greyed out unless the game's views are laid out (SCREEN MANAGER's hotkey refuses then too)
};

constexpr int32_t MENU_GAME = 0;   // the menu key's on the desktop
int32_t     menus_count();       // on the bar: the first ones
int32_t     menus_total();       // and the ones their items open
Str         menus_label(int32_t menu);
int32_t     menus_item_count(int32_t menu);
Str         menus_item_label(int32_t menu, int32_t item);
MenuAction  menus_item_action(int32_t menu, int32_t item);
int32_t     menus_item_submenu(int32_t menu, int32_t item);   // the menu it opens, or -1
MenuShown   menus_item_shown(int32_t menu, int32_t item);

// "LOAD GAME" etc., for logs (English on purpose).
const char* menu_action_name(MenuAction action);

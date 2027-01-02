#include "menus.h"

struct MenuItem
{
    Str         label;
    MenuAction  action;
    MenuShown   shown;
    int32_t     submenu = -1;   // MenuAction::submenu: the menu it opens (an index in MENUS)
};

// The menu an item opens, the first after the bar's in MENUS.
constexpr int32_t MENU_VIDEO = 4;
constexpr int32_t MENU_STATISTICS = 6;

struct Menu
{
    Str             label;
    const MenuItem* items;
    int32_t         item_count;
};

// The running game's first, RESUME at the top: the menu key opens this menu in
// a game (Andrés, 2026-12-27). Then loading, closing, QUIT.
static const MenuItem GAME_ITEMS[] = {
    { Str::menu_resume,      MenuAction::resume,      MenuShown::with_game },
    { Str::menu_quick_save,  MenuAction::quick_save,  MenuShown::with_game },
    { Str::menu_quick_load,  MenuAction::quick_load,  MenuShown::with_game },
    { Str::menu_save_slots,  MenuAction::save_slots,  MenuShown::with_game },
    { Str::menu_save_file,   MenuAction::save_file,   MenuShown::with_game },
    { Str::menu_undo_save_state, MenuAction::undo_save_state, MenuShown::with_game },   // greyed with nothing to undo (app_menus)
    { Str::menu_undo_load_state, MenuAction::undo_load_state, MenuShown::with_game },
    { Str::menu_screenshot,  MenuAction::screenshot,  MenuShown::with_game },
    { Str::menu_game,        MenuAction::separator,   MenuShown::with_game },   // what is on the screen: SHOW, or HIDE (app_menus)
    { Str::setting_statistics, MenuAction::submenu,   MenuShown::with_game, MENU_STATISTICS },
    { Str::quick_menu_show_touch, MenuAction::touch_controls, MenuShown::with_game },
    { Str::quick_menu_rotate, MenuAction::rotate,     MenuShown::with_game_rotate },
    { Str::menu_game,        MenuAction::separator,   MenuShown::with_game },
    { Str::menu_core_config, MenuAction::game_core_settings, MenuShown::with_game },
    { Str::menu_controls,    MenuAction::game_controls, MenuShown::with_game },
    { Str::menu_picture,     MenuAction::game_picture, MenuShown::with_game },
    { Str::menu_game,        MenuAction::separator,   MenuShown::with_game },
    { Str::menu_reset,       MenuAction::reset,       MenuShown::with_game },
    { Str::menu_hard_reset,  MenuAction::hard_reset,  MenuShown::with_game },
    { Str::menu_game,        MenuAction::separator,   MenuShown::with_game },
    { Str::menu_load_game,   MenuAction::load_game,   MenuShown::always },
    { Str::menu_start_core,  MenuAction::start_core,  MenuShown::desktop },
    { Str::menu_close_game,  MenuAction::close_game,  MenuShown::greyed_no_game },
    { Str::menu_game,        MenuAction::separator,   MenuShown::always },
    { Str::menu_quit,        MenuAction::quit,        MenuShown::always },
};

// INPUT stays here: a menu of its own would confuse people once a game runs.
// On a phone, a console or a TV it is one entry, SETTINGS, which opens its
// first page; the pages' tabs go from there (Andrés, 2026-12-20).
static const MenuItem CONFIG_ITEMS[] = {
    { Str::menu_general,   MenuAction::general,   MenuShown::desktop },
    { Str::menu_interface, MenuAction::interface, MenuShown::desktop },
    { Str::menu_video,     MenuAction::submenu,   MenuShown::desktop, MENU_VIDEO },
    { Str::menu_latency,   MenuAction::latency,   MenuShown::desktop },
    { Str::menu_sound,     MenuAction::sound,     MenuShown::desktop },
    { Str::menu_network,   MenuAction::network,   MenuShown::desktop },
    { Str::menu_input,     MenuAction::input,     MenuShown::desktop },
    { Str::menu_config,    MenuAction::general,   MenuShown::pages },
};

static const MenuItem VIDEO_ITEMS[] = {
    { Str::menu_picture, MenuAction::picture, MenuShown::always },
    { Str::menu_display, MenuAction::display, MenuShown::always },   // SYNC's rows too (Andrés, 2026-12-20)
};

// SETTINGS' STATISTICS, the one set with a check (Andrés, 2027-01-01).
static const MenuItem STATISTICS_ITEMS[] = {
    { Str::value_statistics_off,      MenuAction::statistics_off,      MenuShown::always },
    { Str::value_statistics_fps,      MenuAction::statistics_fps,      MenuShown::always },
    { Str::value_statistics_detailed, MenuAction::statistics_detailed, MenuShown::always },
    { Str::value_statistics_timing,   MenuAction::statistics_timing,   MenuShown::always },
};

// INPUT's tabs, pages of their own on a phone or a console (Andrés, 2026-12-07).
static const MenuItem INPUT_ITEMS[] = {
    { Str::input_tab_general,       MenuAction::input,           MenuShown::always },
    { Str::input_section_interface, MenuAction::input_interface, MenuShown::always },
    { Str::input_section_hotkeys,   MenuAction::input_hotkeys,   MenuShown::always },
    { Str::input_tab_overlay,       MenuAction::input_overlay,   MenuShown::always },
    { Str::input_tab_devices,       MenuAction::input_devices,   MenuShown::always },
};

// Tools (Andrés, 2026-12-15): the game's widgets (greyed when they don't
// apply, as the QUICK MENU hides them), the core and file tools, the
// network tools. Where there is no CORE MANAGER (platform.h) its item is not
// listed.
static const MenuItem TOOLS_ITEMS[] = {
    { Str::menu_port_manager,    MenuAction::port_manager,    MenuShown::greyed_no_ports },
    { Str::menu_screen_manager,  MenuAction::screen_manager,  MenuShown::greyed_no_views },
    { Str::menu_game_dvr,        MenuAction::game_dvr,        MenuShown::greyed_no_game },
    { Str::menu_overlay_manager, MenuAction::edit_layout,     MenuShown::greyed_no_game },
    { Str::menu_tools,           MenuAction::separator,       MenuShown::always },
    { Str::menu_cores,           MenuAction::cores,           MenuShown::with_core_manager },
    { Str::menu_options_manager, MenuAction::options_manager, MenuShown::always },
    { Str::menu_share,           MenuAction::share,           MenuShown::always },
    { Str::menu_tools,           MenuAction::separator,       MenuShown::always },
    { Str::menu_pair,            MenuAction::pair,            MenuShown::always },
    { Str::menu_guests,          MenuAction::guests,          MenuShown::always },
    { Str::menu_devices,         MenuAction::devices,         MenuShown::always },
};

static const MenuItem MISC_ITEMS[] = {
    { Str::menu_help,         MenuAction::help,         MenuShown::always },
    { Str::menu_debug_window, MenuAction::debug_window, MenuShown::always },
    { Str::menu_about,        MenuAction::about,        MenuShown::always },
};

static const Menu MENUS[] = {
    { Str::menu_game,   GAME_ITEMS,   static_cast<int32_t>(sizeof(GAME_ITEMS) / sizeof(GAME_ITEMS[0])) },
    { Str::menu_config, CONFIG_ITEMS, static_cast<int32_t>(sizeof(CONFIG_ITEMS) / sizeof(CONFIG_ITEMS[0])) },
    { Str::menu_tools,  TOOLS_ITEMS,  static_cast<int32_t>(sizeof(TOOLS_ITEMS) / sizeof(TOOLS_ITEMS[0])) },
    { Str::menu_misc,   MISC_ITEMS,   static_cast<int32_t>(sizeof(MISC_ITEMS) / sizeof(MISC_ITEMS[0])) },
    { Str::menu_video,  VIDEO_ITEMS,  static_cast<int32_t>(sizeof(VIDEO_ITEMS) / sizeof(VIDEO_ITEMS[0])) },   // MENU_VIDEO
    { Str::menu_input,  INPUT_ITEMS,  static_cast<int32_t>(sizeof(INPUT_ITEMS) / sizeof(INPUT_ITEMS[0])) },
    { Str::setting_statistics, STATISTICS_ITEMS, static_cast<int32_t>(sizeof(STATISTICS_ITEMS) / sizeof(STATISTICS_ITEMS[0])) },   // MENU_STATISTICS
};

constexpr int32_t MENU_TOTAL = static_cast<int32_t>(sizeof(MENUS) / sizeof(MENUS[0]));

int32_t menus_count()
{
    return MENU_VIDEO;   // the first one that isn't on it
}

int32_t menus_total()
{
    return MENU_TOTAL;
}

Str menus_label(int32_t menu)
{
    return MENUS[menu].label;
}

int32_t menus_item_count(int32_t menu)
{
    return MENUS[menu].item_count;
}

Str menus_item_label(int32_t menu, int32_t item)
{
    return MENUS[menu].items[item].label;
}

MenuAction menus_item_action(int32_t menu, int32_t item)
{
    return MENUS[menu].items[item].action;
}

int32_t menus_item_submenu(int32_t menu, int32_t item)
{
    return MENUS[menu].items[item].submenu;
}

MenuShown menus_item_shown(int32_t menu, int32_t item)
{
    return MENUS[menu].items[item].shown;
}

const char* menu_action_name(MenuAction action)
{
    switch (action)
    {
        case MenuAction::none:       return "NONE";
        case MenuAction::resume:     return "RESUME";
        case MenuAction::load_game:  return "LOAD GAME";
        case MenuAction::start_core: return "START CORE";
        case MenuAction::close_game: return "CLOSE GAME";
        case MenuAction::reset:      return "RESET";
        case MenuAction::hard_reset: return "RELOAD";
        case MenuAction::quick_save: return "QUICK SAVE";
        case MenuAction::quick_load: return "QUICK LOAD";
        case MenuAction::save_state: return "SAVE STATE";
        case MenuAction::load_state: return "LOAD STATE";
        case MenuAction::save_slots: return "SAVE SLOTS";
        case MenuAction::save_file:  return "SAVE FILE";
        case MenuAction::undo_save_state: return "UNDO SAVE STATE";
        case MenuAction::undo_load_state: return "UNDO LOAD STATE";
        case MenuAction::screenshot: return "TAKE SCREENSHOT";
        case MenuAction::quit:       return "QUIT";
        case MenuAction::general:    return "GENERAL";
        case MenuAction::interface:  return "INTERFACE";
        case MenuAction::picture:    return "PICTURE";
        case MenuAction::display:    return "DISPLAY";
        case MenuAction::latency:    return "LATENCY";
        case MenuAction::sound:      return "SOUND";
        case MenuAction::input:      return "INPUT";
        case MenuAction::input_interface: return "INPUT > INTERFACE";
        case MenuAction::input_hotkeys:   return "INPUT > HOTKEYS";
        case MenuAction::input_devices:   return "INPUT > DEVICES";
        case MenuAction::input_overlay:   return "INPUT > OVERLAY";
        case MenuAction::help:       return "HELP";
        case MenuAction::tour:       return "HELP > THE TOUR";
        case MenuAction::about:      return "ABOUT";
        case MenuAction::debug_window: return "DEBUG";
        case MenuAction::recent_game:  return "RECENT GAME";
        case MenuAction::clear_recents: return "CLEAR ALL";
        case MenuAction::show_recents: return "SHOW RECENTS";
        case MenuAction::game_dvr:     return "GAME DVR";
        case MenuAction::port_manager: return "PORT MANAGER";
        case MenuAction::screen_manager: return "SCREEN MANAGER";
        case MenuAction::options_manager: return "CORE SETTINGS MANAGER";
        case MenuAction::game_core_settings: return "CORE SETTINGS";
        case MenuAction::game_controls: return "CONTROLS";
        case MenuAction::game_picture: return "GAME > PICTURE";
        case MenuAction::touch_controls: return "INPUT OVERLAY";
        case MenuAction::edit_layout: return "INPUT OVERLAY MANAGER";
        case MenuAction::rotate:     return "ROTATE";
        case MenuAction::statistics_off: return "STATISTICS > OFF";
        case MenuAction::statistics_fps: return "STATISTICS > FPS";
        case MenuAction::statistics_detailed: return "STATISTICS > DETAILED";
        case MenuAction::statistics_timing: return "STATISTICS > TIMING";
        case MenuAction::cores:      return "CORE MANAGER";
        case MenuAction::share:      return "FILE MANAGER";
        case MenuAction::pair:       return "PAIR";
        case MenuAction::guests:     return "NETPLAY";
        case MenuAction::devices:    return "DEVICES";
        case MenuAction::network:    return "NETWORK";
        case MenuAction::separator:    return "SEPARATOR";
        default:                     return "?";
    }
}

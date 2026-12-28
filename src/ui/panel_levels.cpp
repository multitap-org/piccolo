#include "panel_levels.h"

PanelFootTab panel_foot_tab(uint32_t index)
{
    PanelFootTab tab;
    switch (index)
    {
        case 0:
            tab.level = PanelLevel::main_menu;
            tab.name = Str::panel_main_menu;
            tab.help = Str::panel_main_menu_help;
            tab.glyph = UiIcon::main_menu;
            break;
        case 1:
            tab.level = PanelLevel::settings;
            tab.name = Str::menu_config;
            tab.help = Str::panel_settings_help;
            tab.glyph = UiIcon::settings;
            break;
        default:
            tab.level = PanelLevel::tools;
            tab.name = Str::menu_tools;
            tab.help = Str::panel_tools_help;
            tab.glyph = UiIcon::tools;
            break;
    }
    return tab;
}

bool panel_tool_listed(MenuAction action)
{
    switch (action)
    {
        case MenuAction::cores:
        case MenuAction::options_manager:
        case MenuAction::share:
        case MenuAction::guests:
        case MenuAction::devices:
            return true;
        default:
            return false;
    }
}

bool panel_main_menu_listed(MenuAction action)
{
    switch (action)
    {
        case MenuAction::load_game:
        case MenuAction::close_game:
        case MenuAction::quit:
        case MenuAction::help:
        case MenuAction::debug_window:
        case MenuAction::about:
            return true;
        default:
            return false;
    }
}

uint32_t panel_settings_rows(PanelSettingsRow* rows)
{
    uint32_t count = 0;
    for (int32_t menu = 0; menu < menus_count(); menu++)
    {
        for (int32_t item = 0; menus_label(menu) == Str::menu_config && item < menus_item_count(menu); item++)
        {
            if (menus_item_shown(menu, item) != MenuShown::desktop || count == PANEL_SETTINGS_ROWS_MAX)
            {
                continue;
            }
            // (VIDEO, a menu of its own on the desktop: its first page.)
            int32_t submenu = menus_item_submenu(menu, item);
            rows[count].name = menus_item_label(menu, item);
            rows[count].action = submenu >= 0 ? menus_item_action(submenu, 0) : menus_item_action(menu, item);
            count++;
        }
    }
    return count;
}

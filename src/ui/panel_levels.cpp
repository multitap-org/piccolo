#include "panel_levels.h"

// The glyphs, drawn for piccolo ('#' lit), 9 x 9 as the QUICK MENU's.
static const char* const GLYPH_MAIN_MENU[PANEL_GLYPH_SIZE] = {
    ".........", "#########", "#########", ".........", "#########", "#########", ".........", "#########", "#########"};
static const char* const GLYPH_SETTINGS[PANEL_GLYPH_SIZE] = {
    "...###...", ".#.###.#.", "..#####..", "###...###", "###...###", "###...###", "..#####..", ".#.###.#.", "...###..."};
const char* const PANEL_GLYPH_TOGGLE[PANEL_GLYPH_SIZE] = {
    "..#......", ".###.....", "#.#.#....", "..#...#..", "..#...#..", "..#...#..", "....#.#.#", ".....###.", "......#.."};
static const char* const GLYPH_TOOLS[PANEL_GLYPH_SIZE] = {
    ".....###.", "....##...", "....#..##", "....#####", "...###...", "..###....", ".###.....", "###......", "##......."};

PanelFootTab panel_foot_tab(uint32_t index)
{
    PanelFootTab tab;
    switch (index)
    {
        case 0:
            tab.level = PanelLevel::main_menu;
            tab.name = Str::panel_main_menu;
            tab.help = Str::panel_main_menu_help;
            tab.glyph = GLYPH_MAIN_MENU;
            break;
        case 1:
            tab.level = PanelLevel::settings;
            tab.name = Str::menu_config;
            tab.help = Str::panel_settings_help;
            tab.glyph = GLYPH_SETTINGS;
            break;
        default:
            tab.level = PanelLevel::tools;
            tab.name = Str::menu_tools;
            tab.help = Str::panel_tools_help;
            tab.glyph = GLYPH_TOOLS;
            break;
    }
    return tab;
}

int32_t panel_foot_lit(PanelLevel level)
{
    for (uint32_t i = 0; i < PANEL_FOOT_TABS; i++)
    {
        if (panel_foot_tab(i).level == level)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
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
        case MenuAction::debug_window:
        case MenuAction::about:
            return true;
        default:
            return false;
    }
}

uint32_t panel_settings_rows(PanelSettingsRow* rows)
{
    static const PanelSettingsRow ROWS[PANEL_SETTINGS_ROWS] = {
        {MenuAction::general, Str::menu_general}, {MenuAction::interface, Str::menu_interface},
        {MenuAction::picture, Str::menu_video},   {MenuAction::latency, Str::menu_latency},
        {MenuAction::sound, Str::menu_sound},     {MenuAction::network, Str::menu_network},
        {MenuAction::input, Str::menu_input},
    };
    for (uint32_t i = 0; i < PANEL_SETTINGS_ROWS; i++)
    {
        rows[i] = ROWS[i];
    }
    return PANEL_SETTINGS_ROWS;
}

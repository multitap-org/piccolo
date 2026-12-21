#include "panel_levels.h"

// The glyphs, drawn for piccolo ('#' lit), 9 x 9 as the QUICK MENU's.
static const char* const GLYPH_MAIN_MENU[PANEL_GLYPH_SIZE] = {
    ".........", "#########", "#########", ".........", "#########", "#########", ".........", "#########", "#########"};
static const char* const GLYPH_SETTINGS[PANEL_GLYPH_SIZE] = {
    "...###...", ".#.###.#.", "..#####..", "###...###", "###...###", "###...###", "..#####..", ".#.###.#.", "...###..."};
static const char* const GLYPH_TOOLS[PANEL_GLYPH_SIZE] = {
    ".....###.", "....##...", "....#..##", "....#####", "...###...", "..###....", ".###.....", "###......", "##......."};
static const char* const GLYPH_CORES[PANEL_GLYPH_SIZE] = {
    ".#.#.#.#.", "#########", "##.....##", "##.###.##", "##.###.##", "##.###.##", "##.....##", "#########", ".#.#.#.#."};
static const char* const GLYPH_OPTIONS_MANAGER[PANEL_GLYPH_SIZE] = {
    "..#......", "#########", "..#......", ".........", "......#..", "#########", "......#..", ".........", "........."};
static const char* const GLYPH_FILES[PANEL_GLYPH_SIZE] = {
    ".........", "####.....", "#..#####.", "#.......#", "#########", "#.......#", "#.......#", "#########", "........."};
static const char* const GLYPH_PAIR[PANEL_GLYPH_SIZE] = {
    "###...###", "#.#...#.#", "#.#...#.#", "#.#####.#", "#.#...#.#", "#.#...#.#", "###...###", ".........", "........."};
static const char* const GLYPH_GUESTS[PANEL_GLYPH_SIZE] = {
    ".##...##.", "#..#.#..#", "#..#.#..#", ".##...##.", ".........", "####.####", "#..#.#..#", "#..#.#..#", "........."};
static const char* const GLYPH_DEVICES[PANEL_GLYPH_SIZE] = {
    "######.##", "#....#.##", "#....#.##", "#....#.##", "######.##", "..##...##", ".####..##", ".........", "........."};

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
    return panel_tool_glyph(action) != nullptr;
}

const char* const* panel_tool_glyph(MenuAction action)
{
    switch (action)
    {
        case MenuAction::cores:
            return GLYPH_CORES;
        case MenuAction::options_manager:
            return GLYPH_OPTIONS_MANAGER;
        case MenuAction::share:
            return GLYPH_FILES;
        case MenuAction::pair:
            return GLYPH_PAIR;
        case MenuAction::guests:
            return GLYPH_GUESTS;
        case MenuAction::devices:
            return GLYPH_DEVICES;
        default:
            return nullptr;
    }
}

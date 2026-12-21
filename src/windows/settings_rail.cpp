#include "settings_rail.h"

#include <cmath>

#include "input_window.h"   // INPUT_WINDOW_PAGES
#include "retro_ui_controls.h"
#include "side_panel.h"     // side_panel_width: the QUICK MENU's

// The glyphs (9 x 9, '#' lit), drawn for piccolo.
static const char* const GLYPH_GENERAL[9] = {
    "....#....", ".#.###.#.", "..#####..", ".##...##.", "###...###", ".##...##.", "..#####..", ".#.###.#.", "....#...."};
static const char* const GLYPH_INTERFACE[9] = {
    "#########", "#########", "#.......#", "#.###...#", "#.......#", "#.#####.#", "#.......#", "#########", "........."};
static const char* const GLYPH_PICTURE[9] = {
    "#########", "#.....###", "#.....###", "#...#...#", "#..###..#", "#.#####.#", "#########", ".........", "........."};
static const char* const GLYPH_DISPLAY[9] = {
    "#########", "#.......#", "#.......#", "#.......#", "#.......#", "#########", "....#....", "..#####..", "........."};
static const char* const GLYPH_LATENCY[9] = {
    "...###...", "....#....", "..#####..", ".#..#..#.", "#...#...#", "#...##..#", "#.......#", ".#.....#.", "..#####.."};
static const char* const GLYPH_SOUND[9] = {
    "....#....", "...##..#.", "####.#..#", "#...#.#.#", "#...#.#.#", "####.#..#", "...##..#.", "....#....", "........."};
static const char* const GLYPH_NETWORK[9] = {
    "...###...", "...#.#...", "...###...", "....#....", ".#######.", ".#.....#.", "###...###", "#.#...#.#", "###...###"};
static const char* const GLYPH_INPUT[9] = {
    ".........", ".#######.", "##.###.##", "#...#.#.#", "##.###.##", "#########", "###...###", "##.....##", "........."};
static const char* const GLYPH_INPUT_INTERFACE[9] = {
    "...###...", "...#.#...", "...#.#...", "####.####", "#.......#", "####.####", "...#.#...", "...#.#...", "...###..."};
static const char* const GLYPH_HOTKEYS[9] = {
    ".........", "#########", "#.#.#.#.#", "#########", "#.#.#.#.#", "#########", "#..###..#", "#########", "........."};
static const char* const GLYPH_DEVICES[9] = {
    "..#...#..", "..#...#..", ".#######.", ".#######.", ".#######.", "..#####..", "....#....", "....#....", "....#...."};
static const char* const GLYPH_OVERLAY[9] = {
    ".#######.", ".#.....#.", ".#.....#.", ".#.....#.", ".#######.", ".#.#..#..", ".###.#.#.", ".#.#..#..", ".#######."};

// By SettingsPage (SYNC is part of DISPLAY: Andrés, 2026-12-20).
static const char* const* const SETTINGS_GLYPHS[] = {GLYPH_GENERAL, GLYPH_INTERFACE, GLYPH_PICTURE, GLYPH_DISPLAY,
                                                    GLYPH_LATENCY, GLYPH_SOUND,     GLYPH_NETWORK};
// INPUT's, in its pages' order (INPUT_TAB_*: GENERAL, INTERFACE, HOTKEYS, OVERLAY, DEVICES).
static const char* const* const INPUT_GLYPHS[INPUT_WINDOW_PAGES] = {GLYPH_INPUT, GLYPH_INPUT_INTERFACE, GLYPH_HOTKEYS,
                                                                    GLYPH_OVERLAY, GLYPH_DEVICES};

uint32_t settings_rail_pages(SettingsPage* pages)
{
    static const SettingsPage ORDER[] = {SettingsPage::general, SettingsPage::interface, SettingsPage::picture,
                                         SettingsPage::display, SettingsPage::latency,   SettingsPage::sound,
                                         SettingsPage::network};
    uint32_t count = 0;
    for (SettingsPage page : ORDER)
    {
        pages[count++] = page;
    }
    return count;
}

float settings_rail_page_width(float screen_width, float screen_height, float block, bool phone)
{
    if ((!phone && screen_height <= screen_width) || block <= 0.0f)
    {
        return 0.0f;   // a console or a TV sideways: the whole screen, as before
    }
    return side_panel_width(std::floor(screen_width / block), std::floor(screen_height / block)) * block;
}

int32_t settings_rail_begin(int32_t open, bool foot, PanelLevel* foot_tapped)
{
    *foot_tapped = PanelLevel::none;
    SettingsPage pages[SETTINGS_RAIL_PAGES_MAX] = {};
    uint32_t count = settings_rail_pages(pages);
    RetroUiRailTab tabs[SETTINGS_RAIL_PAGES_MAX + INPUT_WINDOW_PAGES + PANEL_FOOT_TABS] = {};
    for (uint32_t i = 0; i < count; i++)
    {
        tabs[i].glyph = SETTINGS_GLYPHS[static_cast<uint32_t>(pages[i])];
    }
    for (int i = 0; i < INPUT_WINDOW_PAGES; i++)
    {
        tabs[count + static_cast<uint32_t>(i)].glyph = INPUT_GLYPHS[i];
    }
    tabs[count].divider = true;   // INPUT's pages after a thin line (the mockup)
    int total = static_cast<int>(count) + INPUT_WINDOW_PAGES;
    if (open >= 0 && open < total)
    {
        tabs[open].open = true;
    }
    int feet = foot ? static_cast<int>(PANEL_FOOT_TABS) : 0;
    for (int i = 0; i < feet; i++)
    {
        PanelFootTab tab = panel_foot_tab(static_cast<uint32_t>(i));
        tabs[total + i].glyph = tab.glyph;
        tabs[total + i].foot = true;
        tabs[total + i].open = tab.level == PanelLevel::settings;
    }
    int tapped = retro_ui_rail_begin(tabs, total + feet);
    if (tapped >= total)
    {
        PanelLevel level = panel_foot_tab(static_cast<uint32_t>(tapped - total)).level;
        *foot_tapped = level != PanelLevel::settings ? level : PanelLevel::none;
        return -1;
    }
    return tapped;
}

void settings_rail_end()
{
    retro_ui_rail_end();
}

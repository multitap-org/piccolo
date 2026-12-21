#include "settings_rail.h"

#include <cmath>
#include <cstdio>

#include "input_window.h"   // INPUT_WINDOW_PAGES, its pages' names
#include "panel_strip.h"    // the toggle: its rule and the group shown
#include "piccolo_text.h"
#include "retro_ui_controls.h"
#include "side_panel.h"     // side_panel_width: the QUICK MENU's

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

float settings_rail_page_width(float screen_width, float screen_height, float block, bool on_panel, bool phone)
{
    if (!on_panel || block <= 0.0f)
    {
        return 0.0f;   // the whole screen
    }
    // From the side panel's left edge (on the retro pixels' grid, as the
    // side panel is drawn) to the screen's right edge: the same frame.
    float columns = std::floor(screen_width / block);
    float wide = side_panel_width(columns, std::floor(screen_height / block), phone);
    return phone ? screen_width - (columns - wide) * block : wide * block;
}

Str settings_page_title(SettingsPage page)
{
    switch (page)
    {
        case SettingsPage::general:   return Str::tab_general;
        case SettingsPage::interface: return Str::tab_interface;
        case SettingsPage::picture:   return Str::tab_picture;
        case SettingsPage::display:   return Str::tab_display;
        case SettingsPage::latency:   return Str::section_latency;
        case SettingsPage::sound:     return Str::tab_sound;
        case SettingsPage::network:   return Str::net_title;
    }
    return Str::settings_title;
}

bool settings_rail_shown(const PanelStrip* strip)
{
    return strip->foot || strip->count > 0;
}

int32_t settings_rail_begin(const PanelStrip* strip, PanelLevel* foot_tapped)
{
    *foot_tapped = PanelLevel::none;
    RetroUiRailTab tabs[PANEL_STRIP_TABS_MAX + PANEL_FOOT_TABS] = {};
    // A low screen: the foot is the toggle, the rail shows the tabs or the
    // foot's (panel_strip_needs_toggle: the same rule as the side panel's).
    float room = retro_ui_rail_room();
    float needed = static_cast<float>(strip->count) * (RETRO_UI_RAIL_TAB + RETRO_UI_STRIP_TAB_GAP) +
                   retro_ui_strip_foot_height(RETRO_UI_RAIL_TAB, static_cast<int>(PANEL_FOOT_TABS));
    bool toggle = strip->foot && strip->count > 0 && needed > room;
    if (toggle)
    {
        bool foot_group = panel_strip_foot_group(PanelLevel::settings);
        int upper = foot_group ? static_cast<int>(PANEL_FOOT_TABS) : static_cast<int>(strip->count);
        for (int i = 0; i < upper; i++)
        {
            if (foot_group)
            {
                PanelFootTab tab = panel_foot_tab(static_cast<uint32_t>(i));
                tabs[i].glyph = tab.glyph;
                tabs[i].open = tab.level == PanelLevel::settings;
            }
            else
            {
                tabs[i].glyph = strip->tabs[i].glyph;
                tabs[i].enabled = strip->tabs[i].enabled;
            }
        }
        tabs[upper].glyph = PANEL_GLYPH_TOGGLE;
        tabs[upper].foot = true;
        int picked = retro_ui_rail_begin(tabs, upper + 1);
        if (picked == upper)
        {
            panel_strip_switch_group();
            return -1;
        }
        if (picked >= 0 && foot_group)
        {
            PanelLevel level = panel_foot_tab(static_cast<uint32_t>(picked)).level;
            *foot_tapped = level != PanelLevel::settings ? level : PanelLevel::none;
            return -1;
        }
        return picked >= 0 ? strip->tabs[picked].page : -1;
    }
    int total = static_cast<int>(strip->count);
    for (int i = 0; i < total; i++)
    {
        tabs[i].glyph = strip->tabs[i].glyph;
        tabs[i].enabled = strip->tabs[i].enabled;
    }
    int feet = strip->foot ? static_cast<int>(PANEL_FOOT_TABS) : 0;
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
    return tapped >= 0 ? strip->tabs[tapped].page : -1;
}

void settings_rail_end()
{
    retro_ui_rail_end();
}

int32_t settings_rail_page_row(const Localization* strings, int32_t current)
{
    SettingsPage pages[SETTINGS_RAIL_PAGES_MAX] = {};
    uint32_t settings_count = settings_rail_pages(pages);
    uint32_t total = settings_count + static_cast<uint32_t>(INPUT_WINDOW_PAGES);
    // INPUT's pages as their windows' titles say them: INPUT · GENERAL.
    char names[SETTINGS_RAIL_PAGES_MAX + INPUT_WINDOW_PAGES][96] = {};
    for (uint32_t i = 0; i < total; i++)
    {
        if (i < settings_count)
        {
            std::snprintf(names[i], sizeof(names[i]), "%s", piccolo_text(strings, settings_page_title(pages[i])));
        }
        else
        {
            std::snprintf(names[i], sizeof(names[i]), "%s \xC2\xB7 %s", piccolo_text(strings, Str::input_title),
                          piccolo_text(strings, input_window_page_label(static_cast<int>(i - settings_count))));
        }
    }
    uint32_t shown = current >= 0 && static_cast<uint32_t>(current) < total ? static_cast<uint32_t>(current) : 0;
    RetroUiRow row = {};
    row.id = "settings_page";
    row.label = piccolo_text(strings, Str::settings_page);
    row.help = piccolo_text(strings, Str::settings_page_help);
    int32_t picked = -1;
    retro_ui_row_begin(&row);
    if (retro_ui_begin_choice("value", names[shown]))
    {
        for (uint32_t i = 0; i < total; i++)
        {
            if (retro_ui_choice_item(i, names[i], i == shown))
            {
                picked = static_cast<int32_t>(i);
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_row_end(&row);
    return picked;
}

uint32_t settings_rail_group(SettingsPage page, SettingsPage* pages)
{
    if (page == SettingsPage::picture || page == SettingsPage::display)
    {
        pages[0] = SettingsPage::picture;
        pages[1] = SettingsPage::display;
        return 2;
    }
    pages[0] = page;
    return 1;
}

Str settings_rail_group_title(SettingsPage page)
{
    SettingsPage pages[SETTINGS_RAIL_PAGES_MAX] = {};
    return settings_rail_group(page, pages) > 1 ? Str::menu_video : settings_page_title(page);
}

int32_t settings_rail_sub_page_row(const Localization* strings, const char* const* names, uint32_t count, int32_t current)
{
    uint32_t shown = current >= 0 && static_cast<uint32_t>(current) < count ? static_cast<uint32_t>(current) : 0;
    RetroUiRow row = {};
    row.id = "settings_sub_page";
    row.label = piccolo_text(strings, Str::settings_page);
    row.help = piccolo_text(strings, Str::settings_sub_page_help);
    int32_t picked = -1;
    retro_ui_row_begin(&row);
    if (count > 0 && retro_ui_begin_choice("value", names[shown]))
    {
        for (uint32_t i = 0; i < count; i++)
        {
            if (retro_ui_choice_item(i, names[i], i == shown))
            {
                picked = static_cast<int32_t>(i);
            }
        }
        retro_ui_end_choice();
    }
    retro_ui_row_end(&row);
    return picked;
}

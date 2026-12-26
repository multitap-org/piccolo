#include "settings_pages.h"

#include "piccolo_text.h"
#include "retro_ui_controls.h"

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
        case SettingsPage::streaming: return Str::tab_streaming;
    }
    return Str::settings_title;
}

Str settings_page_tab(SettingsPage page)
{
    return page == SettingsPage::network ? Str::tab_general : settings_page_title(page);
}

uint32_t settings_pages_group(SettingsPage page, SettingsPage* pages)
{
    if (page == SettingsPage::picture || page == SettingsPage::display)
    {
        pages[0] = SettingsPage::picture;
        pages[1] = SettingsPage::display;
        return 2;
    }
    if (page == SettingsPage::network || page == SettingsPage::streaming)
    {
        pages[0] = SettingsPage::network;
        pages[1] = SettingsPage::streaming;
        return 2;
    }
    pages[0] = page;
    return 1;
}

Str settings_pages_group_title(SettingsPage page)
{
    switch (page)
    {
        case SettingsPage::picture:
        case SettingsPage::display:
            return Str::menu_video;
        case SettingsPage::streaming:
            return Str::net_title;
        default:
            return settings_page_title(page);
    }
}

int32_t settings_pages_row(const Localization* strings, const char* const* names, uint32_t count, int32_t current)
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

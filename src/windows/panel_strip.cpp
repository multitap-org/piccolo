#include "panel_strip.h"

#include <cstdio>

#include "piccolo_text.h"
#include "retro_ui_controls.h"   // RETRO_UI_STRIP_TAB_GAP

float panel_strip_draw_tabs(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const PanelStrip* strip, float y,
                            float strip_width, float tab_height, int32_t* page)
{
    for (uint32_t i = 0; i < strip->count && i < PANEL_STRIP_TABS_MAX; i++)
    {
        char id[24];
        std::snprintf(id, sizeof(id), "##level_tab%u", i);
        SidePanelItem tab;
        tab.enabled = strip->tabs[i].enabled;
        if (side_panel_glyph_tab(ui, panel, frame, id, frame->x + 1.0f, y, strip_width - 1.0f, tab_height,
                                 strip->tabs[i].glyph, &tab))
        {
            *page = strip->tabs[i].page;
        }
        y += tab_height + RETRO_UI_STRIP_TAB_GAP;
    }
    return y;
}

PanelLevel panel_strip_draw_foot(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                                 PanelLevel open, float strip_width, float tab_height)
{
    PanelLevel tapped = PanelLevel::none;
    float y = side_panel_strip_foot_begin(ui, frame, strip_width);
    for (uint32_t i = 0; i < PANEL_FOOT_TABS; i++)
    {
        PanelFootTab foot = panel_foot_tab(i);
        char id[16];
        std::snprintf(id, sizeof(id), "##foot%u", i);
        SidePanelItem tab;
        tab.name = piccolo_text(strings, foot.name);
        tab.help = piccolo_text(strings, foot.help);
        tab.open_tab = foot.level == open;
        if (side_panel_glyph_tab(ui, panel, frame, id, frame->x + 1.0f, y, strip_width - 1.0f, tab_height, foot.glyph, &tab) &&
            foot.level != open)
        {
            tapped = foot.level;
        }
        y += tab_height + RETRO_UI_STRIP_TAB_GAP;
    }
    side_panel_strip_foot_end(frame);
    return tapped;
}

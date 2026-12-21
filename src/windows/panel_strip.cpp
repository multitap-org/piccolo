#include "panel_strip.h"

#include <cstdio>

#include "imgui.h"   // ImGui::GetFrameCount: the panel opened again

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

bool panel_strip_needs_toggle(const SidePanelFrame* frame, float top, uint32_t tab_count, float tab_height)
{
    float tabs = SIDE_PANEL_GAP + static_cast<float>(tab_count) * (tab_height + RETRO_UI_STRIP_TAB_GAP);
    float foot = side_panel_strip_foot_height(tab_height, static_cast<int32_t>(PANEL_FOOT_TABS));
    return tab_count > 0 && tabs + foot > frame->strip_bottom - top;
}

// The group shown with the toggle: one for the one panel, whatever level draws it.
struct StripGroup
{
    bool       foot = false;
    PanelLevel level = PanelLevel::none;
    int        frame = -10;   // the last frame it was asked in
};
static StripGroup g_group;

bool panel_strip_foot_group(PanelLevel open)
{
    int frame = ImGui::GetFrameCount();
    bool shown_before = frame == g_group.frame || frame == g_group.frame + 1;
    if (!shown_before || open != g_group.level)
    {
        g_group.foot = open != PanelLevel::none && open != PanelLevel::quick_menu;
        g_group.level = open;
    }
    g_group.frame = frame;
    return g_group.foot;
}

void panel_strip_switch_group()
{
    g_group.foot = !g_group.foot;
}

float panel_strip_draw_foot_up(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                               PanelLevel open, float y, float strip_width, float tab_height, PanelLevel* tapped)
{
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
            *tapped = foot.level;
        }
        y += tab_height + RETRO_UI_STRIP_TAB_GAP;
    }
    return y;
}

void panel_strip_draw_toggle(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                             bool foot_group, float strip_width, float tab_height)
{
    float y = side_panel_strip_foot_begin(ui, frame, strip_width);
    SidePanelItem tab;
    tab.name = piccolo_text(strings, Str::panel_toggle);
    tab.help = piccolo_text(strings, foot_group ? Str::panel_toggle_help_quick : Str::panel_toggle_help_foot);
    if (side_panel_glyph_tab(ui, panel, frame, "##strip_toggle", frame->x + 1.0f, y, strip_width - 1.0f, tab_height,
                             PANEL_GLYPH_TOGGLE, &tab))
    {
        g_group.foot = !foot_group;
    }
    side_panel_strip_foot_end(frame);
}

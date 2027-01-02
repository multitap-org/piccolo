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
        tab.open_tab = strip->tabs[i].open;
        if (side_panel_glyph_tab(ui, panel, frame, id, frame->x + 1.0f, y, strip_width - 1.0f, tab_height,
                                 strip->tabs[i].glyph, &tab))
        {
            *page = strip->tabs[i].page;
        }
        y += tab_height + RETRO_UI_STRIP_TAB_GAP;
    }
    return y;
}

bool panel_strip_needs_toggle(const SidePanelFrame* frame, float top, uint32_t tab_count, float tab_height)
{
    float tabs = SIDE_PANEL_GAP + static_cast<float>(tab_count) * (tab_height + RETRO_UI_STRIP_TAB_GAP);
    float foot = side_panel_strip_foot_height(tab_height, static_cast<int32_t>(PANEL_FOOT_TABS));
    return tab_count > 0 && tabs + foot > frame->strip_bottom - top;
}

bool panel_strip_foot_group(PanelStripGroup* group, PanelLevel open)
{
    int frame = ImGui::GetFrameCount();
    bool shown_before = frame == group->frame || frame == group->frame + 1;
    if (!shown_before || open != group->level)
    {
        group->foot = open != PanelLevel::none && open != PanelLevel::quick_menu;
        group->level = open;
    }
    group->frame = frame;
    return group->foot;
}

PanelStripPlan panel_strip_plan(PanelStripGroup* group, SidePanelFrame* frame, PanelLevel open, float top, uint32_t tab_count,
                                float width, float tab_height)
{
    PanelStripPlan plan;
    plan.level = open;
    plan.toggle = panel_strip_needs_toggle(frame, top, tab_count, tab_height);
    plan.foot_group = plan.toggle && panel_strip_foot_group(group, open);
    plan.width = width;
    plan.tab_height = tab_height;
    frame->strip_foot = side_panel_strip_foot_height(tab_height, plan.toggle ? 1 : static_cast<int32_t>(PANEL_FOOT_TABS));
    return plan;
}

float panel_strip_draw_foot_up(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                               const PanelStripPlan* plan, float y, PanelLevel* tapped)
{
    for (uint32_t i = 0; i < PANEL_FOOT_TABS; i++)
    {
        PanelFootTab foot = panel_foot_tab(i);
        char id[16];
        std::snprintf(id, sizeof(id), "##foot%u", i);
        SidePanelItem tab;
        tab.name = piccolo_text(strings, foot.name);
        tab.help = piccolo_text(strings, foot.help);
        tab.open_tab = foot.level == plan->level;
        if (side_panel_glyph_tab(ui, panel, frame, id, frame->x + 1.0f, y, plan->width - 1.0f, plan->tab_height, foot.glyph,
                                 &tab) &&
            foot.level != plan->level)
        {
            *tapped = foot.level;
        }
        y += plan->tab_height + RETRO_UI_STRIP_TAB_GAP;
    }
    return y;
}

void panel_strip_draw_foot(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                           const PanelStripPlan* plan, PanelStripGroup* group, PanelLevel* tapped)
{
    float y = side_panel_strip_foot_begin(ui, frame, plan->width);
    if (!plan->toggle)
    {
        panel_strip_draw_foot_up(ui, panel, frame, strings, plan, y, tapped);
        side_panel_strip_foot_end(frame);
        return;
    }
    SidePanelItem tab;
    tab.name = piccolo_text(strings, Str::panel_toggle);
    tab.help = piccolo_text(strings, plan->foot_group ? Str::panel_toggle_help_quick : Str::panel_toggle_help_foot);
    if (side_panel_glyph_tab(ui, panel, frame, "##strip_toggle", frame->x + 1.0f, y, plan->width - 1.0f, plan->tab_height,
                             UiIcon::toggle, &tab))
    {
        group->foot = !plan->foot_group;
    }
    side_panel_strip_foot_end(frame);
}

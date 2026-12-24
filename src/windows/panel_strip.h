#pragma once

// A phone's one panel (panel_levels.h): its strip's parts that every level
// draws the same, on the side panel (side_panel.h). The QUICK MENU, MAIN
// MENU, SETTINGS' list, the pages of SETTINGS and INPUT drawn in the panel
// (mobile_home.h, `hosted`) and TOOLS call these, so the strip is one drawing
// whatever level is up (Andrés, 2026-12-21: one panel, only its content
// changes).

#include <cstdint>

#include "localization.h"
#include "panel_levels.h"
#include "side_panel.h"

// The tabs of the level under this one (a PanelStrip: the QUICK MENU's),
// from `y` down the strip begun with side_panel_strip_begin. Returns the y
// under the last; a tab tapped sets *page (PanelStripTab::page), else it
// stays.
float panel_strip_draw_tabs(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const PanelStrip* strip, float y,
                            float strip_width, float tab_height, int32_t* page);

// The strip's width and a tab's height under a finger (the QUICK MENU has
// smaller ones with a gamepad).
constexpr float PANEL_STRIP_TOUCH = 28.0f;
constexpr float PANEL_TAB_TOUCH = 24.0f;

// A low screen (Andrés, 2026-12-21, mockup piccolo-agents
// docs/mockups/strip-toggle): when the strip's tabs and the foot's three
// don't fit together, the foot becomes one tab, the toggle (⇅), pinned at the
// bottom, which switches the strip between the two groups. The same rule for
// every panel with a foot (the QUICK MENU, HOME's ☰).

// With the toggle: the group a panel's strip shows. It starts on the open
// level's (the QUICK MENU: its tabs), again when the level changes or the
// panel opens. Kept by each panel between frames.
struct PanelStripGroup
{
    bool       foot = false;   // the foot's tabs, else the ones above
    PanelLevel level = PanelLevel::none;
    int        frame = -10;    // the last frame it was drawn in
};

// How a strip is drawn this frame.
struct PanelStripPlan
{
    PanelLevel level = PanelLevel::none;   // the open one (none: the QUICK MENU)
    bool       toggle = false;             // the foot is the toggle
    bool       foot_group = false;         // ... and the strip shows the foot's tabs, not the ones above
    float      width = 0.0f;
    float      tab_height = 0.0f;
};

// True when `tab_count` tabs and the foot don't fit between `top` and the strip's bottom.
bool panel_strip_needs_toggle(const SidePanelFrame* frame, float top, uint32_t tab_count, float tab_height);
// The group shown this frame, once a frame.
bool panel_strip_foot_group(PanelStripGroup* group, PanelLevel open);

// Before side_panel_strip_begin, once a frame: the plan, and the foot's room (frame->strip_foot).
PanelStripPlan panel_strip_plan(PanelStripGroup* group, SidePanelFrame* frame, PanelLevel open, float top, uint32_t tab_count,
                                float width, float tab_height);
// With plan->foot_group: the foot's tabs up the strip, from `y`. Returns the y
// under the last; one tapped that isn't the open level sets *tapped.
float panel_strip_draw_foot_up(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                               const PanelStripPlan* plan, float y, PanelLevel* tapped);
// After side_panel_strip_end: the strip's foot, MAIN MENU, SETTINGS and TOOLS,
// the open one lit; or the toggle. One tapped that isn't open sets *tapped.
void panel_strip_draw_foot(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                           const PanelStripPlan* plan, PanelStripGroup* group, PanelLevel* tapped);

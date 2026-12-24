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

// The strip's foot, after side_panel_strip_end: MAIN MENU, SETTINGS and
// TOOLS, the one `open` lit (none: the QUICK MENU). Returns the level of the
// tab tapped, none when none or the open one.
PanelLevel panel_strip_draw_foot(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                                 PanelLevel open, float strip_width, float tab_height);

// A low screen (Andrés, 2026-12-21, mockup piccolo-agents
// docs/mockups/strip-toggle): when the strip's `tab_count` tabs and the
// foot's three don't fit together between `top` and the strip's bottom, the
// foot becomes one tab, the toggle (⇅), pinned at the bottom, which switches
// the strip between the two groups. True then. The same rule for every
// panel with a foot (the QUICK MENU, HOME's ☰).
bool panel_strip_needs_toggle(const SidePanelFrame* frame, float top, uint32_t tab_count, float tab_height);

// With the toggle: the group the strip shows, the foot's (true) or the tabs
// above's. It starts on the open level's (`open`; none: the QUICK MENU, its
// tabs), again when the level changes or the panel opens. Once a frame.
bool panel_strip_foot_group(PanelLevel open);
// The toggle tapped: the strip shows the other group.
void panel_strip_switch_group();

// The foot's three tabs up the strip (the toggle showing them), from `y`.
// Returns the y under the last; one tapped that isn't `open` sets *tapped.
float panel_strip_draw_foot_up(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                               PanelLevel open, float y, float strip_width, float tab_height, PanelLevel* tapped);

// The toggle at the strip's foot (frame->strip_foot kept for one tab);
// tapped, the strip shows the other group. `foot_group`: the group shown.
void panel_strip_draw_toggle(const TouchUi* ui, SidePanel* panel, SidePanelFrame* frame, const Localization* strings,
                             bool foot_group, float strip_width, float tab_height);

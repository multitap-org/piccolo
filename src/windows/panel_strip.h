#pragma once

// A phone's one panel (panel_levels.h): its strip's parts that every level
// draws the same, on the side panel (side_panel.h). The QUICK MENU, MAIN
// MENU, SETTINGS' list and TOOLS call these, so the strip is one drawing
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

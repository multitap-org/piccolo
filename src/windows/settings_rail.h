#pragma once

// SETTINGS on a phone, a console or a TV (Andrés, 2026-12-20): the QUICK
// MENU's look. Each page is a window as wide as the QUICK MENU (90% of an
// upright screen, all of a sideways one), over the game with its background.
//
// Version 2 (Andrés, 2026-12-20): SETTINGS is one level, not a tab per page.
// On a phone it is the gear at the strip's foot, and the strip keeps the
// level it came from (the QUICK MENU's tabs, panel_levels.h). At the top of
// the list a PAGE combo picks the page, SETTINGS' then INPUT's; L / R still
// walk them. A console or a TV has no strip, only the combo.

#include <cstdint>

#include "localization.h"
#include "panel_levels.h"
#include "settings_window.h"   // SettingsPage

constexpr uint32_t SETTINGS_RAIL_PAGES_MAX = 8;

// SETTINGS' pages in the order shown.
uint32_t settings_rail_pages(SettingsPage* pages);

// A page window's width, window pixels (0: the whole screen). On a phone it
// is the QUICK MENU's, upright and sideways: the panel's (side_panel_width).
float settings_rail_page_width(float screen_width, float screen_height, float block, bool phone);

// The strip has something to show (a phone's panel): settings_rail_begin then.
bool settings_rail_shown(const PanelStrip* strip);

// The strip, inside a page window just begun: `strip`'s tabs up it, the foot
// with SETTINGS lit. Returns the page of the tab tapped (PanelStripTab::page),
// -1 when none; a foot tab tapped is *foot_tapped (else none). End with
// settings_rail_end() before the window ends.
int32_t settings_rail_begin(const PanelStrip* strip, PanelLevel* foot_tapped);
void    settings_rail_end();

// The PAGE row at the top of the list: a combo of SETTINGS' pages
// (settings_rail_pages) then INPUT's (INPUT · GENERAL ...). `current` is the
// page shown, counted over both. Returns the one picked in that count, -1
// when none.
int32_t settings_rail_page_row(const Localization* strings, int32_t current);

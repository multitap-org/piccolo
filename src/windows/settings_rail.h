#pragma once

// SETTINGS on a phone, a console or a TV (Andrés, 2026-12-20 and 2026-12-21):
// the QUICK MENU's look. SETTINGS is a list of its pages in the one panel
// (mobile_home.h, panel_settings_rows). A row opens its page here, titled
// with the page's name; ◀ goes back to the list. Only a page with pages of
// its own (VIDEO: PICTURE, DISPLAY; INPUT: its five) has a PAGE combo at its
// top, which picks among them (settings_rail_sub_page_row); L / R walk them.
// Each page is drawn inside the one panel, in its list's place (RetroUiHost,
// mobile_home.h): the panel's header, strip and help bar are around it. The
// rail below is for a page drawn without the panel (one open under the
// panel's top level).

#include <cstdint>

#include "localization.h"
#include "panel_levels.h"
#include "settings_window.h"   // SettingsPage

constexpr uint32_t SETTINGS_RAIL_PAGES_MAX = 8;

// A page window's width, window pixels: the QUICK MENU's, upright and sideways
// (side_panel_width, `phone` its phone share).
float settings_rail_page_width(float screen_width, float screen_height, float block, bool phone);

// The strip has something to show (a phone's panel): settings_rail_begin then.
bool settings_rail_shown(const PanelStrip* strip);

// The strip, inside a page window just begun: `strip`'s tabs up it, the foot
// with SETTINGS lit. Returns the page of the tab tapped (PanelStripTab::page),
// -1 when none; a foot tab tapped is *foot_tapped (else none). End with
// settings_rail_end() before the window ends.
int32_t settings_rail_begin(const PanelStrip* strip, PanelLevel* foot_tapped);
void    settings_rail_end();

// The pages shown together with `page` (VIDEO's PICTURE and
// DISPLAY), in their order; 1 when it stands alone.
uint32_t settings_rail_group(SettingsPage page, SettingsPage* pages);
// ... the group's name, the page's title on the panel (VIDEO, GENERAL ...).
Str settings_rail_group_title(SettingsPage page);

// The PAGE row inside a page with pages of its own: a combo of their
// `count` names, `current` shown. Returns the one picked, -1 when none.
int32_t settings_rail_sub_page_row(const Localization* strings, const char* const* names, uint32_t count, int32_t current);

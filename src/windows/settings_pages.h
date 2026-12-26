#pragma once

// SETTINGS' and INPUT's pages: their names and groups, and how they are on a
// phone, a console or a TV (Andrés, 2026-12-21). SETTINGS is a list of its pages
// in the one panel there (mobile_home.h, panel_settings_rows); a row opens its
// page inside the panel, in the list's place (RetroUiHost): the header with the
// page's name, the strip and the help bar are the panel's, and ◀ goes back to
// the list. A page with pages of its own (VIDEO: PICTURE, DISPLAY; NETWORK:
// GENERAL, STREAMING; INPUT: its five) has a PAGE combo at its top (settings_pages_row); L / R walk them.

#include <cstdint>

#include "localization.h"
#include "settings_window.h"   // SettingsPage

constexpr uint32_t SETTINGS_PAGES_MAX = 8;   // in a group

// A page's name: its window's title on the desktop, the PAGE combo's elsewhere.
Str settings_page_title(SettingsPage page);
// Its name as a tab of its group (NETWORK's own page is GENERAL there).
Str settings_page_tab(SettingsPage page);

// The pages shown together with `page` (VIDEO's PICTURE and DISPLAY,
// NETWORK's GENERAL and STREAMING), in their order; 1 when it stands alone.
uint32_t settings_pages_group(SettingsPage page, SettingsPage* pages);
// ... the group's name, the page's title on the panel (VIDEO, GENERAL ...).
Str settings_pages_group_title(SettingsPage page);

// The PAGE row inside a page with pages of its own: a combo of their
// `count` names, `current` shown. Returns the one picked, -1 when none.
int32_t settings_pages_row(const Localization* strings, const char* const* names, uint32_t count, int32_t current);

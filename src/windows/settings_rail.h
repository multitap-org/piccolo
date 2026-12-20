#pragma once

// SETTINGS on a phone, a console or a TV (Andrés, 2026-12-20): the QUICK
// MENU's look. Each page is a window as wide as the QUICK MENU (90% of an
// upright screen, all of a sideways one), over the game with its background,
// and a strip of tabs down its left edge, a glyph per page: SETTINGS' pages,
// then INPUT's. ☰ has one SETTINGS entry; the strip goes from page to page.

#include <cstdint>

#include "settings_window.h"   // SettingsPage

constexpr uint32_t SETTINGS_RAIL_PAGES_MAX = 8;

// SETTINGS' pages in the order shown (DISPLAY only when it's listed).
uint32_t settings_rail_pages(bool display_listed, SettingsPage* pages);

// A page window's width, window pixels (0: the whole screen).
float settings_rail_page_width(float screen_width, float screen_height, float block);

// The strip, inside a page window just begun. `open`: the page shown, counted
// over SETTINGS' pages then INPUT's. Returns the tab tapped in that count, -1
// when none. End with settings_rail_end() before the window ends.
int32_t settings_rail_begin(bool display_listed, int32_t open);
void    settings_rail_end();

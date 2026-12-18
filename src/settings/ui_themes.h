#pragma once

// SETTINGS > INTERFACE's THEME and CUSTOM THEME with no GUI: what their lists
// offer and which one the colors match now. The window (settings_window.h) and
// the browser's page (web_shell.h) show the same two lists.
//
//   THEME          the built-in themes and the ones that ship in themes/,
//                  sorted by name, then CUSTOM: CUSTOM when picked, or when
//                  the colors match none of them.
//   CUSTOM THEME   the user's own (themes/*-custom.cfg, SAVE THEME), only
//                  while THEME is CUSTOM: the one the colors match, or
//                  UNSAVED.
//
// They set every interface color and aren't settings themselves. Global only.

#include <cstdint>
#include <string>
#include <vector>

#include "localization.h"
#include "piccolo_settings.h"
#include "settings.h"

// What was picked last. Two themes may have the same colors: the one picked
// is the one shown.
struct UiThemePick
{
    std::string name;             // the theme last picked or saved
    bool        custom = false;   // THEME was set to CUSTOM (else CUSTOM only when no shipped theme matches)
};

// One entry of THEME's or CUSTOM THEME's list.
struct UiThemeChoice
{
    std::string           name;    // what UiThemePick keeps
    std::string           shown;   // ... as listed: "(HD)" after an HD theme's
    std::string           id;      // ui_theme's value (never changes with the name shown)
    const RetroUiPalette* palette = nullptr;
};

struct UiThemeLists
{
    std::vector<UiThemeChoice> shipped;   // THEME's, without CUSTOM
    std::vector<UiThemeChoice> custom;    // CUSTOM THEME's
    int32_t     shipped_current = -1;     // the one the colors match, -1: none
    int32_t     custom_current = -1;
    bool        on_custom = false;        // THEME shows CUSTOM, and CUSTOM THEME can be changed
    const char* theme_shown = "";         // what THEME shows ("CUSTOM")
    const char* custom_shown = "";        // what CUSTOM THEME shows ("UNSAVED", "-")
};

// Fills *lists, whose texts point into it, `files` and `strings`.
void ui_themes_list(const Settings* settings, const Localization* strings, const std::vector<PiccoloThemeFile>* files,
                    const UiThemePick* pick, UiThemeLists* lists);

// A theme picked: every interface color, and the theme piccolo.cfg names. A
// theme picked again applies its colors again (they may have been changed
// since). True when a setting changed.
bool ui_themes_apply(Settings* settings, const RetroUiPalette* palette, const char* id);

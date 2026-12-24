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
// Here too: the interface settings as a palette, the theme files (themes/) and
// the theme at start.

#include <cstdint>
#include <string>
#include <vector>

#include "localization.h"
#include "piccolo_settings.h"
#include "settings.h"

// The Interface settings as the UI's palette.
void ui_themes_current_palette(const Settings* settings, RetroUiPalette* palette);

// The themes (RetroUiTheme): they set every interface color at once.
// ui_themes_current() gives the one the colors match, or
// RetroUiTheme::count (CUSTOM).
Str ui_themes_name(RetroUiTheme theme);
RetroUiTheme ui_themes_current(const Settings* settings);

// A theme from a file: themes/<file>.cfg, next to the program or in piccolo's
// folder. The same ui_ keys as piccolo.cfg's interface settings, plus "name"
// (what THEME shows; without it, the file's name in capitals). Keys the file
// doesn't set come from BLUE. See themes/example.cfg.
//
// A file named *-custom.cfg is one of the user's own (SAVE THEME writes them):
// listed in CUSTOM THEME. The others ship with piccolo: listed in THEME.
struct UiThemeFile
{
    std::string    name;
    std::string    path;            // the file it came from
    std::string    file;            // its name, "gray.cfg": ui_theme is "file:" + this
    bool           custom = false;  // a *-custom.cfg file
    RetroUiPalette palette = {};
};

// Adds every *.cfg in `directory` (a missing folder adds nothing). A theme
// with the same name and kind (shipped or custom) as one already in the list
// replaces it, so the folder loaded last wins.
void ui_themes_load_directory(std::vector<UiThemeFile>* themes, const char* directory);

// SAVE THEME: the interface settings as they are now, as a custom theme
// named `name` in `directory` (made if missing): the file of a custom theme
// there with that name, else a new <name>-custom.cfg (lower case, letters and
// digits), so a shipped theme is never overwritten. The theme goes in
// `themes` (replacing the custom one with the same name). False (logged) if
// the file can't be written.
bool ui_themes_save(const Settings* settings, const char* name, const char* directory,
                    std::vector<UiThemeFile>* themes);

// Whether the interface settings are exactly `palette`, and setting them all to it.
bool ui_themes_palette_is(const Settings* settings, const RetroUiPalette* palette);
bool ui_themes_apply_palette(Settings* settings, const RetroUiPalette* palette);

// TESTING AID (Andrés, 2026-12-05: every theme captured quickly; F12 with
// --testing): the built-in theme after the current one (after the
// last, or a theme file, the first), applied as THEME's preset does (its
// colors and ui_theme). Returns it.
RetroUiTheme ui_themes_next(Settings* settings);

// ui_theme's value for a built-in theme and for a theme file.
std::string ui_themes_id(RetroUiTheme theme);
std::string ui_themes_file_id(const UiThemeFile* theme);

// At start, after the theme files are read: the interface settings from the
// theme ui_theme names. A piccolo.cfg from before ui_theme kept the colors
// themselves: they name the theme they match (BLUE and PURPLE as they were
// before buttons got a face of their own count as today's), else they are
// saved in `themes_directory` as a custom theme, SAVED THEME, and that is
// the theme from then on.
void ui_themes_start(Settings* settings, std::vector<UiThemeFile>* themes, const char* themes_directory);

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
void ui_themes_list(const Settings* settings, const Localization* strings, const std::vector<UiThemeFile>* files,
                    const UiThemePick* pick, UiThemeLists* lists);

// A theme picked: every interface color, and the theme piccolo.cfg names. A
// theme picked again applies its colors again (they may have been changed
// since). True when a setting changed.
bool ui_themes_apply(Settings* settings, const RetroUiPalette* palette, const char* id);

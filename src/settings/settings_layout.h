#pragma once

// SETTINGS' pages, sections and rows as a list, in the window's order, for who
// shows piccolo's settings without drawing the window: the web page
// (web_shell.h) and a paired device (net_remote.h).
//
// A new row goes here and in settings_window.cpp or input_window.cpp (what
// each page draws): tests/settings_layout_test.cpp fails when the two differ.
// FOLDERS and GAME FOLDERS aren't here: a folder is chosen in piccolo.

#include <cstdint>
#include <vector>

#include "settings.h"

struct SettingsLayoutRow
{
    const char* page = "";                       // stable, never translated: "general"
    uint32_t    page_title = SETTING_NO_TEXT;    // string IDs (text_id)
    uint32_t    group_title = SETTING_NO_TEXT;   // the page's group (VIDEO), if it is in one
    const char* section = "";                    // "": the rows before any section
    uint32_t    section_title = SETTING_NO_TEXT;
    const char* key = nullptr;
};

// What this system has, as the window looks at it.
struct SettingsLayoutSystem
{
    bool browser = false;     // the page owns the window, and paces the presents
    bool game_mode = false;   // game_mode_supported
    bool kms_drm = false;     // piccolo_window_kms_drm
    bool network = false;     // NETWORK too: never for a paired device, which would change who gets in
    bool input = false;       // INPUT too: the browser's page, whose touch pad these are for
    bool run_ahead = false;   // MENU > DEBUG > EXPERIMENTAL FEATURES > INTERNAL RUN-AHEAD CALLBACK
};

void settings_layout(const SettingsLayoutSystem* system, std::vector<SettingsLayoutRow>* rows);

// Does the row do anything now, with the settings as they are at `layer`? The
// window greys it out when it doesn't, and its value is kept.
bool settings_layout_usable(const Settings* settings, SettingLayer layer, const char* key);

// Does the window show the row now? (STATISTICS POSITION: only while there
// are statistics to place.)
bool settings_layout_shown(const Settings* settings, const char* key);

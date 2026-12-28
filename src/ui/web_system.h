#pragma once

// The sidebar's pages for what the native interface has outside its settings
// rows: RECENT, FOLDERS, the CORE SETTINGS MANAGER, HELP and ABOUT. The same texts
// and rules as their windows; no GUI here.

#include <string>
#include <vector>

#include "core_options_ui.h"
#include "help_sections.h"
#include "localization.h"
#include "settings.h"
#include "web_page.h"

struct WebSystemView
{
    const Localization*             strings = nullptr;
    const Settings*                 settings = nullptr;
    const std::vector<std::string>* recents = nullptr;   // RECENT's labels
    const char* saves_folder = "";         // the folders' defaults
    const char* states_folder = "";
    const char* screenshots_folder = "";
    const char* version = "";
    HelpKeys    help_keys;                 // HELP's tables
    CoreOptionsUi*            options_ui = nullptr;   // the manager's CORE, the window's own
    const CoreOptionsUiState* options = nullptr;
};

struct WebSystemAction
{
    int32_t recent = -1;             // the game picked in RECENT
    bool    clear_recents = false;
    bool    folders_changed = false;
    CoreOptionsManagerAction manager;
};

void web_system_pages(const WebSystemView* view, std::vector<WebPage>* pages);

// What the page sent about them. False: it is about something else. A folder is
// written in `settings` here; `pages`: as they were shown.
bool web_system_set(const WebSystemView* view, const std::vector<WebPage>* pages, Settings* settings, const char* key,
                    const char* text, WebSystemAction* action);
bool web_system_reset(const std::vector<WebPage>* pages, Settings* settings, const char* key, WebSystemAction* action);
bool web_system_run(const WebSystemView* view, Settings* settings, const char* key, int32_t argument, const char* text,
                    WebSystemAction* action);

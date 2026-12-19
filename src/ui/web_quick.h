#pragma once

// The QUICK MENU in the browser's page (piccolo-agents docs/web-shell.md).
// The page opens the same layer the native one is (QuickMenu::page_draws): the
// game pauses, BACK closes it and a widget opens over it as always; only the
// drawing is the page's. No GUI here.
//
// Every tab but REMOTE PLAY. PICTURE's rows are settings (web_shell.cpp
// writes them). The menu's own ways in (the hotkey, a pad) still open the
// native one, until the page has every tab.

#include <cstdint>

#include "core_options_ui.h"
#include "libretro_host.h"
#include "quick_menu.h"
#include "web_commands.h"
#include "web_document.h"

struct WebQuickView
{
    const QuickMenu*      menu = nullptr;
    const QuickMenuState* state = nullptr;
    bool running = false;   // a game: without one there is no menu
    CoreOptionsUi*            options_ui = nullptr;   // SAVE TO and SECTION, the native menu's own
    const CoreOptionsUiState* options = nullptr;
    const LibretroHost*       host = nullptr;         // CONTROLS: its ports' devices
    uint32_t                  ports = 0;              // how many are shown
    bool on_top = false;    // false with a widget over it: the page gets out of its way
};

struct WebQuickAction
{
    bool           open = false;
    bool           close = false;   // back to the game
    QuickMenuPress press = QuickMenuPress::none;
    bool           slot_picked = false;
    uint32_t       slot = 0;
    bool           tab = false;          // go to `page`
    bool           native_tab = false;   // ... where the native menu takes over
    QuickMenuPage  page = QuickMenuPage::list;
    CoreOptionsUiAction option;      // CORE SETTINGS: at SAVE TO's layer
    bool           device_picked = false;   // CONTROLS: `port` uses `device`
    uint32_t       port = 0;
    unsigned       device = 0;
};

// The tabs, in the menu's order.
uint32_t web_quick_tabs();
QuickMenuPage web_quick_tab_page(uint32_t index);
// Does the page draw it? Else the native menu opens there.
bool web_quick_draws(QuickMenuPage page);

// Each writes its part into a document that is open. A tab of the schema
// (PICTURE's, with its settings, is web_shell.cpp's):
void web_quick_tab(WebDocument* document, const WebQuickView* view, uint32_t index);
// One button, if it is there. `label`, `help`: in place of its own (nullptr: its own).
void web_quick_button(WebDocument* document, const WebQuickView* view, const char* key, const char* label, const char* help);
void web_quick_values(WebDocument* document, const WebQuickView* view);
void web_quick_live(WebDocument* document, const WebQuickView* view);

// A `set` or a `reset` (of `layer`: 1 core, 2 folder, 3 game) of a row that is
// no setting: a core option, a port's device. False: not the QUICK MENU's.
bool web_quick_set(const WebQuickView* view, const char* key, const char* text, WebQuickAction* action);
bool web_quick_reset(const WebQuickView* view, const char* key, int32_t layer, WebQuickAction* action);

// A `run` from the page. False: not the QUICK MENU's.
bool web_quick_run(const WebQuickView* view, const char* key, int32_t argument, const char* name, WebQuickAction* action);

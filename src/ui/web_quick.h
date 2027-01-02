#pragma once

// The QUICK MENU in the browser's page (piccolo-agents docs/web-shell.md).
// The page opens the same layer the native one is (QuickMenu::page_draws): the
// game pauses, BACK closes it and a widget opens over it as always; only the
// drawing is the page's. No GUI here.
//
// Its tabs are the native menu's; NETPLAY's room is drawn by the page too,
// where the native menu opens the panel's pages (netplay_pages.h). PICTURE's
// rows are settings (web_shell.cpp writes them). The hotkey and a pad open the
// menu bar's GAME, as on the desktop: the page's can't be used with a pad yet.

#include <cstdint>

#include "fps_meter.h"
#include "core_options_ui.h"
#include "guest_session.h"
#include "libretro_host.h"
#include "netplay_room.h"
#include "quick_menu.h"
#include "web_commands.h"
#include "web_document.h"

// NETPLAY's, filled while its tab is up (nullptr: not there).
struct WebQuickRemote
{
    const GuestSession*     session = nullptr;
    const NetplayRoomState* guest = nullptr;
    const char*             blocked = nullptr;   // why there can't be a link now (netplay_room_create_blocked)
    const char*             qr = "";             // the link's QR: its rows of 0 and 1, "/" between them
};

// The HUD: STATISTICS' card (fps_meter_card), drawn by the page.
struct WebQuickHud
{
    const FpsMeter* meter = nullptr;        // nullptr: not there
    double          target_fps = 0.0;       // the core's own rate
    uint32_t        statistics = 0;         // PICCOLO_STATISTICS_OFF...
    const FpsMeterCard* card = nullptr;     // nullptr: OFF
};

struct WebQuickView
{
    WebQuickHud           hud;
    WebQuickRemote        remote;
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
    QuickMenuPage  page = QuickMenuPage::list;
    NetplayRoomAction guest;         // NETPLAY
    CoreOptionsUiAction option;      // CORE SETTINGS: at SAVE TO's layer
    bool           device_picked = false;   // CONTROLS: `port` uses `device`
    uint32_t       port = 0;
    unsigned       device = 0;
};

// The tabs, in the menu's order.
uint32_t web_quick_tabs();
QuickMenuPage web_quick_tab_page(uint32_t index);
// Is it one of them? (CHEATS and the others still hidden aren't.)
bool web_quick_draws(QuickMenuPage page);

// Each writes its part into a document that is open. A tab of the schema
// (PICTURE's, with its settings, is web_shell.cpp's):
void web_quick_tab(WebDocument* document, const WebQuickView* view, uint32_t index);
void web_quick_remote_schema(WebDocument* document, const Localization* strings, const WebQuickRemote* remote);
void web_quick_remote_values(WebDocument* document, const Localization* strings, const WebQuickRemote* remote);
bool web_quick_remote_set(const WebQuickRemote* remote, const char* key, const char* text, NetplayRoomAction* action);
void web_quick_remote_run(const WebQuickRemote* remote, const char* key, int32_t peer, const char* id,
                          NetplayRoomAction* action);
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

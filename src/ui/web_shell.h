#pragma once

// SETTINGS in the browser's page (Andrés, 2026-12-18: on the web, the page's
// menus replace the native ones little by little). The page draws what this
// writes and sends back what the user did; which rows there are, their rules
// and their texts stay here. The format: piccolo-agents docs/web-shell.md.
//
//   app -> page   three JSON documents, each with a revision that goes up only
//                 when it changed: the schema (pages, rows, texts), the values
//                 at the app's SCOPE, and what the game is doing
//   page -> app   commands, queued and run at the start of the next frame
//
// No GUI and no browser here: platform/web_shell_web.cpp has the functions the
// page calls, app/app_web.cpp runs it once a frame.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "localization.h"
#include "settings.h"
#include "settings_layout.h"
#include "settings_view.h"
#include "ui_size_labels.h"
#include "ui_themes.h"
#include "web_input.h"
#include "web_network.h"
#include "web_page.h"
#include "web_question.h"
#include "web_quick.h"
#include "web_system.h"
#include "web_commands.h"
#include "web_document.h"

// The page's numbers too.
enum class WebShellDocument : int32_t
{
    schema = 0,
    values = 1,
    live = 2,
};
constexpr int32_t WEB_SHELL_DOCUMENTS = 3;

// The page's numbers too (`a` is the scope: WEB_SHELL_SCOPES' order).
enum class WebShellCommand : int32_t
{
    set = 0,         // key, text: the value
    reset = 1,       // key: off that layer
    reset_page = 2,  // key: the page's id; its rows, off that layer
    set_scope = 3,
    run = 4,         // key: an action's id
};

// How often the documents are written again while no setting changed (the
// notes follow the game).
constexpr uint64_t WEB_SHELL_INTERVAL_MS = 250;
// The page asks while its sidebar shows them. This long after the last time,
// nothing is written any more.
constexpr uint64_t WEB_SHELL_ASKED_MS = 1000;

struct WebShell
{
    WebDocument       documents[WEB_SHELL_DOCUMENTS];
    std::vector<char> buffers[WEB_SHELL_DOCUMENTS];     // both halves of each document
    int32_t           revisions[WEB_SHELL_DOCUMENTS] = {};   // 0: never written
    bool              overflowed[WEB_SHELL_DOCUMENTS] = {};  // logged already
    WebCommandQueue   commands;
    std::vector<SettingsLayoutRow> rows;   // the pages the web page has so far
    std::vector<SettingsLayoutRow> picture;   // the QUICK MENU's PICTURE and PICTURE SETTINGS
    // Since the last frame, the page read a revision of each; written until
    // then. During a game it only asks for `live`: the settings cost nothing.
    bool              asked[WEB_SHELL_DOCUMENTS] = {};
    uint64_t          asked_until_ms[WEB_SHELL_DOCUMENTS] = {};
    bool              answer = false;      // a command ran: the values' revision goes up, changed or not
    uint32_t          settings_revision = 0;   // Settings::revision when last written
    uint64_t          next_ms = 0;
    char              page[32] = {};       // the page the sidebar is on ("": none, or the quick menu's)
    // The page's ?invite (the home page's TRY NOW, piccoletto beside it as
    // the guest): a guest link is wanted once the game runs (app_web.cpp),
    // and the link the page reads when it shows ("": none yet).
    bool              invite = false;
    const char*       invite_link = "";
    const char*       invite_qr = "";      // its QR ("0101/1100/...": dark modules, rows by /)
    // The page's #join=<room>.<token>[&b=<beacon>] (the beacon's join page
    // sends a netplay LINK room's guests here, with the host's core), as the
    // piccolo://join link it stands for. The page gives it once its join
    // panel's game was opened (and its save put in place); app_web.cpp holds
    // it until that game runs, then joins with it.
    std::string       join_link;
    // The save file the game the page opened last will read as it starts
    // (app_open_file; "": none kept): the join panel's save goes there.
    std::string       opened_save;
};

// What the documents tell, this frame.
struct WebShellView
{
    const Settings*      settings = nullptr;
    const Localization*  strings = nullptr;
    const SettingsScope* scope = nullptr;
    const char*          core_name = "";   // "": none
    const char*          game_name = "";
    const char*          rewind_note = "";     // beside REWIND and MEMORY, as in the window
    const char*          rewind_memory = "";
    bool                 rewind_can_measure = false;   // MEASURE AGAIN is there
    const char*          run_ahead_note = "";          // below RUN-AHEAD and AUDIO LATENCY
    const char*          audio_latency_note = "";
    const char*          shader_note = "";             // below PRESET: why there are no shaders
    const UiSizeLabels*  ui_size = nullptr;            // UI SIZE's choices by the scale each gives now
    const std::vector<std::string>*      audio_devices = nullptr;   // the ones connected now
    const std::vector<UiThemeFile>* themes = nullptr;          // themes/*.cfg
    UiThemePick*         theme = nullptr;              // the window's too: a theme picked here is kept there
    const WebQuickView*  quick = nullptr;      // the QUICK MENU (nullptr: not there)
    const char*          device_id = "";       // NETWORK's two lines that are only read, as in the window
    const char*          beacon_status = "";
    const WebSystemView* system = nullptr;     // RECENT, FOLDERS... (nullptr: not there)
    const WebNetworkView* network = nullptr;   // NETWORK's DEVICES and PAIR
    const WebInputView*  input = nullptr;      // INPUT's INTERFACE, HOTKEYS and DEVICES
    const WebQuestion*   question = nullptr;   // what piccolo asks now
    int32_t              go = 0;               // goes up when the page should show `go_page` (a device wants to pair)
    const char*          go_page = "";
};

// What the commands asked for beyond the settings.
struct WebShellAction
{
    bool changed = false;                // a setting did
    bool rewind_measure_again = false;
    WebQuickAction quick;
    WebSystemAction system;
    WebNetworkAction network;
    InputWindowAction input;
    WebAnswer answer;
    std::string save_theme_name;         // SAVE THEME with this name ("": not asked)
};

// `system`: which rows there are. Allocates the documents.
void web_shell_init(WebShell* shell, const SettingsLayoutSystem* system);

// Every frame, in this order.
void web_shell_run(WebShell* shell, const WebShellView* view, Settings* settings, SettingsScope* scope,
                   WebShellAction* action);
void web_shell_write(WebShell* shell, const WebShellView* view, uint64_t now_ms);
// Is there anything for them to do this frame?
bool web_shell_busy(const WebShell* shell, uint64_t now_ms);

// The page's side. The revision: 0 until the document exists.
int32_t web_shell_revision(WebShell* shell, int32_t document);
const char* web_shell_document(const WebShell* shell, int32_t document);
bool web_shell_command(WebShell* shell, int32_t command, int32_t a, int32_t b, const char* key, const char* text);

// The one the page's functions talk to (nullptr before main() attached it).
void web_shell_attach(WebShell* shell);
WebShell* web_shell_attached();

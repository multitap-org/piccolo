#pragma once

// piccolo's state: one App, owned by main and handed to every app_*.cpp.
// It holds what every file uses and one struct per file: that file's own
// state, defined in its header (app->net is AppNet, in app_net.h).

#include <cstdint>
#include <string>
#include <vector>

#include "app_links.h"
#include "app_paths.h"
#include "app_shell.h"
#include "continue_panel.h"
#include "continue_window.h"
#include "core_session.h"
#include "input_bindings.h"
#include "libretro.h"
#include "localization.h"
#include "net_service.h"
#include "piccolo_settings.h"
#include "ui_size_labels.h"
#include "piccolo_window.h"
#include "retro_ui_font.h"
#include "settings.h"
#include "ui_mode.h"

#include "app_debug.h"
#include "app_files.h"
#include "app_game.h"
#include "app_guest.h"
#include "app_input.h"
#include "app_menus.h"
#include "app_net.h"
#include "app_net_remote.h"
#include "app_picture.h"
#include "app_screenshots.h"
#include "app_link_ui.h"
#include "app_log.h"
#include "app_second.h"
#include "app_settings.h"
#include "app_shaders.h"
#include "app_share.h"
#include "app_states.h"
#include "app_ui_modes.h"
#include "app_vhs.h"
#include "app_views.h"
#include "app_web.h"

struct App
{
    AppShell shell = {};
    AppLinks links;               // piccolo:// links (app_links.h): from the arguments, later launches, drops
    bool     running = false;
    // How far app_startup got (main.cpp), for app_shutdown.
    bool     link_handed_over = false;   // the copy already running took this launch's link: nothing else was made
    bool     shell_tried = false;        // app_shell_create was called (it may have failed half way)
    bool     started = false;            // the whole startup ran
    bool     testing = false;            // --testing: the testing aids are on (F12: the next theme)
    uint64_t startup_began_ns = 0;       // app_startup's start, for the log's "Start: first frame"
    bool     first_frame_logged = false;
    uint64_t idle_loop_end_ns = 0;     // the end of the last loop that ran no core frame (main.cpp: idle_pace)
    PiccoloWindow window = {};   // Display settings applied to the window
    bool window_focused     = true;
    RetroUiFont* pixel_font = nullptr;   // piccolo's pixel font, as the GUI toolkit holds it (ui_toolkit_start)
    int32_t ui_scale   = 1;         // window pixels per retro pixel
    int32_t hud_scale  = 1;         // ... the HUD's (INTERFACE > HUD SIZE, from ui_scale)
    SizeStepLabels size_step_labels;   // HUD SIZE's choices by scale (main.cpp, every frame)
    SizeStepLabels help_step_labels;   // UI HELP SIZE's: the same, its default as it is drawn
    UiSizeLabels ui_size_labels;    // UI SIZE's choices by the scale each gives now (main.cpp, every frame)
    float   ui_display_width  = 0.0f;   // the screen's size last frame (a turn changes it)
    float   ui_display_height = 0.0f;
    Localization strings = {};   // UI text (piccolo_text.h)
    uint32_t language_setting = UINT32_MAX;   // the language setting `strings` was loaded for (update_language)
    // Playback devices connected now, for the Sound tab: listed at start and
    // again when one comes or goes (not every frame).
    bool                     audio_ready = false;   // we initialized SDL's audio subsystem
    std::vector<std::string> audio_devices;
    std::vector<const char*> audio_device_pointers;

    // What every file uses.
    AppPaths    paths = {};       // piccolo's folders
    Settings    settings = {};    // piccolo_settings.h, from <settings>/piccolo.cfg
    CoreSession session = {};     // the core and the game that runs
    InputSystem input = {};       // controllers, ports, hotkeys (input_bindings.h)
    // What has the screen and the input (ui_mode.h): GAME, a window widget
    // (QUICK MENU is one) or MAIN MENU, and what follows from it this loop.
    UiState     ui;
    UiDerived   ui_derived;
    NetService net_service;              // the listener on its own thread (net_service.h); its NetAccess:
                                         // net_service.access, used between net_service_lock / _unlock
    // The phone UI (mobile_home.h): always on Android, --mobile on the
    // desktop. HOME and ☰ instead of the menu bar, the windows as pages.
    bool        phone_ui = PICCOLO_MOBILE;

    ContinuePanel continue_panel;     // the CONTINUE card: the last game closed (continue_panel.h)
    ContinueWindow continue_window;   // ...the desktop shows it in this window (continue_window.h)

    // Each file's own state, defined in its header.
    AppFiles         files;
    AppMenus         menus;
    AppGame          game;
    AppSavestates    savestates;
    AppScreenshots   screenshots;
    AppGuest         guest;
    AppShare         share;
    AppPicture       picture;
    AppViews         views;   // a game's several screens laid out (app_views.h)
    AppVhs           vhs;     // REWIND's and FAST FORWARD's tape (app_vhs.h)
    AppShaders       shaders;
    AppModes         modes;
    AppInputState    input_state;
    AppSettingsState settings_state;
    AppDebug         debug;
    AppNet           net;
    AppRemote        remote;
    AppSecond        second;          // the link cable's consoles (app_second.h)
    AppLinkUi        link_ui;         // ...their UI: PORT MANAGER's console card, the choice
    AppLog           log;             // SETTINGS > GENERAL > LOGGING (app_log.h)
    AppWeb           web;             // SETTINGS in the browser's page (app_web.h)
};

// What the frame's UI phases decided that its apply needs too: the clocks
// the windows were updated with, and what stood before drawing.
struct AppUiFrame
{
    uint64_t    config_now = 0;
    uint64_t    dvr_now = 0;
    uint64_t    input_now = 0;
    uint64_t    map_now = 0;
    bool        hosts_known = false;     // SETTINGS > NETWORK listed SHARE's hosts (its FORGET goes there)
    bool        input_was_open = false;  // INPUT was open before drawing (closing it saves)
};

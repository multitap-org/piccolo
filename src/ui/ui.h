#pragma once

// The whole frame's drawing, in one call. The app (src/app/) fills a UiView
// (what the frame shows, as plain data, no GUI calls), ui_draw draws it with
// retroui and the windows' draw functions and reports what the user did as
// UiActions, and the app applies them afterwards (no GUI calls either).
// Another GUI toolkit would rewrite this file and the windows' drawing;
// main.cpp's loop would stay as it is (Andrés: "no gui code in the main
// loop").
//
// The windows' own state (FooWindow: open, selection, scroll, text being
// typed) is owned by the App and handed over in UiWindows: the drawing may
// change it. Everything else reaches the drawing only through UiView.

#include <cstdint>
#include <string>

#include "about_window.h"
#include "help_window.h"
#include "continue_window.h"
#include "button_guide_bar.h"
#include "core_config_window.h"
#include "continue_panel.h"
#include "core_options_ui.h"
#include "cores_window.h"
#include "debug_window.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "fps_meter.h"
#include "hud_view.h"
#include "image_window.h"
#include "screen_layout.h"
#include "input_window.h"
#include "map_window.h"
#include "mobile_home.h"
#include "net_share_link.h"
#include "devices_window.h"
#include "net_window.h"
#include "netplay_window.h"
#include "onscreen_pad.h"
#include "overlay_window.h"
#include "rotate_widget.h"
#include "session_widget.h"
#include "pair_window.h"
#include "pairing.h"
#include "ports_widget.h"
#include "remapper_widget.h"
#include "params_window.h"
#include "quick_menu.h"
#include "retro_ui.h"
#include "retro_ui_font.h"
#include "device_game_window.h"
#include "load_core_window.h"
#include "load_page.h"
#include "safe_start_window.h"
#include "save_file_window.h"
#include "link_cable_window.h"
#include "screen_manager_window.h"
#include "slots_window.h"
#include "vhs_osd.h"
#include "settings_error_window.h"
#include "settings_window.h"
#include "shader_check_view.h"
#include "share_browser.h"
#include "file_manager_window.h"
#include "snow_view.h"
#include "shown_image.h"
#include "text_input_window.h"
#include "tour_widget.h"
#include "ui_mode.h"

constexpr size_t UI_NOTE_MAX = 200;

// SETTINGS' notes as text (SettingsWindowNotes points into these).
struct UiSettingsText
{
    char window_size[UI_NOTE_MAX] = {};
    char audio_latency[UI_NOTE_MAX] = {};
    char run_ahead[UI_NOTE_MAX] = {};
};

// Everything the frame shows, in drawing order. Filled by app_ui.cpp
// (app_ui_view) after the frame's updates; read only by ui_draw.
// A player's mouse over the game, in the player's color.
struct PlayerPointer
{
    float    x = 0.0f;   // its tip (screen pixels)
    float    y = 0.0f;
    uint32_t player = 0; // the port, from 0
};

struct UiView
{
    float screen_width = 0.0f;   // the toolkit's units (ui_toolkit_screen_size)
    float screen_height = 0.0f;

    // The game's picture, behind everything (none while no game shows).
    bool       game_shown = false;
    ShownImage game_image = {};
    bool       compare_shown = false;   // PICTURE SETTINGS / PARAMETERS compared: the left half before the changes
    ShownImage compare_image = {};
    // Or, when the game's views are laid out (app_views.h), one image per view in game_image's place.
    uint32_t   view_count = 0;
    ShownImage view_images[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t   view_cover[SCREEN_LAYOUT_MAX_VIEWS] = {};   // a color over each (0: none): a console on white noise, dimmed
    ScreenLabelsView view_labels = {};   // their names and TOUCH, for a moment
    // The VHS look's words over the pictures (app_vhs.h, a link console's P2 CONNECTED).
    uint32_t   vhs_words_count = 0;
    VhsOsd     vhs_words[SCREEN_LAYOUT_MAX_VIEWS] = {};

    uint32_t   game_cover = 0;   // a color over the whole screen, under everything else but the game (0: none): the white noise gone black

    // The menu snow over it (behind every window and the menu bar), when it falls.
    const SnowView* snow = nullptr;

    // The touch gamepad over the game, the ports' tabs, the HUD.
    OnscreenPadState pad = {};
    OverlayWindowState overlay = {};    // OVERLAY BUTTON, over EDIT LAYOUT
    PadSquares       squares = {};      // the overlay's: the touch controls', STATISTICS' and ☰
    HudChip          rotate = {};       // ROTATE during play on the phone UI (over the pad): RotateWidget's chip
    uint64_t         rotate_now_ms = 0;
    PortsWidgetState ports_tabs = {};
    const SessionWidget* session = nullptr;   // the App's: who plays while a network session is on
    SessionWidgetView    session_view = {};
    const HudStack*  hud = nullptr;     // the App's, built this frame
    bool    hud_front = false;   // over the windows (QUICK MENU covers where the cards go)
    HudArea          hud_area = {};     // retro pixels
    uint64_t         hud_now_ms = 0;
    int32_t          hud_scale = 1;     // HUD SIZE's: the cards' window pixels per retro pixel (the frame rate's too)
    ContinuePanelView continue_card;  // the CONTINUE card: the phone's HOME and the desktop's window point to it
    uint32_t         backdrop = 0;   // ARGB behind the windows: BACKGROUND, at 100 - BACKGROUND TRANSPARENCY (alpha 0: none)

    // The menu bar (messages are HUD cards: message_widget.h).
    bool               quick_shown = false;  // QUICK MENU, DEVICES, the DVR: on top of everything
    bool               ports_shown = false;
    bool               dvr_shown = false;
    bool               remapper_shown = false;
    bool               menu_shown = false;   // the MAIN MENU's bar (not during EDIT LAYOUT)
    const RetroUiMenu* menus = nullptr;
    int32_t            menu_count = 0;
    int32_t            open_menu = RETRO_UI_MENU_NONE;   // the bar's menu to open now

    // The phone UI (PICCOLO_MOBILE, --mobile): HOME and the ☰ sidebar in
    // place of the menu bar (mobile_home.h); the windows are pages.
    bool            phone = false;
    MobileHomeState mobile_home = {};

    bool                    game_alone = false;   // MEASURE AGAIN: the game, its HUD and nothing else
    bool                    picture_alone = false;   // Android TV's small window: the game and nothing else
    // One window at a time (Andrés, 2026-12-23: "siempre mostramos una sola GUI
    // a la vez"): the one on top of the stack. What it covers isn't drawn, and
    // comes back as it was (`covered`, by UiLayer: covered last frame).
    const UiState*          stack = nullptr;
    const bool*             covered = nullptr;
    // The windows, in drawing order.
    UiSettingsText          settings_text;
    NetWindowState          network = {};
    NetShareLinkStatus      settings_hosts;   // the NETWORK tab's hosts (SHARE's connection), when known
    SettingsWindowState     settings = {};
    FilePickerState         picker = {};
    QuickMenuState          quick = {};
    NetWindowState          quick_net;   // its PAIRING's devices
    ImageWindowState        image = {};
    ParamsWindowState       params = {};
    CoreOptionsUiState      config_options = {};
    CoreConfigWindowState   config = {};
    CoreConfigWindowState   remapper_config = {};   // the remapper's CONTROLS instance (EDIT MAPPING, the creators)
    FilePickerState         shader_picker = {};
    PortsWidgetState        ports_board = {};
    DvrWidgetState          dvr = {};
    RemapperWidgetState     remapper = {};
    CoreOptionsUiState      manager = {};
    CoresWindowState        cores = {};
    bool                    share_shown = false;
    ShareTransferLine       share_line;
    FileManagerWindowState        share = {};
    bool                    pair_shown = false;
    PairWindowState         pair = {};
    bool                    netplay_shown = false;
    NetplayWindowState      netplay = {};
    InputWindowState        input = {};
    MapWindowState          map = {};
    bool                    load_core_shown = false;
    LoadCoreWindowState     load_core = {};
    bool                    device_game_shown = false;
    DeviceGameWindowState   device_game = {};
    bool                    safe_start_shown = false;
    SafeStartWindowState    safe_start = {};
    bool                    settings_error_shown = false;   // piccolo.cfg could not be read, not answered yet
    SettingsErrorWindowState settings_error = {};
    bool                    shader_check_shown = false;
    ShaderCheckText         shader_check_text;
    std::string             shader_check_preset;   // the preset's file name, no folder or extension
    double                  shader_check_measured_fps = 0.0;
    double                  shader_check_target_fps = 0.0;
    uint64_t                shader_check_asked_ms = 0;
    uint64_t                shader_check_now_ms = 0;
    bool                    text_input_shown = false;
    TextInputWindowState    text_input = {};
    bool                    debug_shown = false;
    DebugWindowState        debug = {};
    AboutWindowState        about = {};
    HelpWindowState         help;
    bool                    link_cable_shown = false;     // LINK CABLE (the link cable's consoles)
    bool                    link_cable_opening = false;   // its first frame
    LinkCableWindowState    link_cable = {};
    bool                    screen_manager_shown = false;   // SCREEN MANAGER (F7)
    bool                    screen_manager_opening = false; // its first frame: the focus on the layout in use
    ScreenManagerWindowState screen_manager = {};
    bool                    slots_shown = false;     // SAVE SLOTS (F3)
    bool                    slots_opening = false;   // its first frame: the focus on the slot in use
    SlotsWindowState        slots = {};
    bool                    save_file_shown = false;     // SAVE FILE, or the question about a newer save
    bool                    save_file_opening = false;   // its cards are others: the picked one takes the focus
    SaveFileWindowState     save_file;
    ContinueWindowState     continue_window = {};   // RECENT GAMES (the desktop's CONTINUE)
    bool                    fps_shown = false;          // STATISTICS isn't OFF
    FpsMeterSpot            fps_spot = {};              // where
    FpsMeterCard            fps_card = {};              // what it says
    bool                    tour_shown = false;
    TourWidgetState         tour;                   // the first start's tour, over everything
    ButtonGuideBarState     guide;                  // the line with what the buttons do
    bool                    cursor_shown = false;   // the theme's cursor (a menu or window is up)
    uint32_t                pointer_count = 0;      // the players' mice, over the game or a menu
    PlayerPointer           pointers[INPUT_PORT_COUNT] = {};
};

// The windows' own state (owned by the App): the drawing may change it.
struct UiWindows
{
    OnscreenPad*       pad = nullptr;
    MobileHome*        mobile_home = nullptr;
    PortsWidget*       ports = nullptr;
    SettingsWindow*    settings = nullptr;
    NetWindow*         network = nullptr;   // SETTINGS > NETWORK
    DevicesWindow*     devices = nullptr;   // TOOLS > DEVICES
    FilePicker*        picker = nullptr;
    LoadPage*          load_page = nullptr;   // nullptr: the core and the copy are windows, not a page
    QuickMenu*         quick = nullptr;
    ImageWindow*       image = nullptr;     // QUICK MENU > PICTURE > ADVANCED
    ParamsWindow*      params = nullptr;
    CoreOptionsUi*     options_ui = nullptr;   // shared by CORE SETTINGS and the manager
    FilePicker*        shader_picker = nullptr;
    DvrWidget*         dvr = nullptr;
    Remapper*          remapper = nullptr;
    RemapperWidgetParts remapper_parts;
    bool*              manager_open = nullptr;   // the CORE OPTIONS MANAGER
    CoresWindow*       cores = nullptr;
    FileManagerWindow*       share = nullptr;
    const ShareBrowser* share_browser = nullptr;   // ...what it shows
    PairWindow*        pair = nullptr;      // TOOLS > PAIR... (a pairing request too)
    const Pairing*     pairing = nullptr;   // ...what it shows
    NetplayWindow*     netplay = nullptr;   // TOOLS > NETPLAY
    InputWindow*       input = nullptr;
    const BindCapture* bind_capture = nullptr;       // ...its SET / BIND ALL in progress
    MapWindow*         map = nullptr;
    TextInputWindow*   text_input = nullptr;
    AboutWindow*       about = nullptr;
    HelpWindow*        help = nullptr;
    TourWidget*        tour = nullptr;
    ContinueWindow*    continue_window = nullptr;
    BottomSheet*       screen_sheet = nullptr;   // SCREEN MANAGER's sheet
    BottomSheet*       slots_sheet = nullptr;    // SAVE SLOTS'
    BottomSheet*       save_file_sheet = nullptr;   // SAVE FILE's
    LinkCableWindowMemory* link_cable = nullptr;   // LINK CABLE's sheet and focus
};

// What the user did this frame, every window's action. Zeroed before
// drawing; a window not drawn leaves its action zeroed.
struct UiActions
{
    OnscreenPadAction        pad = {};
    OverlayWindowAction      overlay = {};
    bool                     rotate = false;     // the ROTATE chip tapped
    int32_t                  menu_picked = -1;   // the menu bar's item id (-1: none)
    MobileHomeAction         mobile_home = {};   // the phone's HOME and ☰ (their picks are the bar's ids)
    FpsMeterPlaces          fps_places = {};   // where STATISTICS' card and its buttons were drawn
    SettingsWindowAction     settings = {};
    FilePickerAction         picker = {};
    QuickMenuAction          quick = {};
    ImageWindowAction        image = {};
    ParamsWindowAction       params = {};
    FilePickerAction         shader_picker = {};
    PortsWidgetAction        ports = {};
    DvrWidgetAction          dvr = {};
    RemapperWidgetAction     remapper = {};
    CoreOptionsManagerAction manager = {};
    CoresWindowAction        cores = {};
    FileManagerWindowAction        share = {};
    PairWindowAction         pair = {};
    NetplayWindowAction      netplay = {};
    InputWindowAction        input = {};
    MapWindowAction          map = {};
    LoadCoreWindowAction     load_core = {};
    DeviceGameWindowAction   device_game = {};
    SafeStartWindowAction    safe_start = {};
    SettingsErrorWindowAction settings_error = {};
    ShaderCheckChoice        shader_check = ShaderCheckChoice::none;
    TextInputWindowAction    text_input = {};
    DebugWindowAction        debug = {};
    AboutWindowAction        about = {};
    HelpWindowAction         help;
    TourPress                tour = TourPress::none;
    LinkCableWindowAction    link_cable = {};
    bool                     link_cable_drawn = false;   // LINK CABLE was drawn this frame (its action is an answer)
    ScreenManagerWindowAction screen_manager = {};
    SlotsWindowAction        slots = {};
    SaveFileWindowAction     save_file = {};
    ContinueWindowAction     continue_window = {};
};

// All the frame's drawing, back to front: the game, the menu snow, the touch
// gamepad, the ports' tabs, the HUD, the backdrop, the menu bar, the
// windows, the debug window, the FPS meter, the scrollbars, the cursor.
// Between the toolkit's begin and end of frame.
void ui_draw(const UiView* view, UiWindows* windows, RetroUiFont* pixel_font, int32_t scale, UiActions* actions);

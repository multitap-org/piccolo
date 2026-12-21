#pragma once

// The debug window's previews (debug_window.h; Andrés: "anytime a new dialog
// is added, or a pop-up it needs to be added to the debug window so I can
// see it live"). The real notification cards and windows, drawn by their own
// functions from fake state kept here, never the App's: the real windows
// don't know, and nothing reaches the network, the settings or the game.
//
// One window preview at a time (DebugPreview). What's pressed in it is
// ignored, except closing it (its X, CLOSE, NO / YES, Escape: app_ui_modes.cpp's
// back), which ends it. The real window opening (a real pairing request,
// say) ends its preview too: both would be the toolkit's same window.
//
// Split like every window: debug_preview_show / _update / _state fill and
// follow the fake state (no GUI), debug_preview_draw draws the window shown
// with its own draw function, and debug_preview_apply ends the preview when
// it was closed (no GUI). The cards go into the HUD with the windows' own
// *_add_hud.

#include <cstdint>

#include "about_window.h"
#include "link_cable_window.h"
#include "screen_manager_window.h"
#include "core_updater.h"
#include "core_options_ui.h"
#include "cores_window.h"
#include "debug_window.h"
#include "dvr_view.h"
#include "dvr_widget.h"
#include "file_picker.h"
#include "file_manager_window.h"
#include "guest_window.h"
#include "overlay_window.h"
#include "image_window.h"
#include "params_window.h"
#include "hud_view.h"
#include "input_bindings.h"
#include "input_layouts.h"
#include "loading_screen.h"
#include "localization.h"
#include "map_window.h"
#include "net_window.h"
#include "mobile_home.h"
#include "ports_widget.h"
#include "net_share_link.h"
#include "onscreen_pad.h"
#include "pair_window.h"
#include "pairing.h"
#include "quick_menu.h"
#include "rotate_widget.h"
#include "safe_start_window.h"
#include "settings_error_window.h"
#include "shader_check_view.h"

#include "retro_ui_font.h"

// The cards the debug window brings up for a few seconds.
enum class DebugCard
{
    link_copied,      // REMOTE PLAY's LINK COPIED TO THE CLIPBOARD
    pair_timed_out,   // PAIRING TIMED OUT
    pair_failed,      // PAIRING FAILED
    pair_refused,     // PAIR A DEVICE refused: the next reason each time (all of them can be seen)
    pair_too_many,    // TOO MANY WRONG PAIRING ATTEMPTS
    forget_here_only, // FORGET couldn't tell the device: REMOVE THIS DEVICE ON IT TOO
};

struct DebugPreviews
{
    // SETTINGS' level on a phone (fake): what its cards changed, the page its PAGE combo picked.
    bool        settings_switch = true;
    float       settings_slider = 0.6f;
    uint32_t    settings_theme = 1;
    int32_t     settings_page = 1;
    bool        settings_game_set = true;   // THEME's GAME square filled (a tap empties it)
    uint32_t    remap_tab = 0;   // INPUT REMAPPING upright's sample: the section lit
    // SCREEN MANAGER's preview: the layout its focus picked, the fake screens' primary.
    ScreenLayoutMode screen_mode = ScreenLayoutMode::automatic;
    bool        screen_opening = false;
    BottomSheet screen_sheet;   // ...its sheet (it slides up)
    // LINK CABLE's preview: its sheet and focus, the choices made in it.
    LinkCableWindowMemory link_memory;
    bool        link_opening = false;
    uint32_t    link_count = 2;
    uint32_t    link_game = 0;
    bool        link_copy = false;
    // The cards, each from a window's own state that only they use.
    GuestSession card_guest;           // LINK COPIED: its copied_ms
    PairWindow  card_pair;             // PAIRING TIMED OUT / FAILED, and a request in the game
    Pairing     card_pairing;          // ...what that card shows
    bool        request_card = false;  // the fake request's card is up
    NetClientRefusal card_refusal = NetClientRefusal::none;   // the refused card's reason, the last shown
    // The paired devices' file "couldn't be read": its line in the real PAIR
    // and SETTINGS > NETWORK > DEVICES, and in PAIR's previews (nothing else changes).
    bool        devices_unreadable = false;
    // This device's key file "couldn't be read": its line in the real
    // SETTINGS > NETWORK > DEVICES (networking itself isn't stopped).
    bool        identity_unreadable = false;
    // A fake paired device with its own beacon, added to SETTINGS > NETWORK >
    // DEVICES' cards (its link glyph and tooltip; nothing else knows it).
    bool        device_beacon = false;

    // The window shown, and the fake state its draw function gets.
    DebugPreview       shown = DebugPreview::none;
    // The overlay's fake buttons (nothing is kept).
    PadExtras          overlay;
    PadGlyphs          overlay_glyphs;
    OverlayChoices     overlay_choices;
    OverlayWindow      overlay_window;
    PairWindow         pair;
    Pairing            pairing;        // what the PAIR window shows
    NetShareLinkStatus pair_link;      // the devices PAIR WITH A HOST finds
    AboutWindow        about;
    GuestWindow        guest;          // REMOTE PLAY (its picture: none)
    GuestSession       guest_session;  // ...and its link
    QuickMenu          quick;          // its slots: a few used, no pictures
    CoreOptionsUi      quick_options;
    bool               quick_touch = false;   // the touch preview: a finger drives it
    MobileHome         phone;          // the phone's HOME and ☰
    std::vector<uint32_t> phone_order;   // ... its fake games, as picked
    DvrView            phone_dvr;      // the DVR's phone panel: five empty pictures, two timelines
    PortsWidget        devices;        // DEVICES: its board open, fake controllers
    CoresWindow        cores;          // CORE MANAGER: CAN'T BE USED under a short list
    CoreUpdater        cores_updater;  // ...its list: two cores, never set up (nothing downloads)
    FileManagerWindow  file_manager;   // FILE MANAGER, with fake folders
    ShareBrowser       file_browser;
    NetShareLinkStatus file_link;      // ...a paired piccolo that gave no FILE TRANSFER
    ShareTransferLine  file_line;
    MapWindow          map;            // MAP CONTROLLER, its mapper never begun (no joystick)
    InputLayouts       map_layouts;    // ...none: every part, the default names
    FilePicker         load;           // LOAD GAME: a fake folder
    CoreCatalog        load_catalog;   // ...and fake cores
    bool               image_open = false;   // IMAGE SETTINGS
    AdjustPanel        image;
    ParamsWindow       params;         // PARAMETERS
};

// What the preview shows this frame (UiView).
struct DebugPreviewView
{
    DebugPreview     shown = DebugPreview::none;
    PairWindowState  pair = {};
    AboutWindowState about = {};
    LinkCableWindowState link_cable = {};
    bool             link_opening = false;
    ScreenManagerWindowState screen_manager = {};
    ScreenLabelsView screen_labels = {};
    ScreenRect       screen_rects[2] = {};   // the fake DS screens, where they're drawn
    bool             screen_opening = false;
    GuestWindowState guest = {};
    QuickMenuState   quick = {};
    CoreConfigWindowState quick_config;   // CORE OPTIONS' fake options
    MobileHomeState  phone = {};
    ContinueViewCard phone_card = {};
    char             phone_reason[300] = {};   // its line, with HOLD TO RESUME
    const Localization* strings = nullptr;
    DvrView          dvr_view = {};   // the DVR's panel, its words in the language
    DvrViewText      dvr_text = {};
    char             dvr_words[4][64] = {};   // the words of it made here
    PortsWidgetState devices = {};
    SettingsErrorWindowState settings_error = {};
    SafeStartWindowState safe_start = {};
    ShaderCheckText  shader_text;
    uint64_t         now_ms = 0;
    MapWindowState   map = {};
    FilePickerState  load = {};
    ImageWindowState image = {};      // (app_ui.cpp: the real settings, read)
    ParamsWindowState params = {};    // (its game's room: app_ui.cpp)
    FileManagerWindowState file_manager = {};
    PadLook          pad_look = {};   // the floating ☰'s opacities: the touch gamepad's
    HudChip          rotate = {};     // ROTATE during play: the chip, shown until tapped (no game behind it)
    uint64_t         rotate_now_ms = 0;
    CoresWindowState cores = {};
    LoadingViewState loading = {};    // PREPARING FILES, its bar filling and then sliding
};

// What was pressed in it (UiActions): only closing it counts.
struct DebugPreviewActions
{
    PairWindowAction  pair = {};
    AboutWindowAction about = {};
    LinkCableWindowAction link_cable = {};
    ScreenManagerWindowAction screen_manager = {};
    bool              screen_labels_tapped = false;
    GuestWindowAction guest = {};
    QuickMenuAction   quick = {};
    MobileHomeAction  phone = {};
    DvrViewInput      dvr = {};
    RetroUiAnswer     dvr_answer = RetroUiAnswer::none;   // the DVR's question
    RetroUiAnswer     question_answer = RetroUiAnswer::none;   // RESET ALL's or FORGET's question
    PortsWidgetAction devices = {};
    SettingsErrorWindowAction settings_error = {};
    SafeStartWindowAction safe_start = {};
    ShaderCheckChoice shader_check = ShaderCheckChoice::none;
    MapWindowAction   map = {};
    FilePickerAction  load = {};
    ImageWindowAction image = {};     // ignored
    ParamsWindowAction params = {};   // ignored
    FileManagerWindowAction file_manager = {};
    OverlayWindowAction overlay = {};
    bool              overlay_tapped = false;   // an open menu tapped: it ends
    bool              menu_button = false;   // the floating ☰ tapped: it ends
    bool              rotate = false;   // the ROTATE chip tapped: it ends (nothing turns)
    CoresWindowAction cores = {};
    bool              loading_tapped = false;   // a tap or click on PREPARING FILES: it ends
    bool              settings_closed = false;  // SETTINGS' level: its ◀ or ×
    bool              remap_closed = false;     // INPUT REMAPPING upright's sample: its BACK
};

// Shows `which` (another one shown ends), from its first step's fake state.
void debug_preview_show(DebugPreviews* previews, DebugPreview which);
void debug_preview_end(DebugPreviews* previews);
bool debug_preview_shown(const DebugPreviews* previews);
bool debug_preview_shows_quick(const DebugPreviews* previews);   // the QUICK MENU's
bool debug_preview_shows_image(const DebugPreviews* previews);   // IMAGE SETTINGS'
bool debug_preview_shows_panel(const DebugPreviews* previews);   // ... or PARAMETERS'
// A phone screen is shown: it covers the whole screen, so the debug window
// (and the phone's own HOME) step aside until it ends.
bool debug_preview_covers_screen(const DebugPreviews* previews);
// Before the view, every frame: the real window open ends its preview
// (`devices_open`: the ports widget's DEVICES board; `dvr_open`: the DVR;
// `cores_open`: CORE MANAGER; `link_cable_open`: LINK CABLE,
// whose window shares its preview's ImGui id).
void debug_preview_update(DebugPreviews* previews, bool pair_open, bool about_open, bool guest_open, bool quick_open,
                          bool settings_error_open, bool devices_open, bool dvr_open, bool cores_open,
                          bool file_manager_open, bool link_cable_open, bool screen_manager_open);
// `version`: ABOUT's (PICCOLO_VERSION). `menus`: the menu bar's, for the
// phone's ☰ (the real items; only the games and the paused game are fake).
// `phone_ui`: the phone UI (DEVICES' touch help), `phone_upright`: held upright
// (DEVICES' rows). `pad`: the touch gamepad's state (onscreen_pad_state), for
// the floating ☰'s look.
void debug_preview_state(DebugPreviewView* view, const DebugPreviews* previews, const Localization* strings,
                         const char* version, const RetroUiMenu* menus, int32_t menu_count, bool phone_ui,
                         bool phone_upright, const OnscreenPadState* pad);
// Draws the window shown, if any.
void debug_preview_draw(DebugPreviews* previews, const DebugPreviewView* view, RetroUiFont* pixel_font,
                        int32_t scale, DebugPreviewActions* actions);
// Ends the preview when it was closed; everything else pressed is ignored
// (the phone's HOME: ☰ moves on to the sidebar's preview).
void debug_preview_apply(DebugPreviews* previews, const DebugPreviewActions* actions);

void debug_preview_show_card(DebugPreviews* previews, DebugCard card, uint64_t now_ms);
// The fake pairing request's card ("<NAME> WANTS TO PAIR / HOLD START TO
// ACCEPT"): up until taken down, or until START held on it.
void debug_preview_request_card(DebugPreviews* previews, bool shown, uint64_t now_ms);
// Every frame: START held (`held`, pair_window_hold_accept's) while the
// player is in the game (`in_game`) fills the fake card's key as on the real
// one; once full the card goes and nothing else happens (no request is
// there to accept: no window opens).
void debug_preview_hold_request(DebugPreviews* previews, bool in_game, bool held, uint64_t now_ms);
// The fake cards, with the real ones (the request's shows with the menu up
// too, so it can be seen from the debug window).
void debug_preview_add_hud(const DebugPreviews* previews, const Localization* strings, HudStack* stack,
                           uint64_t now_ms);

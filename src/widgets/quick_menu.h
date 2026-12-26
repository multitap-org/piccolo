#pragma once

// QUICK MENU (Escape, START with HOTKEY, BACK on a pad, MENU on the touch pad,
// while a game runs): the actions on the running game, a panel from the right
// edge over the game, the same on the desktop, a TV, a phone and the browser
// (B19, Andrés 2026-12-01; mockup https://claude.ai/artifact/DDbbL7SGu1FMnC7w6xdUMn,
// vertical tabs, glyphs only). retroui's side panel draws it
// (side_panel.h: how wide by the screen's size, tooltips with the mouse, the
// help bar with the keyboard or a gamepad, first tap picks and second tap uses
// on touch).
//
//   +- GAME ------------- QUICK MENU > +
//   | |>| SUPER METROID - SNES9X       |   the title: the open tab's name
//   | |#| [RESUME                    ] |
//   | |@| [QUICK SAVE ][QUICK LOAD   ] |   GAME: RESUME, the quick slot,
//   | |*| [SCREENSHOT                ] |   SCREENSHOT, the resets, CLOSE GAME,
//   | |T| [SOFT RESET ][HARD RESET   ] |   then the in-game widgets
//   | |+| [CLOSE GAME                ] |
//   | |o| ---------------------------- |
//   | |=| [PORT MANAGER              ] |   tabs: GAME, SAVE STATES, REMOTE PLAY,
//   | | | [SCREEN MANAGER            ] |   NETPLAY, CHEATS, ACHIEVEMENTS
//   | | | [GAME DVR                  ] |   (the last three hidden for now),
//   | GAME: RESUME, THE QUICK SLOT...  |   CONTROLS, PICTURE, CORE OPTIONS
//   +----------------------------------+
//
// The in-game widgets (Andrés, 2026-12-15): under a line at GAME's end,
// PORT MANAGER, SCREEN MANAGER and GAME DVR, each opened as its hotkey opens
// it (over QUICK MENU: closing it comes back here, the DVR excepted, whose
// ways out go to the game). Their hotkeys suit a pad or a keyboard; on a
// phone this is how they're reached. PORT MANAGER shows when the core has
// ports to show, SCREEN MANAGER while the game's views are laid out (two or
// more with a picture: a DS, the link cable's consoles), as their hotkeys
// refuse otherwise.
//
// A glyph is explained by the title (the open tab) and by its own help: the
// tooltip under the mouse, the help bar for the focused one. LB / RB (PAGE UP /
// DOWN) change tabs from anywhere; the d-pad's left enters the strip.
//
// No window opens from CORE OPTIONS or CONTROLS (Andrés, 2026-12-02): CORE
// OPTIONS has every option, CONTROLS each port's core device. PICTURE
// (2026-12-03): SCOPE (the app's one, 2026-12-15: GLOBAL, CORE, FOLDER or
// GAME, as in every window), and two sublists (2026-12-04), SETTINGS (FILTER, SCALING, ADVANCED:
// PICTURE SETTINGS) and SHADERS (PRESET, PARAMETERS, GEOMETRY SETTINGS and COLOR
// SETTINGS, each ENABLED or DISABLED). RESET on PRESET leaves the scope
// without shaders. A row's values are a list in its
// place. Remapping, the preset browser and the rest stay in CORE
// CONFIGURATION (GAME menu) until they have their own screens.
//
// Leaving it always resumes the game, however it closes (Andrés, 2026-12-02:
// "salir del menú es un resume forzoso"): RESUME, Escape, CANCEL held, its ✕,
// a tap beside it. The player's own pause (PAUSE) is lifted too; ui_mode.cpp does it.
//
// SAVE STATES opens on the slot saved last. A press (A, Enter, a tap) on a
// number only picks it, so a state is never overwritten by accident; A or
// Enter held on it saves into it. The keyboard: 1-9 pick, S saves, L loads.
// A slot that can't be read says so and can be saved over, not loaded.
//
// The arrows and the d-pad: side_panel.h (LEFT: the neighbour, then the open
// tab; RIGHT: the list; UP / DOWN stay in their column).
//
// The desktop (neither the phone UI nor a console or TV: Andrés, 2026-12-02,
// "Desktop keeps windows") draws the same QUICK MENU as a traditional
// retroui window instead (quick_menu_window.cpp): the same tabs, items,
// names and options, its tabs across the top, and every row's values in a
// combo in its place. What an item does is shared (quick_menu_parts.h, the
// action, quick_menu_apply); only the drawing differs.
//
// Split like every window: quick_menu_update reads the slots and
// quick_menu_state fills what the panel shows (no GUI), quick_menu_draw
// draws it and records what was pressed, and quick_menu_apply acts on it (no
// GUI): the session's slot, the pictures to load, the page. What a press does
// to the game is app_ui.cpp's (the actions it shares with the GAME menu).

#include <cstdint>
#include <vector>

#include "core_config_window.h"   // its state and action: CORE OPTIONS, CONTROLS, SHADER
#include "core_session.h"
#include "input_hold.h"
#include "guest_window.h"   // REMOTE PLAY > INVITE
#include "net_window.h"     // REMOTE PLAY > PAIRING: the devices
#include "pair_window.h"    // ... the process
#include "qr_view.h"        // ... INVITE's link
#include "localization.h"
#include "panel_levels.h"
#include "shader_param.h"
#include "panel_strip.h"
#include "side_panel.h"
#include "ui_picture.h"

struct AppShell;
#include "retro_ui_font.h"

// Each choice Andrés may flip after trying it (2026-12-01).
constexpr bool QUICK_MENU_QUICK_SLOTS_ON_LIST = true;    // QUICK SAVE / QUICK LOAD on the main list
constexpr bool QUICK_MENU_TOUCH_RESUME_FIRST_TAP = true; // touch: RESUME acts on the first tap (BACK and X always do)
// Not there yet: hidden (Andrés, 2026-12-02). true shows them greyed, IN DEVELOPMENT.
constexpr bool QUICK_MENU_SHOW_NETPLAY = false;
constexpr bool QUICK_MENU_SHOW_CHEATS = false;
constexpr bool QUICK_MENU_SHOW_ACHIEVEMENTS = false;

// piccolo's savestate slots to pick from, 1..9 (host-libretro takes any
// number: the range is piccolo's); the quick slot isn't picked (Andrés,
// 2026-12-02). The quick slot, 0: QUICK SAVE / QUICK LOAD (the GAME
// menu's and QUICK MENU's) save and load it whatever slot is selected.
constexpr uint32_t QUICK_MENU_SLOT_FIRST = 1;
constexpr uint32_t QUICK_MENU_SLOT_LAST = 9;
constexpr uint32_t QUICK_SLOT = 0;
// A slot with a savestate that can't be read: its face and its words (SAVE SLOTS' too).
constexpr uint32_t QUICK_MENU_UNREADABLE_FACE = 0xFF5A2424u;
constexpr uint32_t QUICK_MENU_UNREADABLE_TEXT = 0xFFFF9A8Au;

enum class QuickMenuPress
{
    none,
    resume,       // RESUME: back to the game, the player's pause lifted too
    quick_save,   // the quick slot
    quick_load,
    screenshot,
    soft_reset,
    hard_reset,   // the core and the game loaded again
    close_game,
    save,         // save to `slot`
    load,         // load `slot`
    main_menu,    // GAME's widgets: the MAIN MENU (LOAD GAME, SETTINGS)
    dvr,          // GAME DVR: the rewind DVR (a window widget: its ways out go to the game)
    undo_save,    // UNDO SAVE: the slot saved last back as before that save
    undo_load,    // UNDO LOAD: the game back as before the last state load
    image_settings,   // PICTURE: the PICTURE SETTINGS window, at PICTURE's scope
    shader_params,    // PICTURE: the PARAMETERS window, at PICTURE's scope
    pair_code,    // REMOTE PLAY > PAIRING: GENERATE PAIRING CODE
    pair_device,  // ... PAIR A DEVICE
    invite,       // REMOTE PLAY > INVITE opened
    screen_manager,   // PICTURE > SCREEN LAYOUT: SCREEN MANAGER (over the menu), writing at SCOPE
    port_manager,     // GAME's widgets: PORT MANAGER, as its hotkey (over the menu)
    screen_manager_widget,   // ... SCREEN MANAGER, as its hotkey (over the menu)
    touch_controls,   // GAME: SHOW / HIDE TOUCH CONTROLS
    edit_layout,           // EDIT LAYOUT: the touch controls' editor
    rotate,           // ... ROTATE
    statistics,       // ... STATISTICS on (its last level) or off
};

// The tabs: each a glyph down the panel's left edge.
enum class QuickMenuPage
{
    list,           // GAME
    states,         // SAVE STATES
    remote,         // REMOTE PLAY
    netplay,        // placeholders (QUICK_MENU_SHOW_*): greyed, IN DEVELOPMENT
    cheats,
    achievements,
    controls,       // the ports' core devices; the rest is CORE CONFIGURATION's
    picture,        // the shader, the filter, COLOR and GEOMETRY
    options,
    count,
};

constexpr uint32_t QUICK_MENU_SLOTS = QUICK_MENU_SLOT_LAST + 1;   // [FIRST..LAST] used
constexpr size_t   QUICK_MENU_LABEL_MAX = 24;

// A row's list of values, in place of the tab's rows (BACK closes it).
enum class QuickMenuPicker
{
    none,
    layer,     // CORE OPTIONS: SAVE TO
    section,   // SECTION
    option,    // an option (`picker_index`)
    device,    // CONTROLS: a port's core device (`picker_index`)
    scope,     // PICTURE: SCOPE
    preset,
    scaling,
    filter,
    geometry,  // PICTURE > SHADERS: GEOMETRY SETTINGS, ENABLED or DISABLED
    color,     // ... COLOR SETTINGS
    screen_gap,   // PICTURE: SCREEN GAP
    players,      // INVITE: PLAYERS
    spectators,   // INVITE: SPECTATORS
};

// A tab's sublist (BACK goes up).
enum class QuickMenuSub
{
    none,
    settings,  // PICTURE: SETTINGS
    shaders,   // PICTURE: SHADERS
    pairing,   // REMOTE PLAY: PAIRING
    code,      // ... GENERATE PAIRING CODE
    discover,  // ... PAIR A DEVICE
    typing,    // ... the code shown on it
    paired,    // ... PAIRED WITH
    device,    // ... a paired device
    unsigned_build,   // ... the question before granting (net_caps_ui.h)
    invite,    // REMOTE PLAY: INVITE
    guest,     // ... a guest
    count,
};

struct QuickMenuPreset
{
    std::string path;
    std::string label;   // its file name, without the extension
};

constexpr uint32_t QUICK_MENU_PRESETS_MAX = 64;    // SHADER's list
constexpr uint32_t QUICK_MENU_TEXTS = 48;          // texts made while drawing a frame
constexpr size_t   QUICK_MENU_TEXT_MAX = 320;

// The desktop window's buttons held to act (a 1 s hold): their rings.
enum class QuickMenuHold
{
    hard_reset,
    close_game,
    save,
    count,
};

struct QuickMenu
{
    bool          open = false;
    bool          window = false;    // drawn as the desktop window (quick_menu_window_style), not the panel
    bool          page_draws = false;   // the browser's page opened it and draws it (web_quick.h), not piccolo
    bool          covered = false;   // something was over it: back, the focus is where it was
    bool          opening = false;   // opened since the last draw: the panel slides in, the focus on RESUME
    QuickMenuPage page = QuickMenuPage::list;
    bool          page_changed = false;   // a new page this frame: the focus on its first item
    uint32_t      slot = QUICK_MENU_SLOT_FIRST;   // the selected slot
    StateSlotInfo slots[QUICK_MENU_SLOTS] = {};
    bool          invite_tab = false;   // the desktop window: REMOTE PLAY's tab up (INVITE, else PAIRING)
    bool          refresh = true;   // read the slots again on the next update
    bool          slots_shown = false;   // SAVE SLOTS (F3) is up: the slots and their pictures are read for it too
    bool          pick_latest = false;   // SAVE STATES just opened: pick the slot saved last once they're read
    SidePanel     panel;
    PanelStripGroup strip_group;
    float         panel_left = 0.0f;   // where it was drawn, retro pixels (the button guide's line)
    QuickMenuPicker picker = QuickMenuPicker::none;   // its list is up
    uint32_t        picker_index = 0;
    QuickMenuPicker back_to = QuickMenuPicker::none;  // the list closed: the focus goes back to its row
    uint32_t        sub_index = 0;        // which of several rows opened `sub`
    uint32_t        sub_from_index = 0;
    // REMOTE PLAY: whose page it is, and the UNSIGNED BUILD question.
    char            title[QUICK_MENU_TEXT_MAX] = {};
    uint8_t         device_key[NET_KEY_SIZE] = {};
    uint32_t        guest_peer = 0;
    uint8_t         guest_key[NET_KEY_SIZE] = {};
    NetCaps         ask_cap = 0;
    QuickMenuSub    ask_from = QuickMenuSub::none;
    char            ask_name[QUICK_MENU_TEXT_MAX] = {};
    uint8_t         ask_key[NET_KEY_SIZE] = {};
    bool            pair_cancel = false;   // BACK left a step of PAIR A DEVICE (app_ui.cpp gives it up)
    uint32_t        back_to_index = 0;
    QuickMenuSub    sub = QuickMenuSub::none;
    QuickMenuSub    sub_from = QuickMenuSub::none;   // the one left: the focus goes back to its row
    // PICTURE: the presets to choose from (read when the tab opens). Its rows edit at the
    // app's one SCOPE (CoreConfigWindowState::scope).
    std::vector<QuickMenuPreset> presets;
    // The UI actions this frame (app_input.cpp, before the drawing; Andrés, 2026-12-04):
    bool          reset_row = false;     // RESET tapped: the focused row off SCOPE (PRESET: NONE)
    bool          reset_held = false;    // RESET held: the focused row off every scope (a core option: off SAVE TO)
    bool          pad_alternate = false; // ALTERNATE pressed: the row's secondary action (INVITE's link: share)
    QrView        link_qr;               // INVITE's link as a QR
    InputHold     save_key_hold;         // S held over a used slot (SAVE STATES)
    char          reset_button[32] = {};   // RESET's name on the pad that drives ("": none drives; PRESET's help names no button)
    bool          preset_focused = false;   // the focus was on PRESET at the last draw
    bool          config_used = false;   // something was changed: saved when it closes
    float         holds[static_cast<uint32_t>(QuickMenuHold::count)] = {};   // the window's holds, 0..1 at the last draw
    float         tile_hold = 0.0f;   // the window's picked slot held, 0..1 at the last draw (-1: it saved, until let go)
    char          texts[QUICK_MENU_TEXTS][QUICK_MENU_TEXT_MAX] = {};
    uint32_t      text_count = 0;

    // Each slot's thumbnail as saved (the picture at x1, at the aspect in
    // use: core_session.h), and the selected one scaled up by a whole number
    // (`preview_scale`) for the big picture.
    UiPicture thumbs[QUICK_MENU_SLOTS];
    UiPicture preview;
    uint32_t         preview_slot = 0;
    uint32_t         preview_scale = 0;
    // The big picture's size on screen at the last draw (window pixels):
    // what the whole number is chosen for.
    float            preview_width = 0.0f;
    float            preview_height = 0.0f;
};

struct QuickMenuState
{
    const Localization* strings = nullptr;
    const char*         core_name = "";
    const char*         game_name = "";
    bool                touch = false;         // a finger drives it (the phone UI)
    bool                foot = false;          // a phone's one panel: MAIN MENU, SETTINGS and TOOLS at the strip's foot
    const CoreConfigWindowState* config = nullptr;   // CORE OPTIONS, CONTROLS, SHADER read it (nullptr: not there)
    const std::vector<ShaderParam>* params = nullptr;   // the preset's own (nullptr: none): PARAMETERS is there
    bool                undo_save = false;     // the last save can be undone (UNDO SAVE)
    bool                undo_load = false;     // a state load can be undone (UNDO LOAD)
    bool                views = false;         // the game's views are laid out: PICTURE has SCREEN LAYOUT
    bool                views_apart = false;   // ...two or more side by side (not PRIMARY): SCREEN GAP too
    bool                ports = false;         // the core has ports to show: GAME has PORT MANAGER
    bool                touch_shown = false;   // the touch controls show (GAME)
    bool                rotates = false;       // the screen can turn: a phone, or a window (not a full screen)
    const char*         statistics = "";       // STATISTICS' level, in words (the panel's GAME)
    uint32_t            latest = QUICK_MENU_SLOTS;   // the slot saved last (QUICK_MENU_SLOTS: none)
    char                labels[QUICK_MENU_SLOTS][QUICK_MENU_LABEL_MAX] = {};   // "3 · 00:30" (today), "1 · 11-24", "2"
    char                numbers[QUICK_MENU_SLOTS][4] = {};   // "3": SAVE STATES' row
    char                slot_names[QUICK_MENU_SLOTS][QUICK_MENU_LABEL_MAX] = {};   // "SLOT 3": its help's name
    char                when[QUICK_MENU_LABEL_MAX] = {};   // the selected slot's date and time, "2026-11-25 14:32" ("": empty)
    // REMOTE PLAY (filled by app_ui.cpp under the network lock); nullptr: not now.
    const NetWindowState*  net = nullptr;          // PAIRING: the paired devices
    const PairWindowState* pair = nullptr;         // ... and the process
    const PairWindow*      pair_window = nullptr;
    const Pairing*         pairing = nullptr;
    GuestWindowState       guest;                  // INVITE
    const GuestSession*    session = nullptr;
};

struct QuickMenuAction
{
    QuickMenuPress    press = QuickMenuPress::none;
    bool              closed = false;        // X, or a tap beside it
    bool              slot_picked = false;   // `slot` changed this frame (a slot, 0-9)
    bool              open_page = false;     // go to `page` (◀ back to the list too)
    PanelLevel        foot = PanelLevel::none;   // a tab of the strip's foot: that level of the panel (panel_levels.h)
    QuickMenuPage     page = QuickMenuPage::list;
    GuestWindowAction guest;                 // INVITE (guest_apply)
    PairWindowAction  pair;                  // PAIRING's process (pair_apply)
    bool              pair_with_code = false;   // ... ENTER A CODE, not a device
    int32_t           type_digit = -1;          // ... typed in the code
    bool              type_delete = false;
    NetWindowAction   net;                   // PAIRING's devices (net_window_apply)
    // CORE OPTIONS, CONTROLS, SHADER: CORE CONFIGURATION's own action, applied by its apply.
    CoreConfigWindowAction config;
};

// How it is drawn: the window on the desktop (`phone_ui` and `console` both
// false); the panel everywhere else.
bool quick_menu_window_style(bool phone_ui, bool console);

// Opens on `slot` (the session's current slot), on its main list.
void quick_menu_open(QuickMenu* menu, uint32_t slot);

// The slots changed on disk (a state was saved): read them again.
void quick_menu_refresh(QuickMenu* menu);
// The slot saved last, from `first` on (QUICK_MENU_SLOTS: none is used).
uint32_t quick_menu_latest_slot(const QuickMenu* menu, uint32_t first);
// When a slot was saved, short: "18:02" today, "12-24" another day ("": empty).
constexpr size_t QUICK_MENU_WHEN_MAX = 16;
void quick_menu_slot_when(const StateSlotInfo* info, char* out, size_t out_size);

// Can this button be pressed now (else it's greyed): the panel's, the desktop window's, the
// page's. `slot`: the one SAVE STATES' LOAD acts on.
bool quick_menu_press_enabled(const QuickMenu* menu, const QuickMenuState* state, QuickMenuPress press, uint32_t slot);

// Before drawing, every frame: reads the slots again when asked to.
void quick_menu_update(QuickMenu* menu, const CoreSession* session);
void quick_menu_state(QuickMenuState* state, const QuickMenu* menu, const Localization* strings, const char* core_name,
                      const char* game_name, bool touch, bool undo_save, bool undo_load);
// SHADER's presets: the user's and the shipped ones (shader_presets.h), ending in `extension`.
void quick_menu_read_presets(QuickMenu* menu, const std::vector<std::string>* folders, const char* extension);
// A preset's file name without its folder and extension.
std::string quick_menu_preset_label(const char* path);
// Draws the panel while open.
// `options_ui`: CORE OPTIONS' SAVE TO and SECTION (the window's own).
void quick_menu_draw(QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* state, RetroUiFont* pixel_font,
                     int32_t scale, QuickMenuAction* action);
// The same as the desktop window (quick_menu_window.cpp; menu->window).
void quick_menu_window_draw(QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* state, RetroUiFont* pixel_font,
                            int32_t scale, QuickMenuAction* action);
// BACK with a row's list of values up: the list closes, true; in a sublist: up,
// true. Else false (BACK closes the panel).
bool quick_menu_back(QuickMenu* menu);
bool quick_menu_has_back(const QuickMenu* menu);
// Its sublists and lists (quick_menu_pages.cpp). The sublist BACK goes up to:
QuickMenuSub quick_menu_sub_parent(const QuickMenu* menu);
void quick_menu_open_sub(QuickMenu* menu, QuickMenuSub sub);
void quick_menu_open_picker(QuickMenu* menu, QuickMenuPicker picker, uint32_t index);
void quick_menu_close_picker(QuickMenu* menu);
// PAIRING is up; ... on the pages of the process (PairWindow::panel).
bool quick_menu_pairing_up(const QuickMenu* menu);
bool quick_menu_pair_process_up(const QuickMenu* menu);
// Every frame: the process's step decides its page (its end: PAIRING).
void quick_menu_follow_pairing(QuickMenu* menu, const PairWindow* window, const Pairing* pairing);
void quick_menu_type_digit(PairWindow* window, uint32_t digit);
void quick_menu_type_delete(PairWindow* window);
// Closes it (X or beside it), makes the picked slot the session's (F2 / F4
// follow it), changes page and loads the slots' thumbnails and the big
// picture. What `press` asks is app_ui.cpp's.
void quick_menu_apply(QuickMenu* menu, const QuickMenuAction* action, CoreSession* session);

// Its strip's tabs as another level of a phone's panel shows them (SETTINGS
// over the QUICK MENU, panel_levels.h): each tab's glyph, whether it's usable
// and its page (QuickMenuPage), in the strip's order.
void quick_menu_strip_tabs(PanelStrip* strip);
// The QUICK MENU on `page`, as a tap on its tab (SETTINGS' strip on a phone).
void quick_menu_show_page(QuickMenu* menu, QuickMenuPage page);

// Uploads newly loaded pictures. Call after app_shell_acquire, outside
// rendering (where the game's video is uploaded).
void quick_menu_upload(QuickMenu* menu, AppShell* shell);

// Frees the textures (waits for the GPU).
void quick_menu_destroy(QuickMenu* menu, AppShell* shell);

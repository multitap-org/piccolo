#pragma once

// QUICK MENU (F1, START with HOTKEY, BACK on a pad, MENU on the touch pad,
// while a game runs): the actions on the running game, a panel from the right
// edge over the game, the same on the desktop, a TV, a phone and the browser
// (B19, Andrés 2026-12-01; mockup https://claude.ai/artifact/DDbbL7SGu1FMnC7w6xdUMn,
// option B: vertical tabs, glyphs only). retroui's side panel draws it
// (side_panel.h: how wide by the screen's shape, tooltips with the mouse, the
// help bar with the keyboard or a gamepad, first tap picks and second tap uses
// on touch).
//
//   +- GAME ------------- QUICK MENU > +
//   | |>| SUPER METROID - SNES9X       |   the title: the open tab's name
//   | |#| [RESUME                    ] |
//   | |@| [QUICK SAVE ][QUICK LOAD   ] |
//   | |o| [GAME DVR                  ] |   GAME: RESUME, the quick slot, GAME DVR,
//   | |*| [SCREENSHOT                ] |   SCREENSHOT, the resets, CLOSE GAME
//   | |T| [SOFT RESET ][HARD RESET   ] |
//   | |+| [CLOSE GAME                ] |
//   | |o|                              |   tabs: GAME, SAVE STATES, REMOTE PLAY
//   | |=|                              |   TOGETHER, NETPLAY, CHEATS, ACHIEVEMENTS
//   | GAME: RESUME, THE QUICK SLOT...  |   (the last three greyed: IN DEVELOPMENT),
//   +----------------------------------+   CONTROLS, SHADER, CORE OPTIONS
//
// A glyph is explained by the title (the open tab) and by its own help: the
// tooltip under the mouse, the help bar for the focused one. LB / RB (PAGE UP /
// DOWN) change tabs from anywhere; the d-pad's left enters the strip. CONTROLS,
// SHADER and CORE OPTIONS open CORE CONFIGURATION on that part.
//
// RESUME goes straight back to the game, running: it also lifts the player's
// own pause (PAUSE), so one press always plays (B3). BACK (Esc, B, ›, a tap
// beside the panel) only closes it: a pause of the player's stays
// (QUICK_MENU_BACK_RESUMES flips that; app_ui_modes.cpp).
//
// SAVE STATES opens on the slot saved last. The keyboard: 0-9 pick a slot, S
// saves, L loads; a gamepad: X saves, Y loads (QUICK_MENU_PAD_SAVE_LOAD).
// A / Enter on a slot only picks it, so a state is never overwritten by
// accident.
//
// Split like every window: quick_menu_update reads the slots and
// quick_menu_state fills what the panel shows (no GUI), quick_menu_draw
// draws it and records what was pressed, and quick_menu_apply acts on it (no
// GUI): the session's slot, the pictures to load, the page. What a press does
// to the game is app_ui.cpp's (the actions it shares with the GAME menu).

#include <cstdint>
#include <vector>

#include "core_session.h"
#include "guest_window.h"   // GuestWindowGuest, GuestWindowAction: REMOTE PLAY TOGETHER's guests
#include "localization.h"
#include "side_panel.h"
#include "ui_picture.h"

struct AppShell;
#include "retro_ui_font.h"

// Each choice Andrés may flip after trying it (2026-12-01).
constexpr bool QUICK_MENU_QUICK_SLOTS_ON_LIST = true;    // QUICK SAVE / QUICK LOAD on the main list
constexpr bool QUICK_MENU_PAD_SAVE_LOAD = true;          // X / Y save / load the picked slot on SAVE STATES
constexpr bool QUICK_MENU_TOUCH_RESUME_FIRST_TAP = true; // touch: RESUME acts on the first tap (BACK and › always do)
constexpr bool QUICK_MENU_BACK_RESUMES = false;          // BACK also lifts the player's pause, as RESUME
// Placeholders, so the list is as long as it will be: greyed, IN DEVELOPMENT.
constexpr bool QUICK_MENU_SHOW_NETPLAY = true;
constexpr bool QUICK_MENU_SHOW_CHEATS = true;
constexpr bool QUICK_MENU_SHOW_ACHIEVEMENTS = true;

// piccolo's savestate slots, 0..9 (host-libretro takes any number: the
// range is piccolo's). The quick slot, 0: QUICK SAVE / QUICK LOAD (the GAME
// menu's and QUICK MENU's) save and load it whatever slot is selected.
constexpr uint32_t QUICK_MENU_SLOT_FIRST = 0;
constexpr uint32_t QUICK_MENU_SLOT_LAST = 9;
constexpr uint32_t QUICK_SLOT = 0;

enum class QuickMenuPress
{
    none,
    resume,       // RESUME: back to the game, the player's pause lifted too
    quick_save,   // the quick slot
    quick_load,
    screenshot,
    soft_reset,
    hard_reset,   // the core and the game loaded again
    config,       // open CORE CONFIGURATION (a MAIN MENU window: QUICK MENU closes)
    close_game,
    save,         // save to `slot`
    load,         // load `slot`
    dvr,          // GAME DVR: the rewind DVR (a window widget: it replaces QUICK MENU)
    undo_save,    // UNDO SAVE: `slot` back as before its last save
    undo_load,    // UNDO LOAD: the game back as before the last state load
    remote_open,  // LINK AND SETTINGS: TOOLS > REMOTE PLAY (a MAIN MENU window)
};

// The tabs (option B): each a glyph down the panel's left edge.
enum class QuickMenuPage
{
    list,           // GAME
    states,         // SAVE STATES
    remote,         // REMOTE PLAY TOGETHER
    netplay,        // placeholders (QUICK_MENU_SHOW_*): greyed, IN DEVELOPMENT
    cheats,
    achievements,
    controls,       // CORE CONFIGURATION's parts: a button that opens it there
    shader,
    options,
    count,
};

constexpr uint32_t QUICK_MENU_SLOTS = QUICK_MENU_SLOT_LAST + 1;   // [FIRST..LAST] used
constexpr size_t   QUICK_MENU_LABEL_MAX = 24;

struct QuickMenu
{
    bool          open = false;
    bool          opening = false;   // opened since the last draw: the panel slides in, the focus on RESUME
    QuickMenuPage page = QuickMenuPage::list;
    bool          page_changed = false;   // a new page this frame: the focus on its first item
    uint32_t      slot = QUICK_MENU_SLOT_FIRST;   // the selected slot
    StateSlotInfo slots[QUICK_MENU_SLOTS] = {};
    bool          undo[QUICK_MENU_SLOTS] = {};   // the slot has an undo (UNDO SAVE), read with `slots`
    bool          refresh = true;   // read the slots again on the next update
    bool          pick_latest = false;   // SAVE STATES just opened: pick the slot saved last once they're read
    SidePanel     panel;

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
    bool                undo_load = false;     // a state load can be undone (UNDO LOAD)
    uint32_t            latest = QUICK_MENU_SLOTS;   // the slot saved last (QUICK_MENU_SLOTS: none)
    char                labels[QUICK_MENU_SLOTS][QUICK_MENU_LABEL_MAX] = {};   // "3 · 00:30" (today), "1 · 11-24", "2"
    char                numbers[QUICK_MENU_SLOTS][4] = {};   // "3": SAVE STATES' row
    char                slot_names[QUICK_MENU_SLOTS][QUICK_MENU_LABEL_MAX] = {};   // "SLOT 3": its help's name
    char                when[QUICK_MENU_LABEL_MAX] = {};   // the selected slot's date and time, "2026-11-25 14:32" ("": empty)
    // REMOTE PLAY TOGETHER (filled by app_ui.cpp under the network lock).
    bool                remote_live = false;   // a link is up
    GuestWindowGuest    guests[NET_MAX_PEERS];
};

struct QuickMenuAction
{
    QuickMenuPress    press = QuickMenuPress::none;
    bool              closed = false;        // ›, or a tap beside it
    bool              slot_picked = false;   // `slot` changed this frame (a slot, 0-9)
    bool              open_page = false;     // go to `page` (◀ back to the list too)
    QuickMenuPage     page = QuickMenuPage::list;
    GuestWindowAction guest;                 // KICK / BAN (guest_window_apply takes it, under the network lock)
    uint32_t          config_tab = UINT32_MAX;   // with `config`: open CORE CONFIGURATION on this part (CoreConfigTab)
};

// Opens on `slot` (the session's current slot), on its main list.
void quick_menu_open(QuickMenu* menu, uint32_t slot);

// The slots changed on disk (a state was saved): read them again.
void quick_menu_refresh(QuickMenu* menu);

// Before drawing, every frame: reads the slots again when asked to.
void quick_menu_update(QuickMenu* menu, const CoreSession* session);
void quick_menu_state(QuickMenuState* state, const QuickMenu* menu, const Localization* strings, const char* core_name,
                      const char* game_name, bool touch, bool undo_load);
// Draws the panel while open.
void quick_menu_draw(QuickMenu* menu, const QuickMenuState* state, RetroUiFont* pixel_font, int32_t scale,
                     QuickMenuAction* action);
// A gamepad's X / Y on SAVE STATES (app_input.cpp reads them from the
// controller that drives the UI): save / load the picked slot, as S / L.
// Returns the press, or none when SAVE STATES isn't the page up.
QuickMenuPress quick_menu_pad_button(const QuickMenu* menu, bool save);
// BACK on a page inside it: back to its list, true. Option B's tabs aren't
// pages: always false (BACK closes the panel).
bool quick_menu_back(QuickMenu* menu);
// Closes it (› or beside it), makes the picked slot the session's (F2 / F4
// follow it), changes page and loads the slots' thumbnails and the big
// picture. What `press` asks is app_ui.cpp's.
void quick_menu_apply(QuickMenu* menu, const QuickMenuAction* action, CoreSession* session);

// Only the page change (◀, a page opened): MENU > DEBUG's preview, with no session.
void quick_menu_apply_page(QuickMenu* menu, const QuickMenuAction* action);

// Uploads newly loaded pictures. Call after app_shell_acquire, outside
// rendering (where the game's video is uploaded).
void quick_menu_upload(QuickMenu* menu, AppShell* shell);

// Frees the textures (waits for the GPU).
void quick_menu_destroy(QuickMenu* menu, AppShell* shell);

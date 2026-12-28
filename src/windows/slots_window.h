#pragma once

// SAVE SLOTS (F3, between SAVE STATE and LOAD STATE's F2 and F4; Andrés,
// 2026-12-25): the nine slots on SCREEN MANAGER's sheet, over the game.
// Mockup: slot-manager.
//
//                       +-------------+
//                       |             |
//                       | [ picture ] |
//                       |             |
//                       +-------------+
//   +-------------------------------------------------------------+
//   | ### SAVE SLOTS ############################################ |
//   | +-------+ +-------+ +-------+ +-------+ +-------+           |
//   | |SLOT 1 | |SLOT 2 | |SLOT 3 | |SLOT 4 | |SLOT 5 |  ...      |
//   | |[ pic ]| |[ pic ]| |[ pic ]| |[ pic ]| | EMPTY |           |
//   | | 18:02 | | 12-24 | | 19:15 | |LATEST | |       |           |
//   | |[O SAVE| |[O SAVE| |[O SAVE| |[O SAVE| |[SAVE ]|           |
//   | |[LOAD ]| |[LOAD ]| |[LOAD ]| |[LOAD ]| |[LOAD ]|           |
//   | +-------+ +-------+ +-------+ +-------+ +-------+           |
//   +-------------------------------------------------------------+
//
// The slot the focus reaches is the one in use at once, as SCREEN MANAGER's
// layouts: what SAVE STATE and LOAD STATE act on, their keys here too. Its
// picture shows big over the sheet (Andrés, 2026-12-28). Under
// its picture, SAVE and LOAD (PORT MANAGER's buttons; Andrés, 2026-12-25):
// SAVE over a used slot is held, as QUICK MENU's. Either goes back to the game.
// ACCEPT, a click or a tap on the picture or over the sheet, its hotkey or BACK
// closes it. The quick slot isn't here (QUICK SAVE, QUICK LOAD). On an upright
// screen the cards are rows.
//
// The app fills its state (app_slots_view, from the QUICK MENU's slots and
// pictures: read once for both); slots_window_draw draws it and records the
// answer; the app acts on it (app_slots_apply).

#include <cstdint>

#include "bottom_sheet.h"
#include "localization.h"
#include "retro_ui_font.h"

constexpr uint32_t SLOTS_WINDOW_COUNT = 9;

struct SlotsWindowCard
{
    char     name[32] = {};     // "SLOT 3"
    char     when[32] = {};     // "18:02" (today), "12-24"; "": empty
    bool     used = false;
    bool     unreadable = false;
    bool     latest = false;    // the state saved last
    uint64_t picture = 0;       // the GUI's texture; 0: none
    float    u_max = 0.0f;
    float    v_max = 0.0f;
    uint32_t picture_width = 0;    // its pixels, as it is seen
    uint32_t picture_height = 0;
};

struct SlotsWindowState
{
    const Localization* strings = nullptr;
    SlotsWindowCard     cards[SLOTS_WINDOW_COUNT];
    uint32_t            picked = 0;        // the card of the slot in use: it has the focus when it opens
    char                save_key[72] = {}; // SAVE STATE's and LOAD STATE's on what drives: "F2", "SELECT + RB" ("": a finger or the mouse)
    char                load_key[72] = {};
    bool                touch = false;     // taller buttons
    bool                no_load = false;   // the link cable runs consoles: LOAD greyed (a press says why)
    uint64_t            now_ms = 0;        // (the sheet slides up)
};

// What has the focus on a card: the button guide names what ACCEPT does there.
enum class SlotsWindowFocus
{
    card,
    save,        // a press saves (an empty slot)
    save_over,   // held
    load,
    none,        // LOAD on an empty slot: ACCEPT does nothing
};

struct SlotsWindowAction
{
    bool     focused = false;   // a card has the focus: `card` is its slot (in use at once)
    uint32_t card = 0;
    SlotsWindowFocus on = SlotsWindowFocus::card;
    bool     close = false;     // ACCEPT, a click or a tap on a card or over the sheet
    bool     save = false;      // its SAVE
    bool     load = false;      // its LOAD
};

void slots_window_draw(const SlotsWindowState* state, BottomSheet* sheet, RetroUiFont* pixel_font, int32_t scale, bool opening,
                       SlotsWindowAction* action);

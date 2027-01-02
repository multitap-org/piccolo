#pragma once

// SAVE FILE (Andrés, 2027-01-02, mockup save-file): which of the game's four
// saves (save_files.h) it is played with, on SAVE SLOTS' sheet:
//
//   +-------------------------------------------------------------+
//   | ### SAVE FILE · POKEMON RUBY ############################## |
//   | +------------+ +------------+ +------------+ +------------+ |
//   | |SAVE 1 IN USE| SAVE 2      | |SAVE 3      | |SAVE 4      | |
//   | |TODAY 18:20 | |2026-12-28  | |EMPTY       | |EMPTY       | |
//   | |STARTED HERE| |FROM GBA 2  | |            | |            | |
//   | |[ PLAYING  ]| |[  PLAY    ]| |[  NEW     ]| |[  NEW     ]| |
//   | |            | |            | |[  COPY    ]| |[  COPY    ]| |
//   | +------------+ +------------+ +------------+ +------------+ |
//   +-------------------------------------------------------------+
//
// The same sheet asks where a copy comes from (COPY: a list, a row per save
// of the game, scrolling when they don't fit), asks as the game opens when a
// save elsewhere is newer, and which of the four goes when none is free. So it
// is drawn from plain cards: three lines and up to two buttons each, which the
// app fills and acts on (app_save_file.h). Later, a file picked by hand (a
// memory card) is one more card. On an upright screen the cards are rows, as
// in the list; a row's buttons go under its lines when they don't fit beside
// them.

#include <cstdint>
#include <string>
#include <vector>

#include "bottom_sheet.h"
#include "retro_ui_font.h"

constexpr uint32_t SAVE_FILE_BUTTONS_MAX = 2;

struct SaveFileButton
{
    std::string label;
    std::string help;
    bool        usable = true;   // greyed: it keeps the focus, for its help
    bool        hold = false;    // held: it writes over a save
};

struct SaveFileCard
{
    std::string    name;     // "SAVE 1"
    std::string    badge;    // at the name's right: IN USE, NEWER, GBA 2 ("": none)
    std::string    when;     // "TODAY 18:20", EMPTY
    std::string    from;     // "STARTED HERE", "SAVES/mgba"
    SaveFileButton buttons[SAVE_FILE_BUTTONS_MAX];
    uint32_t       button_count = 0;
};

struct SaveFileWindowState
{
    std::string title;
    std::vector<SaveFileCard> cards;
    std::string back;             // a button under a list: BACK ("": none)
    bool        list = false;     // rows that scroll, not one card beside the other
    uint32_t    picked = 0;       // the card outlined: it has the focus when the sheet opens
    bool        touch = false;    // taller buttons
    uint64_t    now_ms = 0;       // (the sheet slides up)
};

struct SaveFileWindowAction
{
    bool     focused = false;   // one of `card`'s buttons has the focus
    uint32_t card = 0;
    bool     pressed = false;   // `button` of `card`
    uint32_t button = 0;
    bool     back = false;      // BACK's button
    bool     close = false;     // a click or a tap over the sheet
};

// `opening`: it just opened, or its cards are others now: `picked` takes the
// focus. Until the action says it has it: a list below the screen takes none.
void save_file_window_draw(const SaveFileWindowState* state, BottomSheet* sheet, RetroUiFont* pixel_font, int32_t scale, bool opening,
                           SaveFileWindowAction* action);

#pragma once

// LINK CABLE · GAME BOY ADVANCE (EXPERIMENTAL; Andrés, 2026-12-16; mockup
// piccolo-agents docs/mockups/link-request): how many consoles join the
// game's link cable, and with which game. The HOLD START card opens it (the
// game tried the cable: link_request.h), and so does the manual way in: START
// on pad N, or a console card's START in PORT MANAGER (it replaces the old
// START THE SAME / A DIFFERENT GAME choice).
//
//   +--------------------------------------------------------------+
//   | ### LINK CABLE · GAME BOY ADVANCE ########################### |
//   |  THE GAME IS TRYING TO START A LINK CABLE SESSION.            |
//   |  HOW MANY PLAYERS WILL JOIN?                                  |
//   |  +---------+ +---------+ +---------+                          |
//   |  |    2    | |    3    | |    4    |                          |   the count: 2 up to the cable's most;
//   |  +---------+ +---------+ +---------+                          |   greyed up to the consoles running
//   |  WHICH GAME?                                                  |
//   |  +-----------------------+ +-----------------------+          |
//   |  | PICCOBOTS             | | LOAD A DIFFERENT GAME |          |
//   |  +-----------------------+ +-----------------------+          |
//   |  [ ] COPY GBA 1'S SAVE TO THE OTHERS                          |   the game's own, GBA 1 has a save;
//   |  GBA 2 HAS ITS OWN SAVE: COPYING REPLACES IT.                 |   off by default
//   |  [ START ] [ CANCEL ]                                         |
//   |  (the help line, a pad's or the keys')                        |
//   +--------------------------------------------------------------+
//    (the button guide's line)
//
// PORT MANAGER's sheet (bottom_sheet.h), as SCREEN MANAGER: the same look
// on every platform. UP / DOWN move between the rows, LEFT / RIGHT pick in
// the count's and the game's row (the focus entering a row goes to its
// pick), ACCEPT toggles COPY and presses START / CANCEL; a click or a tap
// picks or presses. BACK is CANCEL (the layer's close). Each item has its
// help: the mouse's tooltip, a pad's help line.
//
// The app fills the state (app_link_ui_view; DEBUG's preview its own) and
// acts on the answer (app_link_ui_apply).

#include <cstdint>

#include "bottom_sheet.h"
#include "localization.h"
#include "retro_ui_font.h"

constexpr uint32_t LINK_CABLE_CONSOLES = 4;   // the most the widget offers (console 1 included)

struct LinkCableWindowState
{
    const Localization* strings = nullptr;
    char     long_name[64] = {};    // GAME BOY ADVANCE (the title's)
    char     names[LINK_CABLE_CONSOLES + 1][32] = {};   // [n]: console n's short name, GBA 1 .. GBA 4
    char     game_name[96] = {};    // the game's own (its file's name), the first choice
    char     lead[192] = {};        // the line under the title
    uint32_t running = 1;           // the highest console running (1: the game alone): the count starts past it
    uint32_t most = 2;              // the most consoles the cable joins (2..LINK_CABLE_CONSOLES)
    bool     copy_offered = false;  // GBA 1 has a save: COPY's row (with the game's own)
    bool     own_save[LINK_CABLE_CONSOLES + 1] = {};   // console n has a save of its own (COPY replaces it)
    bool     asked = false;         // opened from the card: CANCEL silences it (its help says so)
    // The choices so far (the app keeps them between frames).
    uint32_t count = 2;
    uint32_t game = 0;              // 0: the game's own, 1: LOAD A DIFFERENT GAME
    bool     copy = false;
    bool     preview = false;       // DEBUG's: a window of its own (the real one may be up too)
    uint64_t now_ms = 0;
};

// Kept by the caller while it's open.
struct LinkCableWindowMemory
{
    BottomSheet sheet;
    int32_t     focused = -1;   // the item with the focus last frame
    int32_t     refocus = -1;   // give the focus to this one next frame (a row entered: its pick)
    float       help_height = 0.0f;   // the help line's, as the sheet took it last frame (window pixels): it grows by that
};

struct LinkCableWindowAction
{
    uint32_t count = 0;    // the choices now (the app keeps them)
    uint32_t game = 0;
    bool     copy = false;
    bool     start = false;
    bool     cancel = false;
};

// `opening`: its first frame (it slides up, the focus on the count's pick).
void link_cable_window_draw(const LinkCableWindowState* state, LinkCableWindowMemory* memory, RetroUiFont* pixel_font,
                            int32_t scale, bool opening, LinkCableWindowAction* action);

// The texts the app and the preview share.
// "GBA 2", "GBA 2 AND GBA 3", "GBA 2, GBA 3 AND GBA 4": consoles first..last.
void link_cable_list(const LinkCableWindowState* state, uint32_t first, uint32_t last, char* out, size_t out_size);
// "a b": a space between them unless `b` starts with punctuation ("GBA 1'S").
void link_cable_join(const char* a, const char* b, char* out, size_t out_size);

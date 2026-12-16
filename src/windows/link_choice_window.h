#pragma once

// The link cable's console card (PORT MANAGER's GBA 2 START) asks which game
// the new console plays (Andrés, 2026-12-08):
//
//   +- GAME BOY ADVANCE 2 -------------------------+
//   | SN30 PRO PLAYS ON IT. WHICH GAME?            |
//   | [START THE SAME GAME]                        |
//   | [START A DIFFERENT GAME]                     |
//   | [CANCEL]                                     |
//   +----------------------------------------------+
//
// The title is the console's long name ("aqui no hace falta abreviar").
// START THE SAME GAME starts it at once with console 1's game; START A
// DIFFERENT GAME opens LOAD GAME with the CORE read-only (the game's core:
// the cable joins one core), in console 1's game folder. Console 1 pauses
// meanwhile or not, as the pause settings say for any window.
//
// Split like every window: link_choice_window_state fills what it shows (no
// GUI), link_choice_window_draw draws it and records the answer; the app acts
// on it (app_link_ui.h). It keeps no state of its own.

#include <cstdint>

#include "localization.h"

#include "retro_ui_font.h"

enum class LinkChoice
{
    none,        // still open
    same,        // START THE SAME GAME
    different,   // START A DIFFERENT GAME
    cancel,
};

struct LinkChoiceWindowState
{
    const Localization* strings = nullptr;
    char title[64] = {};     // the console's long name: GAME BOY ADVANCE 2
    char device[96] = {};    // the controller that plays it: SN30 PRO ("" : none named)
};

struct LinkChoiceWindowAction
{
    LinkChoice choice = LinkChoice::none;
};

void link_choice_window_state(LinkChoiceWindowState* state, const Localization* strings, const char* title,
                              const char* device);
// Draws the dialog (centered; a page's modal on a phone or a console).
void link_choice_window_draw(const LinkChoiceWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                             LinkChoiceWindowAction* action);

#pragma once

// MISC > HELP, F1 (Andrés, 2026-12-28; mockup docs/mockups/help): piccolo
// explained by sections (help_sections.h), the list at the left and the text
// at its right, with buttons that open what it talks about.
//
//   +- HELP --------------------------------------------- X -+
//   | START HERE    | 1. INSTALL A CORE                      |
//   | THE SCREEN    | A CORE IS THE PROGRAM THAT RUNS THE    |
//   | HOTKEYS       | GAMES OF A SYSTEM...                   |
//   | ...           | [OPEN CORE MANAGER]                    |
//   +--------------------------------------------------------+
//
// A phone: the list is a page, and each section another one.
//
// Split like every window: the app fills HelpWindowState, help_window_draw
// draws it and records the presses, help_window_apply acts on them (no GUI).

#include <cstdint>

#include "help_sections.h"
#include "localization.h"
#include "retro_ui_font.h"

struct HelpWindow
{
    bool        open = false;
    bool        opening = false;   // the next frame is its first: the focus goes to the list
    HelpSection section = HelpSection::start;
    bool        reading = false;   // a page: the section shows, not the list
};

struct HelpWindowState
{
    const Localization* strings = nullptr;
    HelpKeys            keys;
    bool                usable[static_cast<uint32_t>(MenuAction::separator) + 1] = {};   // by MenuAction: its button does something now
};

struct HelpWindowAction
{
    bool        closed = false;    // its X
    bool        chosen = false;    // a section of the list
    HelpSection section = HelpSection::start;
    bool        list = false;      // back to the list (a page)
    MenuAction  pressed = MenuAction::none;
};

void help_window_open(HelpWindow* window);
// Up from a section to the list; false: it wasn't in one.
bool help_window_back(HelpWindow* window);

void help_window_draw(HelpWindow* window, const HelpWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                      HelpWindowAction* action);
void help_window_apply(HelpWindow* window, const HelpWindowAction* action);

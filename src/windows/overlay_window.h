#pragma once

// OVERLAY BUTTON: what a loose button of the touch gamepad plays, or a menu's
// shape and entries (EDIT LAYOUT's EDIT, + BUTTON and + MENU). Whose layout it is in is
// EDIT LAYOUT's SCOPE.
//
//   +- MENU -------------------------------------+
//   | ICON   (i)  [AUTO                      v]  |
//   | LABEL       [                           ]  |
//   | TYPE        [RADIAL                    v]  |   a menu's, then its entries
//   | -- ENTRIES ------------------------------- |
//   | ENTRY  (i)  [2. SAVE STATE             v]  |   the one being changed
//   | [+ ENTRY] [UP] [DOWN] [DELETE]             |
//   | ICON, TYPE, ACTION, LABEL: the entry's     |   (a button has only these, its own)
//   | [         SAVE AS GLOBAL ELEMENT         ] |
//   | [                  DONE                  ] |
//   +--------------------------------------------+
//
// GLOBAL ELEMENTS (ELEMENTS' button; Andrés, 2026-12-26) is the same window with
// the ones saved from any layout: ELEMENT picks one, ADD puts a copy of it in this
// layout, DELETE forgets it.
//
// (Andrés, 2026-12-26: the icon first, in its own row; the entries in a choice.)
//
// Split like every window: the app fills OverlayWindowState, overlay_window_draw
// draws it and records what was done, overlay_window_apply changes the set (no
// GUI); EDIT LAYOUT's DONE keeps it.

#include <cstdint>
#include <string>
#include <vector>

#include "localization.h"
#include "pad_extras_view.h"
#include "retro_ui_font.h"

// Something a button may play, by kind.
struct OverlayChoice
{
    std::string id;      // PadExtraAction's
    std::string label;
    std::string glyph;   // its own; "": only text
};

struct OverlayChoices
{
    std::vector<OverlayChoice> kinds[PAD_EXTRA_KIND_COUNT];
};

struct OverlayWindow
{
    bool    open = false;
    int32_t extra = 0;    // the one being changed
    int32_t entry = 0;    // a menu's entry being changed
    bool    elements = false;   // GLOBAL ELEMENTS instead, on `element`
    int32_t element = 0;
};

struct OverlayWindowState
{
    const Localization*   strings = nullptr;
    const OverlayChoices* choices = nullptr;
    const PadGlyphs*      glyphs = nullptr;
    const PadExtras*      elements = nullptr;   // the global ones
};

// The entries' buttons, on the one being changed (OverlayWindow::entry).
enum class OverlayEntryPress
{
    none,
    add,      // `entry` at the end
    up,
    down,
    remove,
};

// GLOBAL ELEMENTS' buttons, on the one picked (OverlayWindow::element).
enum class OverlayElementPress
{
    none,
    add,
    remove,
};

// What the user did this frame.
struct OverlayWindowAction
{
    bool              button_set = false;   // the button's (or the menu's) own action is now `button`
    PadExtraAction    button;
    bool              shape_set = false;
    PadExtraShape     shape = PadExtraShape::ring;
    int32_t           entry_picked = -1;    // an entry picked in ENTRY, to change it
    OverlayEntryPress entry_press = OverlayEntryPress::none;
    bool              entry_set = false;    // the entry being changed is now `entry`
    PadExtraAction    entry;
    bool                save_element = false;   // SAVE AS GLOBAL ELEMENT
    int32_t             element_picked = -1;
    OverlayElementPress element_press = OverlayElementPress::none;
    bool close = false;
};

// An action's name and glyph as they're drawn (the user's, else its own).
PadExtraFace overlay_action_face(const OverlayChoices* choices, const PadExtraAction* action);
// Every button's and entry's.
void overlay_faces(const OverlayChoices* choices, const PadExtras* extras, std::vector<PadExtraFaces>* faces);

void overlay_window_open(OverlayWindow* window, int32_t extra);
void overlay_window_open_elements(OverlayWindow* window);
void overlay_window_draw(OverlayWindow* window, const PadExtras* extras, const OverlayWindowState* state,
                         RetroUiFont* pixel_font, int32_t scale, OverlayWindowAction* action);
// Does it to the set (the global elements are onscreen_pad.h's).
void overlay_window_apply(OverlayWindow* window, PadExtras* extras, const OverlayWindowAction* action);

#pragma once

// OVERLAY BUTTON: what a loose button of the touch gamepad plays, or a menu's
// shape and entries (EDIT LAYOUT's CHANGE, + BUTTON and + MENU). It edits the
// set in place; EDIT LAYOUT's DONE keeps it.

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
};

struct OverlayWindowState
{
    const Localization*   strings = nullptr;
    const OverlayChoices* choices = nullptr;
    const PadGlyphs*      glyphs = nullptr;
    bool                  game_scope = false;   // the game has its own set
    bool                  game = false;         // a game's name is known: it may have one
};

struct OverlayWindowAction
{
    bool changed = false;
    bool set_scope = false;
    bool game_scope = false;
    bool close = false;
};

// An action's name and glyph as they're drawn (the user's, else its own).
PadExtraFace overlay_action_face(const OverlayChoices* choices, const PadExtraAction* action);
// Every button's and entry's.
void overlay_faces(const OverlayChoices* choices, const PadExtras* extras, std::vector<PadExtraFaces>* faces);

void overlay_window_open(OverlayWindow* window, int32_t extra);
void overlay_window_draw(OverlayWindow* window, PadExtras* extras, const OverlayWindowState* state, RetroUiFont* pixel_font,
                         int32_t scale, OverlayWindowAction* action);

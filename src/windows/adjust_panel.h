#pragma once

// A full screen widget with rows to adjust while the game is seen (IMAGE
// SETTINGS, the shader's PARAMETERS; Andrés, 2026-12-03; piccolo-agents
// docs/mockups/image-mobile): everything but the rows.
//
//   +------------------+  TITLE                       X
//   |                  |  SCOPE [GLOBAL][CORE][GAME] (from the QUICK MENU: [CORE][FOLDER][GAME])
//   |     the game     |    the rows, which scroll
//   |                  |
//   |                  |
//   +------------------+  [HOLD: ORIGINAL] [RESET ALL]
//
// The game moves to the left, or on an upright screen to the top. On a console
// the buttons aren't there: RESET ALL is the last row, ORIGINAL is ALTERNATE held.
//
//   retro_ui_push_theme(...);
//   adjust_panel_begin(...);
//   if (action.rows)
//   {
//       each row: adjust_panel_row_begin, the row, adjust_panel_row_end
//   }
//   adjust_panel_end(...);
//   retro_ui_pop_theme();

#include <cstdint>

#include "localization.h"
#include "settings.h"

#include "retro_ui_font.h"

// What it keeps between frames, from opening to closing.
struct AdjustPanel
{
    bool was_open = false;         // it was drawn last frame: the first one takes the focus
    bool focus_scope = false;      // the scope chosen takes the focus
    bool focus_buttons = false;    // the first button does
    bool scope_focused = false;    // the focus is on a scope
    bool buttons_focused = false;  // ... on a button under the list
    bool list_first = false;       // ... on the list's first, or last, item
    bool list_last = false;
    bool list_drawn = false;       // the list's first item was drawn, this frame
    float panel_left = 0.0f;       // the panel's left edge, window pixels (0: the screen's)
    float label_width = 0.0f;      // the rows' names' column, and a control's room beside it, window pixels
    float value_room = 0.0f;
    bool stacked = false;          // every row's name is over its control
    bool value_taken = false;      // the keys took a slider or a field
    bool original = false;         // HOLD: ORIGINAL's button is down
    float reset_hold = 0.0f;       // how much of RESET ALL's hold is done
    bool reset_focused = false;    // the keys' focus is on it
    // The UI actions (app_input.cpp, before the drawing; Andrés, 2026-12-04):
    bool pad_compare = false;      // ALTERNATE held: the picture before the changes (IMAGE: the original; PARAMETERS: the defaults)
    bool pad_reset = false;        // RESET tapped: what has the focus goes back to its start value (this frame)
    bool pad_reset_all = false;    // RESET held: RESET ALL, with no question
};

// What it shows, read only.
struct AdjustPanelState
{
    const Localization* strings = nullptr;
    const char*  id = "";
    const char*  title = "";
    SettingLayer scope = SettingLayer::global;
    bool         has_core = false;      // the scopes to choose from
    bool         has_folder = false;
    bool         has_game = false;
    bool         game_scopes = false;   // opened from the QUICK MENU: CORE, FOLDER and GAME, never GLOBAL
    bool         has_help = true;       // the rows have help: false, no bar for it
    bool         has_original = false;  // HOLD: ORIGINAL is there
    const char*  reset_all_help = "";
    float        game_width = 0.0f;     // the game's room (adjust_panel_game_area), window pixels; 0: no game,
    float        game_height = 0.0f;    // the panel has the whole screen
    // The rows, measured in the theme (window pixels): the names' column, and the
    // widest list of values.
    float        names_width = 0.0f;
    float        values_width = 0.0f;
};

// What the user did this frame.
struct AdjustPanelAction
{
    bool         rows = false;        // begin: the rows are drawn now
    bool         closed = false;      // its X
    bool         reset_all = false;   // RESET ALL was held
    bool         set_scope = false;   // `scope` was picked
    SettingLayer scope = SettingLayer::global;
};

// The game's room while it's open, from the top left of a screen that size (less
// the button guide): its left side, on an upright one its top. The panel may
// cover a bit of it, so that no control is cut.
void adjust_panel_game_area(float screen_width, float screen_height, float game_aspect, float* width, float* height);

// A name longer than this (retro pixels) shouldn't count for names_width where the
// panel is narrow: it goes over its control.
constexpr float ADJUST_PANEL_NAME_MAX = 104.0f;

void adjust_panel_begin(AdjustPanel* panel, const AdjustPanelState* state, RetroUiFont* pixel_font, int32_t scale,
                        AdjustPanelAction* action);
void adjust_panel_end(AdjustPanel* panel, const AdjustPanelState* state, AdjustPanelAction* action);

// Around a row; `value_width`: its longest value's (0: not a list). Begin is true
// when the name goes over the control.
bool adjust_panel_row_begin(AdjustPanel* panel, float name_width, float value_width);
void adjust_panel_row_end(AdjustPanel* panel, bool enabled);

// A section's header; true while it's open.
bool adjust_panel_section(AdjustPanel* panel, const char* id, const char* label);

// Back inside it: the keys let go of the slider they took. False: none.
bool adjust_panel_takes_back(const AdjustPanel* panel);
void adjust_panel_back();

#pragma once

// A full screen widget with rows to adjust while the game is seen (IMAGE
// SETTINGS, the shader's PARAMETERS; Andrés, 2026-12-03; piccolo-agents
// docs/mockups/image-mobile): everything but the rows.
//
//   +------------------+  TITLE                       X
//   |                  |  SCOPE [GLOBAL][CORE][FOLDER][GAME] (from the QUICK MENU: [CORE][FOLDER][GAME])
//   |     the game     |    the rows, which scroll
//   |                  |
//   |                  |
//   +------------------+  [HOLD: ORIGINAL]
//
// The game moves to the left, or on an upright screen to the top. On a console
// the button isn't there: ORIGINAL is ALTERNATE held. No RESET ALL: RESET puts
// the focused row back, held off every scope (Andrés, 2026-12-16).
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
    float panel_left = 0.0f;       // the panel's left edge, window pixels (0: the screen's)
    float label_width = 0.0f;      // the rows' names' column, and a control's room beside it, window pixels
    float value_room = 0.0f;
    bool stacked = false;          // every row's name is over its control
    bool value_taken = false;      // the keys took a slider or a field
    bool original = false;         // HOLD: ORIGINAL's button is down
    // The UI actions (app_input.cpp, before the drawing; Andrés, 2026-12-04):
    bool pad_compare = false;      // ALTERNATE held: the picture before the changes (IMAGE: the original; PARAMETERS: the defaults)
    bool pad_reset = false;        // RESET tapped: the focused row off SCOPE, the wider one's applies (this frame)
    bool pad_reset_held = false;   // RESET held: RESET ALL
    // RESET ALL this frame: every row off SCOPE (Andrés, 2026-12-17: "Solo el scope actual"), from
    // the pad's RESET held or its button (held at the end of the last frame: `reset_all_pending`).
    bool reset_all = false;
    bool reset_all_pending = false;
    float reset_all_progress = 0.0f;   // RESET ALL's ring, while it's held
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
    bool         quick_menu = false;    // opened from the QUICK MENU: no GLOBAL (settings_view_scope_offered)
    bool         has_help = true;       // the rows have help: false, no bar for it
    bool         has_original = false;  // HOLD: HIDE is there (the panel away while held)
    bool         has_reset_all = true;  // RESET ALL is there (held)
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
void adjust_panel_end(AdjustPanel* panel, const AdjustPanelState* state);

// Around a row; `value_width`: its longest value's (0: not a list). Begin is true
// when the name goes over the control.
// HIDE held (its button or the pad's ALTERNATE): the panel not drawn, the game on the whole screen.
bool adjust_panel_hidden(const AdjustPanel* panel);
constexpr float ADJUST_PANEL_ALPHA = 0.9f;   // a little see-through over the game

bool adjust_panel_row_begin(AdjustPanel* panel, float name_width, float value_width);
void adjust_panel_row_end(AdjustPanel* panel);

// A section's header; true while it's open.
bool adjust_panel_section(AdjustPanel* panel, const char* id, const char* label);

// Back inside it: the keys let go of the slider they took. False: none.
bool adjust_panel_takes_back(const AdjustPanel* panel);
void adjust_panel_back();

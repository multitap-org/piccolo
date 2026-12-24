#pragma once

// Widgets for editing settings (settings.h) in piccolo's retro style. Shared
// by SETTINGS, INPUT, CORE SETTINGS and QUICK MENU. Use inside the retro_ui theme.
//
// One row per setting:
//
//   # LABEL           [ widget                         ] [RESET]
//
//   #      the override boxes: a square each for the core, the folder and the
//          game, filled with its color while that layer sets it, with a tooltip.
//   widget shows the value as it resolves at the scope being edited, and a
//          change goes to that scope.
//   RESET  shown when the scope being edited defines the value; removes it
//          from that scope (back to the layer below). Held: from every
//          scope (back to the default).
// Global-only settings are greyed out while a core or game scope is edited.
//
// Only the choice of controls is here. What a row shows (value, greyed out,
// marker, RESET) is decided by settings_view.h, which has no GUI; the
// controls and the row's layout are retroui's (retro_ui_controls.h), so this
// file makes no toolkit calls. Another GUI toolkit reimplements retroui.

#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "localization.h"
#include "settings.h"
#include "settings_view.h"

#include <string>
#include <vector>

struct RetroUiRow;

constexpr uint32_t SETTINGS_UI_KEY_MAX = 128;

// Two edits a frame at most: a text field reports its change when it loses
// focus, which happens on the same frame as the click on another control
// (an integer's +, a slider) that changes its own value at once.
constexpr uint32_t SETTINGS_UI_EDITS_MAX = 2;

// RESET ALL held this long: every row of the page off the scope being edited
// (Andrés, 2026-12-17). As long as every hold.
constexpr float SETTINGS_UI_RESET_HOLD_SECONDS = static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f;

// A row reset this frame (a RESET, or one of RESET ALL's), off its scope.
struct SettingsUiReset
{
    SettingLayer scope = SettingLayer::global;
    std::string  key;
};

struct SettingsUiEditEntry
{
    SettingLayer     scope  = SettingLayer::global;
    char             key[SETTINGS_UI_KEY_MAX] = {};
    SettingRowAction action = {};
};

// The settings the user changed this frame, in the order they were drawn,
// for the window's apply step (settings_ui_apply_edit), so the drawing never
// changes the settings.
struct SettingsUiEdit
{
    uint32_t            count = 0;
    SettingsUiEditEntry entries[SETTINGS_UI_EDITS_MAX] = {};
    // The rows reset this frame (a RESET, or each of RESET ALL's), each off its
    // scope: as many as the page has, its folded sections too.
    std::vector<SettingsUiReset> resets;
};

// A row's key reset off `scope` (RESET, or one of RESET ALL's).
void settings_ui_edit_reset(SettingsUiEdit* edit, SettingLayer scope, const char* key);
// A row's change, its RESET too, at `scope`: every row's, and the QUICK MENU's.
void settings_ui_edit_add(SettingsUiEdit* edit, SettingLayer scope, const char* key, const SettingRowAction* action);

// Which layer edits go to: SettingLayer::global, ::core or ::game.
struct SettingsUiContext
{
    const Settings*     settings    = nullptr;
    const Localization* strings     = nullptr;   // UI text (piccolo_text.h)
    SettingLayer scope       = SettingLayer::global;
    float        label_width = 0.0f;   // width of the label column
    bool         no_reset    = false;    // no RESET on the rows (a button of the gamepad does it)
    // Numbers with a fraction as a field with - and + (SETTINGS and INPUT:
    // Andrés, 2026-12-20), not a slider (PICTURE SETTINGS' picture controls).
    bool         real_fields = false;
    SettingsUiEdit* edit     = nullptr;   // where a change goes (the window applies it after drawing)
    // An enumeration whose values the program names now (UI SIZE: the scale
    // each gives, "AUTO (3X)"), one label per value; else their own labels.
    const char*        labels_key = nullptr;
    const char* const* labels     = nullptr;
    // ...and which value each shows as (nullptr: itself); a value shown as
    // another isn't listed, and when it's the one set, that other is marked
    // (UI SIZE: steps the clamp makes the same size are listed once).
    const uint32_t*    labels_as  = nullptr;
};

// Applies the pending edits to the settings, in order, and clears them. True
// when a value changed (as settings_view_apply).
bool settings_ui_apply_edit(Settings* settings, SettingsUiEdit* edit);

// SETTINGS and INPUT are full screen pages on a phone and on a console or TV
// (Andrés, 2026-12-08), with switches and ◀ value ▶: true there. A console's
// other windows aren't pages, so the window draws itself between the two
// calls (`was`: what settings_ui_begin_pages returned).
bool settings_ui_pages();
bool settings_ui_begin_pages();
void settings_ui_end_pages(bool was);

// A window's size on the desktop, window pixels: `base_width` x `base_height`
// retro pixels (`block` window pixels each), never bigger than the screen less
// a margin. SETTINGS' own size is the usual one.
constexpr float SETTINGS_UI_WINDOW_WIDTH = 360.0f;
constexpr float SETTINGS_UI_WINDOW_HEIGHT = 240.0f;
void settings_ui_window_size(float block, float base_width, float base_height, float* width, float* height);

// Adds an edit made by something other than a row (a button).
void settings_ui_add_edit(const SettingsUiContext* context, const char* key, const SettingRowAction* action);

// The UI action RESET for this frame's rows, in the window that has the keys'
// focus (app_input.cpp sets it each frame): a tap, the focused row off the
// scope being edited; held, RESET ALL: every row of the page off that scope,
// as the SCOPE row's RESET ALL held (Andrés, 2026-12-17: "Solo el scope actual").
void settings_ui_set_reset(bool tap, bool held);
// RESET was tapped this frame and the row just ended has the focus (a row
// drawn elsewhere: CORE OPTIONS', which have one layer to leave, SAVE TO's).
bool settings_ui_reset_on_row();
// RESET ALL this frame: the pad's RESET held, or the SCOPE row's RESET ALL (the
// rows drawn after it).
bool settings_ui_reset_all();

// One setting's row. `hint` is shown in an empty path field (e.g. the
// default folder); may be nullptr. Returns true if the user changed the
// value (the change is in context->edit, applied after drawing).
bool settings_ui_row(const SettingsUiContext* context, const char* key, const char* hint);

// The same with a note after the control, on the same line (what it does
// now); `note_help` is the note's tooltip (nullptr: none). "" = no note.
bool settings_ui_row_with_note(const SettingsUiContext* context, const char* key, const char* note, const char* note_help);

// An integer row that shows `shown` in place of the stored number (FRAME
// DELAY: the one AUTO uses now, greyed out); typing a number there changes
// nothing, RESET still clears the stored one.
bool settings_ui_row_showing(const SettingsUiContext* context, const char* key, int32_t shown);

// A folder setting changed with CHOOSE FOLDER: the row of settings_ui_row,
// but the field is read-only and a click on it returns true (the caller
// opens the picker). `hint` as in settings_ui_row; RESET as usual.
bool settings_ui_folder_row(const SettingsUiContext* context, const char* key, const char* hint);

// A path setting's row with a button after the field (e.g. CHOOSE, which
// opens a picker). Sets *button_clicked. Returns true if the user changed
// the value (typed in the field, or reset).
bool settings_ui_path_row_with_button(const SettingsUiContext* context, const char* key, const char* hint,
                                      const char* button, bool* button_clicked);

// A text setting picked from a list (e.g. the audio devices connected now).
// "" shows `empty_label`; a stored value that isn't in the list is shown
// with `missing_label` after it, and kept until something else is picked.
// Returns true if the user changed the value.
bool settings_ui_text_choice_row(const SettingsUiContext* context, const char* key, const char* const* choices,
                                 uint32_t choice_count, const char* empty_label, const char* missing_label);

// The label column's width: the widest label of the rows that have one.
float settings_ui_label_width(const Settings* settings, const Localization* strings);

// Where the controls start, from a row's left edge: the marker column (the
// override boxes) and the label column. Every row's controls start there, with
// boxes or without, in every window (Andrés, 2026-12-20: "alineado con otros
// controles"); an upright page has none (the controls go under their labels).
float settings_ui_value_column(const SettingsUiContext* context);

// A button of its own on a line (SAVE THEME..., OPTIMIZE, MEASURE AGAIN,
// MAP...) starts in the controls' column, not under the labels. Call it at
// the start of the line, before the button.
void settings_ui_to_value_column(const SettingsUiContext* context);

// The same for the rows of these settings only: a window with a few rows
// (PICTURE SETTINGS' narrow column) keeps the room for its controls.
float settings_ui_label_width_of(const Settings* settings, const Localization* strings, const char* const* keys,
                                 uint32_t key_count);

// A group of rows that can be folded away (GENERAL > REWIND, INTERFACE >
// COLORS...): a header bar across the window with `label`, and `detail` after
// it (the mode in use now; nullptr or "": none). True while it's open (draw
// its rows then). `open_at_first`: open the first time it's drawn; after
// that the toolkit keeps what the user chose, while piccolo runs. The id
// stays while the label changes (the language, the detail).
// RESET ALL reaches a folded section too: on its frame a closed section returns
// true, and its rows reset without being drawn (up to the next section). What
// else the section holds (notes, buttons, rows of its own) is skipped while
// settings_ui_unseen() says so.
bool settings_ui_section(const char* id, const char* label, const char* detail, bool open_at_first);

// True inside a folded section on RESET ALL's frame: only its rows' resets run, nothing is drawn.
bool settings_ui_unseen();
// The layer whose box a click on the row just begun cleared (once); false: none.
bool settings_ui_box_cleared(SettingLayer* layer);
// The override boxes of a setting's row (its layers that hold a value), for
// rows a window builds itself (PICTURE's PRESET, GEOMETRY, COLOR).
void settings_ui_marker_boxes(const Localization* strings, const SettingRowState* state, RetroUiRow* row);

// The SCOPE row: GLOBAL / CORE / FOLDER / GAME, the ones there are now
// (settings_view_scope_exists_now); in the QUICK MENU (`quick_menu`) no GLOBAL
// (settings_view_scope_offered). *scope is the app's one SCOPE
// (SettingsScope::layer): a pick changes it for every window.
// Returns the scope the page's rows edit: GLOBAL on a page nothing overrides
// (SCOPE greyed there), else *scope.
SettingLayer settings_ui_scope(const Settings* settings, const Localization* strings, SettingLayer* scope, bool quick_menu);
// A window's page of settings: draws its SCOPE row, and the context its rows
// are drawn with there (their changes go to `edit`).
SettingsUiContext settings_ui_page_context(const Settings* settings, const Localization* strings, SettingLayer* scope,
                                           SettingsUiEdit* edit);
// A row the page's SCOPE could override (rows drawn by hand call it; the override boxes do).
void settings_ui_note_overridable(bool overridable);

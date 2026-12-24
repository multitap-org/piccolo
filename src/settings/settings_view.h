#pragma once

// What a settings screen shows and what it does, with no GUI: the layer
// between the settings model (settings.h) and the drawing (settings_ui.h).
//
//   settings_view_row      reads the model and decides: the value at the
//                          scope being edited, greyed out or not, which
//                          override marker, whether RESET shows
//   (settings_ui draws the row from that and returns a SettingRowAction)
//   settings_view_apply    applies the action to the model: clamping,
//                          rounding, "empty means default"
//
// Another GUI toolkit would only rewrite settings_ui.cpp.

#include <cstdint>
#include <string>

#include "localization.h"
#include "settings.h"

// Longest text a row can hand back (a path).
constexpr uint32_t SETTING_ROW_TEXT_MAX = 4096;

// One setting's row, as the scope being edited sees it.
struct SettingRowState
{
    const SettingDescriptor* descriptor = nullptr;   // type, limits, enum values
    const char* key   = nullptr;
    const char* label = nullptr;   // in the current language
    const char* help  = nullptr;   // in the current language; nullptr: none
    const char* value = nullptr;   // in effect at the scope being edited, as text
    // The same value read for its type (only the field of the setting's type counts):
    bool     checked    = false;   // boolean
    uint32_t enum_index = 0;       // enumeration: index into descriptor->values (0 if unknown)
    int32_t  integer    = 0;       // integer
    float    real       = 0.0f;    // real
    uint32_t color      = 0xFF000000u;   // color, 0xFFRRGGBB
    bool enabled = true;           // false: a global-only setting while a core or game scope is edited
    SettingLayer override_layer = SettingLayer::defaults;   // core, folder or game: where the value in effect comes from
    bool overridable = false;      // a core, folder or game can set it: the override boxes show
    bool layer_set[3] = {};        // core, folder, game: that layer holds a value (its box's letter)
    bool can_reset = false;        // the scope being edited defines the value (RESET shows)
};

enum class SettingRowEdit
{
    none,
    set_bool,
    set_enum,
    set_integer,
    set_real,
    set_color,
    set_text,   // an empty text means "back to the default" (reset)
    set_empty,  // ... this one keeps it, over the layers below (PRESET: NONE)
    reset,      // RESET tapped: off the scope being edited, the layer below applies
};

// What the user did to a row, as plain data. Only the field of `edit` counts.
struct SettingRowAction
{
    SettingRowEdit edit = SettingRowEdit::none;
    bool     boolean    = false;
    uint32_t enum_index = 0;
    int32_t  integer    = 0;   // not clamped yet
    double   real       = 0.0;   // not rounded to the step yet
    uint32_t color      = 0;   // 0xFFRRGGBB
    char     text[SETTING_ROW_TEXT_MAX] = {};
};

// Fills *row for `key` at `scope`. False when the key isn't a setting.
bool settings_view_row(const Settings* settings, const Localization* strings, SettingLayer scope, const char* key,
                       SettingRowState* row);

// Applies *action to `key` at `scope`. True when a value changed (a reset
// that removed something counts).
bool settings_view_apply(Settings* settings, SettingLayer scope, const char* key, const SettingRowAction* action);

// The one SCOPE of the whole app: SETTINGS and its tabs, INPUT, CORE SETTINGS,
// the QUICK MENU (window and panel) and what they open edit there, and each
// SCOPE row picks it. One setting shown in two places is the same setting
// (Andrés, 2026-12-15).
struct SettingsScope
{
    SettingLayer layer  = SettingLayer::global;   // the one edited now
    SettingLayer picked = SettingLayer::global;   // the user's pick, kept for the session
    SettingLayer set    = SettingLayer::global;   // `layer` as these functions left it
};

// Every frame. SETTINGS opens on GLOBAL; what the user picks there stays for
// the session, through other games (Andrés, 2026-12-20: "el scope por defecto
// siempre es global, si lo cambia se mantiene por la sesión"). A layer that
// isn't there now (no game, no folder) is the nearest wider one meanwhile;
// the pick comes back with a game that has it. A `layer` changed since the
// last call is a pick (the SCOPE row writes it).
void settings_view_scope(const Settings* settings, SettingsScope* scope);

// Is there such a layer to edit now?
bool settings_view_scope_exists(SettingLayer layer, bool has_core, bool has_folder, bool has_game);
bool settings_view_scope_exists_now(const Settings* settings, SettingLayer layer);   // ... for the game the settings are on

// Every SCOPE row: these, the ones there are now, in this order.
constexpr uint32_t SETTINGS_SCOPES = 4;
constexpr SettingLayer SETTINGS_SCOPE_LAYERS[SETTINGS_SCOPES] = {SettingLayer::global, SettingLayer::core,
                                                                 SettingLayer::folder, SettingLayer::game};

// A layer's name in a SCOPE row (the defaults read as GLOBAL).
const char* settings_view_scope_name(const Localization* strings, SettingLayer layer);
// An enumeration value's label, or its key ("4:3") when it has none.
const char* settings_view_enum_label(const Localization* strings, const SettingEnumValue* value);

// The QUICK MENU never offers GLOBAL (Andrés, 2026-12-03): its SCOPE rows, and
// those of what it opens (PICTURE SETTINGS from PICTURE, PARAMETERS), offer CORE /
// FOLDER / GAME. Everywhere else every layer there is. One rule for every
// SCOPE row: is `layer` offered there?
bool settings_view_scope_offered(SettingLayer layer, bool quick_menu);

// The QUICK MENU opens: a SCOPE of GLOBAL becomes CORE (a game runs then). The
// same one SCOPE, no hidden one of its own; this CORE isn't a pick, so SETTINGS
// still opens on the user's (GLOBAL at first).
void settings_view_scope_quick_menu(const Settings* settings, SettingsScope* scope);

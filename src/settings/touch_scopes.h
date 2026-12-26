#pragma once

// Whose touch overlay it is (EDIT LAYOUT's SCOPE; Andrés, 2026-12-26): the user's
// (GLOBAL), a core's, a content folder's or a game's. Each keeps a whole layout:
// the pads' places, the squares', what was added. The most specific one there is
// plays; one without its own shows the one under it.
//
// All in touch_layouts.cfg: GLOBAL's sections with their plain names
// ("[remote_below]", as from before there were scopes), the others' after
// "@core:<core>/", "@folder:<folder>/" and "@game:<core>/<game>/". The opacities
// and SMOOTH are settings, in the settings' own layers. No GUI.
//
// The file also has the global elements (Andrés, 2026-12-26): buttons and menus
// saved to put a copy of them in any layout. They are in no scope.

#include <string>

#include "settings.h"
#include "settings_file.h"

constexpr const char* TOUCH_ELEMENTS_SECTION = "@elements";   // (the @: not GLOBAL's either, so no RESET drops it)

// What runs now ("" for none).
struct TouchScopes
{
    std::string core;
    std::string folder;
    std::string game;
};

// Whether there is such a layer now (no core runs: only GLOBAL).
bool touch_scope_exists(const TouchScopes* scopes, SettingLayer layer);

// What goes before the layer's section names: "" for GLOBAL.
std::string touch_scope_prefix(const TouchScopes* scopes, SettingLayer layer);

// Whether the layer has a layout of its own (GLOBAL always does).
bool touch_scope_has(const SettingsFile* store, const TouchScopes* scopes, SettingLayer layer);

// The most specific layer with its own, `upto` at most.
SettingLayer touch_scope_in_force(const SettingsFile* store, const TouchScopes* scopes, SettingLayer upto);

// The layer's own sections, by their plain names; back into the store (what
// the layer had goes); and away.
void touch_scope_read(const SettingsFile* store, const TouchScopes* scopes, SettingLayer layer, SettingsFile* layout);
void touch_scope_write(SettingsFile* store, const TouchScopes* scopes, SettingLayer layer, const SettingsFile* layout);
void touch_scope_drop(SettingsFile* store, const TouchScopes* scopes, SettingLayer layer);

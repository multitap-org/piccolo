#pragma once

// The QUICK MENU's own pieces, shared by quick_menu.cpp, quick_menu_remote.cpp
// and quick_menu_window.cpp (nobody else). What an item does lives here once,
// for the panel and the desktop window alike; each draws it its own way.

#include <string>

#include "quick_menu.h"
#include "settings_view.h"
#include "touch_ui.h"

// A tab: its name, its help, and whether it's there and usable.
struct QuickTabInfo
{
    Str  name;
    Str  help;
    bool shown;
    bool enabled;
};
QuickTabInfo quick_tab_info(QuickMenuPage page);
// What runs: "GAME - CORE".
void quick_running_text(const QuickMenuState* state, char* out, size_t out_size);
// SAVE STATES' picture: the aspect it's drawn at, and its size in `width` x `room_height`.
float quick_picture_aspect(const QuickMenu* menu);
void  quick_fit_picture(float width, float room_height, float aspect, float* out_width, float* out_height);
// PICTURE: a change goes to `scope` (the app's one SCOPE), through the settings' own edit.
void quick_edit_setting(SettingLayer scope, const char* key, const SettingRowAction* change, QuickMenuAction* action);
void quick_set_preset(SettingLayer scope, SettingRowEdit what, const char* path, QuickMenuAction* action);
void quick_reset_setting(SettingLayer scope, SettingRowEdit what, const char* key, QuickMenuAction* action);   // reset or reset_every_scope
void quick_picture_reset_all(const QuickMenuState* quick, QuickMenuAction* action);   // RESET held on the tab
const char* quick_enum_label(const Localization* strings, const SettingEnumValue* value);
std::string quick_preset_label(const std::string& path);   // its file name without folder and extension
const char* quick_scope_name(const Localization* strings, SettingLayer layer);
const char* quick_switch_value(const Localization* strings, bool enabled);   // ENABLED / DISABLED
const char* quick_preset_help(QuickMenu* menu, const Localization* strings);   // PRESET's, naming RESET's button
// SAVE STATES' keys: 1-9 pick a slot, S saves (held over a used one), L loads.
void quick_handle_keys(QuickMenu* menu, const QuickMenuState* state, uint64_t now_ms, QuickMenuAction* action);

// One item of the list (a whole row, or half of a pair).
bool quick_item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const char* id, float x, float y, float width,
                const SidePanelItem* entry);
// A text in as many lines as it needs. Returns the y under it.
float quick_text(const TouchUi* ui, const char* text, uint32_t color, float x, float width, float y);
// A text that lasts the frame (the help bar reads it after the rows): QUICK_MENU_TEXT_MAX.
char* quick_frame_text(QuickMenu* menu);
// A row with its value, on one line or two: pressed, its list comes. Returns the y under it.
float quick_choice_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker, uint32_t index,
                       const char* label, const char* value, const char* help, bool first, bool one_line, float x, float width,
                       float y);
// One value of the list up. True when it was chosen.
bool quick_choice_item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, uint32_t index, const char* label,
                       const char* help, bool current, float x, float width, float* y);
// The list's title.
float quick_picker_title(const TouchUi* ui, const char* title, float x, float width, float y);
// A row that opens a sublist (`index` tells two of the same apart). `entry`: its texts; the rest is set here.
bool quick_sub_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuSub sub, uint32_t index,
                   SidePanelItem* entry, bool first, float x, float width, float* y);
// Two labels share a row.
bool quick_pair_fits(const TouchUi* ui, const char* first, const char* second, float half);

// REMOTE PLAY (quick_menu_remote.cpp).
float quick_menu_draw_remote(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                             float width, float y, QuickMenuAction* action);

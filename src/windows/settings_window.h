#pragma once

// piccolo's settings window, in the retro style:
//
//   +- PICTURE -------------------------------------------+
//   | SCOPE [ THIS CORE (SNES9X)                       v ] |   only while a game runs
//   |   ASPECT RATIO  [ CORE PROVIDED            v ]      |
//   | # SCALING       [ INTEGER (OVER)           v ] [RESET]
//   |   ...                                               |
//   +-----------------------------------------------------+
//
// One page per entry of the SETTINGS menu; another entry changes the page.
// VIDEO's two (PICTURE, DISPLAY) are tabs of one window. On a phone, a
// console or a TV the pages are drawn in the one panel (settings_rail.h).
// IMAGE SETTINGS, opened from QUICK MENU > PICTURE, is a window of its own.
//
// The scope says which layer changes go to: GLOBAL, CORE, FOLDER or GAME
// (plan-settings: avoids "which layer did my change go to"). It is the app's
// one SCOPE (settings_view.h, SettingsScope), shared with every other
// settings view: CORE while a game runs unless another is picked, GLOBAL
// without one (Andrés, 2026-12-15).

#include <cstdint>
#include <string>
#include <vector>

#include "app_paths.h"
#include "image_window.h"
#include "localization.h"
#include "net_window.h"
#include "panel_levels.h"
#include "piccolo_settings.h"
#include "ui_size_labels.h"
#include "ui_themes.h"
#include "settings.h"

#include "retro_ui_font.h"

struct RetroUiHost;   // retro_ui_controls.h

enum class SettingsPage
{
    general,
    interface,
    picture,
    display,
    latency,
    sound,
    network,
};

// What the window keeps between frames (the drawing may change it).
struct SettingsWindow
{
    bool         open        = false;
    bool         image_open  = false;   // IMAGE SETTINGS
    bool         image_in_quick_menu = false;   // ... opened from QUICK MENU > PICTURE: part of it (no GLOBAL)
    AdjustPanel  image;                 // ... what it keeps
    SettingsPage page        = SettingsPage::general;
    bool         page_requested = false;   // `page` was asked for (a menu): its tab comes up
    bool         save_theme_open = false;      // the SAVE THEME popup (asks for the name)
    std::string  save_theme_target;            // the custom theme SAVE replaces; "" = NEW (asks for a name)
    char         save_theme_name[48] = {};
    UiThemePick  theme;                        // THEME and CUSTOM THEME: what was picked last
};

// What piccolo says about itself this frame, as text for the pages (app_settings.cpp
// builds it: the window, the GPU, the audio, AUTO's verdicts).
struct SettingsWindowNotes
{
    const char*        window_size = "";   // what the window mode gives, for DISPLAY
    const char*        present_wait = "";  // how WAIT FOR PRESENT works on this GPU, for LATENCY
    int32_t            frame_delay_auto_ms = -1;   // the delay AUTO uses now, shown in FRAME DELAY (-1: none, the stored one)
    const char*        run_ahead = "";     // what the running core does with RUN-AHEAD, for LATENCY
    bool               frame_delay_can_search = false;   // a game runs where AUTO can search (OPTIMIZE not greyed out)
    const char* const* audio_devices = nullptr;   // playback devices connected now, for the Sound tab
    uint32_t           audio_device_count = 0;
    const char*        audio_latency = "";  // the latency in use, for the Sound tab
    const char*        game_mode = "";      // GameMode's state, for the General tab
    const char*        rewind_note = "";    // the running game's rewind: the mode now, or measuring ("" = no game)
    const char*        rewind_memory = "";  // MEMORY's AUTO: how much it is ("" = MEMORY isn't AUTO)
    bool               rewind_can_measure = false;   // AUTO measures the running game (MEASURE AGAIN shows)
};

constexpr uint32_t SETTINGS_FOLDER_COUNT = 5;   // CORES, SYSTEM, SAVES, STATES, SCREENSHOTS

// What the window shows from the rest of piccolo, read only.
struct SettingsWindowState
{
    const Settings*     settings = nullptr;   // the rows read it (settings_ui)
    const Localization* strings = nullptr;    // UI text (piccolo_text.h)
    const char*         core_name = "";       // "" = no core running
    const char*         game_name = "";       // "" = no game (or running without content)
    // The app's one SCOPE (settings_view.h, SettingsScope): the rows edit
    // there, the SCOPE row (and IMAGE SETTINGS') picks it.
    SettingLayer*       scope = nullptr;
    SettingsWindowNotes notes;
    // FOLDERS: the default folders, shown in empty fields (in the order above).
    const char*         folder_hints[SETTINGS_FOLDER_COUNT] = {};
    // The game folders (in FOLDERS): the ones set, like piccolo_settings_game_folders (a file
    // edited by hand may have gaps). game_folder_slots[i] is the slot row i
    // came from (what REMOVE and CHOOSE FOLDER take); game_folder_free is the
    // first empty slot, where "+" adds.
    const char*         game_folders[PICCOLO_GAME_FOLDER_MAX] = {};
    uint32_t            game_folder_slots[PICCOLO_GAME_FOLDER_MAX] = {};
    uint32_t            game_folder_count = 0;
    uint32_t            game_folder_free = 0;
    bool                game_mode_supported = false;   // Linux only: GAME MODE shows
    // At the scope being edited:
    bool                window_fixed = false;      // WINDOW MODE is FIXED (ASPECT and HEIGHT, else SCALE)
    uint32_t            latency_preset = 0;        // the PRESET the latency values match (or CUSTOM)
    bool                frame_delay_usable = false;   // WAIT FOR PRESENT is on
    bool                frame_delay_auto = false;     // FRAME DELAY AUTO is on
    const std::vector<PiccoloThemeFile>* themes = nullptr;   // themes/*.cfg, for THEME
    ImageWindowState    image;                   // IMAGE SETTINGS (and the crop shown under its button)
    const NetWindowState* network = nullptr;     // the NETWORK page; nullptr: no page
    const UiSizeLabels*   ui_size = nullptr;     // UI SIZE's choices by the scale each gives now
    const SizeStepLabels* size_steps = nullptr;  // HUD SIZE's
    const SizeStepLabels* help_steps = nullptr;  // UI HELP SIZE's (its default as drawn)
    bool                  screen_rows = true;    // DISPLAY's full screen rows and WINDOW (display_screen_rows)
    PanelStrip            strip;                 // a phone's one panel: its strip (the level under it, the foot)
};

// What the user did this frame. app_settings.cpp acts on the requests itself
// (CHOOSE FOLDER, OPTIMIZE, MEASURE AGAIN, SAVE THEME); settings_window_apply
// does the rest, net_window_apply the NETWORK page's.
struct SettingsWindowAction
{
    SettingsUiEdit setting;                    // a settings row changed
    bool           remove_game_folder = false; // GAME FOLDERS' "-" on row `game_folder`
    uint32_t       game_folder = 0;
    bool           set_latency_preset = false; // PRESET picked: its values at `latency_scope`
    uint32_t       latency_preset = 0;
    SettingLayer   latency_scope = SettingLayer::global;
    bool           set_palette = false;        // THEME or CUSTOM THEME picked: every interface color
    RetroUiPalette palette = {};
    std::string    theme_id;                   // ... and the theme piccolo.cfg names (ui_theme)
    const char*    choose_folder = nullptr;    // a folder field or "+": that setting (CHOOSE FOLDER)
    bool           search_frame_delay = false; // OPTIMIZE
    bool           rewind_measure_again = false;   // MEASURE AGAIN
    bool           save_theme = false;         // SAVE (SAVE THEME) with `save_theme_name`
    std::string    save_theme_name;
    ImageWindowAction image;                   // IMAGE SETTINGS
    NetWindowAction   network;                 // the NETWORK page
    PanelLevel        foot = PanelLevel::none; // a phone's one panel: a tab of the strip's foot (panel_levels.h)
    int32_t           level_tab = -1;          // ... a tab of the level under it: that level, on this page (PanelStripTab::page)
    bool              close_all = false;       // ... its ×: back to the game (or HOME)
};

void settings_window_open(SettingsWindow* window, SettingsPage page);
// A page's name (its window's title on the desktop, the PAGE combo's on a
// page): settings_rail.cpp, with the PAGE combo.
Str settings_page_title(SettingsPage page);

// Before the state: IMAGE SETTINGS closed forgets what it kept.
void settings_window_update(SettingsWindow* window);

// Fills *state. `scope`: the app's one SCOPE. `network` nullptr: no
// NETWORK page.
void settings_window_state(SettingsWindowState* state, SettingLayer* scope, const Settings* settings,
                           const Localization* strings, const AppPaths* paths, const char* core_name,
                           const char* game_name, const SettingsWindowNotes* notes,
                           const std::vector<PiccoloThemeFile>* themes,
                           const NetWindowState* network);

// Draws the window (and IMAGE SETTINGS) while open; `network_window` is the
// NETWORK page's own state. The caller saves when both have closed (Esc may
// close them too, outside this function). `host`: on a phone, a console or a
// TV, the one panel's place for the page (its strip, header and help bar are the
// panel's); nullptr or off: a window of its own.
void settings_window_draw(SettingsWindow* window, NetWindow* network_window, const SettingsWindowState* state,
                          RetroUiFont* pixel_font, int32_t scale, RetroUiHost* host, SettingsWindowAction* action);

// The rows' edits (IMAGE SETTINGS' too), GAME FOLDERS' "-", PRESET and THEME.
// True when a setting changed.
bool settings_window_apply(const SettingsWindowAction* action, Settings* settings);

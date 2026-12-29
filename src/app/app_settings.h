#pragma once

// The glue of SETTINGS, CORE OPTIONS and CORE MANAGER: what the windows show,
// from the App, and what their choices change.
// (app_settings.cpp; each function's comment is at its definition.)

#include <string>
#include <vector>

#include "core_options_ui.h"
#include "core_update_all.h"
#include "core_updater.h"
#include "cores_window.h"
#include "file_picker.h"
#include "libretro.h"
#include "devices_window.h"
#include "net_window.h"
#include "settings_window.h"
#include "ui.h"

struct App;
struct AppUiFrame;

// SETTINGS, CORE OPTIONS and CORE MANAGER: what app_settings.cpp keeps between frames (app->settings_state).
struct AppSettingsState
{
    SettingsWindow settings_window = {};
    SettingsScope  scope;   // the one SCOPE every settings view edits (settings_view.h)
    const char*    choose_folder_key = nullptr;   // the folder setting CHOOSE FOLDER sets
    bool           settings_window_was_open = false;
    FilePicker  picker  = {};
    // The core options UI's state, shared by the quick menu (live options)
    // and the CORE OPTIONS MANAGER window (CONFIG menu).
    CoreOptionsUi      core_options_ui;
    bool               core_options_manager = false;   // the window is open
    bool               core_options_manager_was_open = false;
    // TOOLS > CORE MANAGER: the core downloader (core_updater.h) and its window. Set
    // up when the window opens (the server and cores folder may have changed).
    CoreUpdater        core_updater;
    CoresWindow        cores_window;
    CoreUpdateAll      update_all;         // UPDATE ALL (stepped in app_ui.cpp while the window is open)
    char        rewind_note[96] = {};  // SETTINGS > GENERAL: what the rewind does now
    char        rewind_memory[16] = {};   // ... what MEMORY's AUTO is
    NetWindow      net_window;         // SETTINGS > NETWORK between frames
    DevicesWindow  devices_window;     // TOOLS > DEVICES
    // Playback devices connected now, for the Sound tab: listed at start and
    // again when one comes or goes (not every frame).
    std::vector<std::string> audio_devices;
    std::vector<const char*> audio_device_pointers;
};

// Choosing a folder
void choose_folder_done(App* app, const FilePickerChoice* picked);

// SETTINGS
void refresh_audio_devices(App* app);
void settings_rewind_notes(App* app);
void settings_audio_latency_note(const App* app, char* text, size_t size);
void settings_run_ahead_note(const App* app, char* text, size_t size);
void settings_save_theme(App* app, const char* name);
void settings_view(App* app, UiView* view, const AppUiFrame* frame);
void settings_apply(App* app, const AppUiFrame* frame, SettingsWindowAction* action);
void session_update_settings(App* app);
// Who plays here, for the others: NICKNAME, else DEVICE NAME.
const char* app_user_name(const App* app);
void app_next_theme(App* app);   // the NEXT THEME hotkey

// CORE OPTIONS and CORE MANAGER
void core_options_state(App* app, CoreOptionsUiState* state);
void core_updater_prepare(App* app);
void open_cores_window(App* app);

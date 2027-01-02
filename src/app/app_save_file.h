#pragma once

// SAVE FILE in the app (save_files.h, save_file_window.h; Andrés, 2027-01-02):
//
//   - GAME > SAVE FILE: the running game's four saves. PLAY and NEW start it
//     again with that one: a core reads its save only as it loads. COPY
//     brings another save of the game into an empty one.
//   - LINK CABLE > LOAD A DIFFERENT GAME: the same sheet, for the save that
//     console starts with.
//   - A game about to start with a newer save elsewhere (another core's): the
//     question, before its core loads.
//   - Each start's save, and a link console's.
// (app_save_file.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>
#include <vector>

#include "bottom_sheet.h"
#include "file_picker.h"
#include "save_files.h"

struct App;
struct UiActions;
struct UiView;

enum class SaveFilePage
{
    saves,     // the four
    copy,      // COPY: where from
    newer,     // the question: the one here, the newer one
    replace,   // ... and with the four used, which one it goes over
};

struct AppSaveFile
{
    bool         open = false;        // UiLayer::save_file
    bool         asking = false;      // UiLayer::newer_save
    bool         confirmed = false;   // the next start asks nothing (answered)
    bool         opening = false;     // its cards are others: until the picked one has the focus
    SaveFilePage page = SaveFilePage::saves;
    uint32_t     console = 0;         // the link console it chooses for (0: the running game)
    std::string  console_game;        // ... and the game that one starts
    SaveGame     game;
    // Read when it opens and after a copy, never while drawing.
    SaveFile     files[SAVE_FILES_COUNT];
    uint32_t     users[SAVE_FILES_COUNT] = {};   // the console playing with each (0: none)
    std::vector<SaveSource> sources;
    uint32_t     picked = 0;          // the card outlined
    uint32_t     into = 1;            // the save COPY fills
    // The question.
    FilePickerChoice pending = {};    // the start that waits
    SaveSource   newer;
    uint32_t     last = 1;            // the save it would start with
    uint32_t     place = 0;           // the one the newer goes to (0: the four are used)
    bool         updates = false;     // ... which is the same save, further back
    BottomSheet  sheet;
};

bool app_save_file_open(App* app);
bool app_save_file_open_console(App* app, uint32_t console, const char* content_path);
void app_save_file_close(App* app);
bool app_save_file_has_page(const App* app);
void app_save_file_page_up(App* app);

bool app_save_file_ask(App* app, const FilePickerChoice* choice);
void app_save_file_stop_asking(App* app);
bool app_start_asks(const App* app);
void app_save_file_before_start(App* app, const FilePickerChoice* choice);
bool app_save_file_started(App* app, const FilePickerChoice* choice);
void app_save_file_from_device(App* app, const FilePickerChoice* choice, const char* device_name);
std::string app_save_file_path(const App* app, const FilePickerChoice* choice);
void app_save_file_console_starts(App* app, const char* content_path, uint32_t number, uint32_t console);

void app_save_file_view(App* app, UiView* view);
void app_save_file_apply(App* app, const UiActions* actions);

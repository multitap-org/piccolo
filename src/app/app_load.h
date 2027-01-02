#pragma once

// FILE MANAGER's LOAD (Andrés, 2027-01-01): the file picked starts, from this
// device's folders or from the other device's (then through the cache,
// app_devices.h). The core is the one that can load it, or is asked
// (load_core_window.h). (app_load.cpp.)

#include <cstdint>
#include <string>
#include <vector>

#include "load_core_window.h"
#include "load_page.h"

struct App;

struct AppLoad
{
    bool                 core_open = false;   // the CORE window
    std::string          content;             // what it starts
    std::vector<LoadGameCore> cores;
    int32_t              selected = 0;
    LoadPage             page;                // CORE and the copy on a phone, a console or a TV
};

bool app_load_possible(const App* app);
void app_load_pressed(App* app);
void app_load_content(App* app, const char* content_path, const char* archive_file);
void app_load_core_state(const App* app, LoadCoreWindowState* state);
void app_load_core_apply(App* app, const LoadCoreWindowAction* action);

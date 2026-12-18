#pragma once

// SETTINGS in the browser's page (web_shell.h), from the App. Nothing on the
// other platforms.

#include <cstdint>

#include "web_shell.h"

struct App;

struct AppWeb
{
    WebShell shell;
    uint64_t save_ms = 0;   // when the page's changes are saved (0: nothing to save)
};

void app_web_start(App* app);
void app_web_update(App* app);   // every frame, after the SCOPE was picked again

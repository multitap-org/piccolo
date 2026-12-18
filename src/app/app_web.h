#pragma once

// SETTINGS and the QUICK MENU in the browser's page (web_shell.h,
// web_quick.h), from the App. Nothing on the
// other platforms.

#include <cstdint>

#include "net_access.h"
#include "web_shell.h"

struct App;

struct AppWeb
{
    WebShell shell;
    NetBeaconStatus beacon = NetBeaconStatus::off;   // NETWORK's STATUS, as last looked at
    WebQuickAction quick;   // what the page's QUICK MENU asked this frame (app_web_press)
    uint64_t save_ms = 0;   // when the page's changes are saved (0: nothing to save)
};

void app_web_start(App* app);
void app_web_update(App* app);   // every frame, after the SCOPE was picked again
void app_web_press(App* app, QuickMenuAction* action);   // with what the windows did, before the QUICK MENU's apply

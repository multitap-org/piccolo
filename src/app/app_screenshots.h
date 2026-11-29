#pragma once

// (app_screenshots.cpp; each function's comment is at its definition.)

#include "app_types.h"

struct App;

// Screenshots: what app_screenshots.cpp keeps between frames (app->screenshots).
struct AppScreenshots
{
    ScreenshotWriter screenshot_writer = {};   // PNGs on their own thread (started by the first screenshot)
    bool        screenshot_gpu_pending = false;   // a GPU capture asked for, not back yet
    std::string screenshot_gpu_path;              // where it goes
    ScreenEffects screen_effects;      // SNAP, SHUTTER on the game picture (screen_effects.h)
};

void take_screenshot(App* app);
void collect_screenshots(App* app);

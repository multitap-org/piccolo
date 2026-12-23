#pragma once

// Screenshots: RAW, GPU or BOTH, as PNGs, and their SNAP / SHUTTER.
// (app_screenshots.cpp; each function's comment is at its definition.)

#include <string>

#include "libretro.h"
#include "screen_effects.h"
#include "screenshot_writer.h"

struct App;

// Screenshots: what app_screenshots.cpp keeps between frames (app->screenshots).
struct AppScreenshots
{
    ScreenshotWriter writer = {};   // PNGs on their own thread (started by the first screenshot)
    bool        gpu_pending = false;   // a GPU capture asked for, not back yet
    std::string gpu_path;              // where it goes
    ScreenEffects screen_effects;      // SNAP, SHUTTER on the game picture (screen_effects.h)
};

void take_screenshot(App* app);
void collect_screenshots(App* app);

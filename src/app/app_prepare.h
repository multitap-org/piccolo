#pragma once

// A start's slow first steps: the files piccolo ships copied out (on Android
// the APK's assets, only when the APK changed: app_assets.h) and the bundled
// cores installed (bundled_files.h). They run on a thread of their own while
// the window keeps presenting frames; when they take longer than a moment
// (a first start after an install or update), PREPARING FILES shows
// (loading_screen.h). Each step's time goes to the log ("Start: ..."), so a
// cold start can be measured from logcat.
// (app_prepare.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "app.h"

std::string app_prepare_files(App* app, const char* cores_directory, const char* const* folders, uint32_t count);
void app_start_log(const char* step, uint64_t began_ns);

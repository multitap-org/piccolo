#pragma once

// The VHS look on piccolo's game picture (Andrés, 2026-12-18; piccolo-agents
// docs/mockups/vhs-tracking): REWIND while the REWIND hotkey goes back, FAST
// FORWARD while the game runs ahead, and MENU > DEBUG's previews of all of
// them. A link console's CONNECTING and SIGNAL BACK are app_second.h's; both
// are drawn the same way: the picture's part under the shader preset
// (vhs_params.h), the words over everything (vhs_osd.h).

#include <cstdint>

#include "vhs_effect.h"
#include "vhs_osd.h"

struct App;
struct UiView;

struct AppVhs
{
    VhsEffect   effect = {};
    VhsParams   params = {};          // this frame's (at rest: none)
    VhsOsdFacts facts = {};           // kept while it goes out
    uint64_t    frames_from = 0;      // the core's frames when FAST FORWARD came in
    // MENU > DEBUG's preview, with made-up facts.
    VhsMode     test = VhsMode::none;
    uint64_t    test_start_ms = 0;
};

// Once a frame while a game's picture shows, before the picture and its
// views are prepared: what plays now (nothing with EFFECTS off).
void app_vhs_update(App* app, uint64_t now_ms);

// After them: the words, on the picture (or on the main view).
void app_vhs_fill_words(App* app, UiView* view);

// The same words for another picture's effect (a link console's).
void app_vhs_words(const App* app, const VhsEffect* effect, const VhsOsdFacts* facts, VhsOsd* osd);

// MENU > DEBUG: `mode` now.
void app_vhs_test(App* app, VhsMode mode, uint64_t now_ms);

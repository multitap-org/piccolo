#pragma once

// The VHS look on piccolo's game picture (Andrés, 2026-12-18; piccolo-agents
// docs/mockups/vhs-tracking): REWIND while the REWIND hotkey goes back and FAST
// FORWARD while the game runs ahead. A link console's P2 CONNECTED and P2 DISCONNECTED are app_second.h's; both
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
    uint64_t    noise_ms = 0;         // since when it shows white noise (every console on a device; 0: it doesn't)
};

// Once a frame while a game's picture shows, before the picture and its
// views are prepared: what plays now (nothing with EFFECTS off).
void app_vhs_update(App* app, uint64_t now_ms);

// White noise that hides the picture, for whoever plays it on a device away,
// EFFECTS off or not: at full strength for a while, then a black cover goes
// over it little by little so it isn't tiring (Andrés, 2026-12-25). The cover's
// opacity (0..255) `since_ms` later, up to `most`.
void app_vhs_white_noise(uint64_t now_ms, VhsParams* params);
uint32_t app_vhs_noise_cover(uint64_t since_ms, uint64_t now_ms, uint32_t most);

// After them: the words, once over the whole picture (every view of it).
void app_vhs_fill_words(App* app, UiView* view);

// The same words for another picture's effect (a link console's).
void app_vhs_words(const App* app, const VhsEffect* effect, const VhsOsdFacts* facts, uint32_t player, VhsOsd* osd);

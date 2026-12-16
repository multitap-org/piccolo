#pragma once

// piccolo's screen effects (Andrés, 2026-11-22): what plays on the game
// picture, and when. frontends-common's screen effect pass draws them; this
// only turns time into its knobs (screen_effect_params.h), once a frame.
//
//   SNAP     PLAY FROM HERE (the DVR resumes the game): the picture starts
//            grey, 5% zoomed in, with a faint white flash, and settles back
//            in 400 ms. Started when AppGame::played_from_ms changes.
//   SHUTTER  a screenshot: black closes from the top and the bottom in
//            70 ms and opens in 180 ms.
//
//   CONNECTING  a link console starts playing on a device away (Andrés,
//            2026-12-08): white noise over it (the game still shows) and a
//            VHS tracking bar that fills up, CONNECTING on it, then goes; the
//            console leaves the screen after it. 2.4 s.
//   TUNING   a link console comes back from a device away: it rolls like an
//            analog TV finding the signal, then settles. 1.8 s.
//
// SETTINGS > INTERFACE > EFFECTS turns them all off, or each one (CONNECTING
// and TUNING only with all of them: they have no switch of their own). Pure CPU, no clock of
// its own: the caller passes the time (tests/screen_effects_test.cpp).

#include <cstdint>

#include "screen_effect_params.h"

constexpr uint64_t SCREEN_EFFECTS_SNAP_MS = 400;
constexpr uint64_t SCREEN_EFFECTS_SNAP_FLASH_MS = 150;
constexpr uint64_t SCREEN_EFFECTS_SHUTTER_CLOSE_MS = 70;
constexpr uint64_t SCREEN_EFFECTS_SHUTTER_OPEN_MS = 180;
constexpr uint64_t SCREEN_EFFECTS_CONNECTING_MS = 2400;
constexpr uint64_t SCREEN_EFFECTS_TUNING_MS = 1800;

// A signal effect's caption (CONNECTING on the tracking bar): where its
// middle goes, 0..1 of the picture's height from the top, and its opacity.
struct ScreenEffectsCaption
{
    float y     = 0.5f;
    float alpha = 0.0f;
};

struct ScreenEffects
{
    uint64_t played_from_seen = 0;   // the DVR's last PLAY FROM HERE already handled
    bool     snap             = false;
    uint64_t snap_start_ms    = 0;
    bool     shutter          = false;
    uint64_t shutter_start_ms = 0;
    // Each effect's own switch (SETTINGS > INTERFACE > EFFECTS): off, it
    // doesn't start. The caller sets them before each update.
    bool     snap_on          = true;
    bool     shutter_on       = true;
    // The debug window's CONNECTING / TUNING on the whole picture, and its
    // caption this frame (screen_effects_update sets it: 0 = none).
    bool     connecting       = false;
    uint64_t connecting_start_ms = 0;
    bool     tuning           = false;
    uint64_t tuning_start_ms  = 0;
    ScreenEffectsCaption caption = {};
};

// Starts SHUTTER (a screenshot was taken).
void screen_effects_shutter(ScreenEffects* effects, uint64_t now_ms);

// The debug window's tests: SNAP / SHUTTER now, whatever each one's switch.
void screen_effects_test_snap(ScreenEffects* effects, uint64_t now_ms);
void screen_effects_test_shutter(ScreenEffects* effects, uint64_t now_ms);
void screen_effects_test_connecting(ScreenEffects* effects, uint64_t now_ms);
void screen_effects_test_tuning(ScreenEffects* effects, uint64_t now_ms);

// This frame's knobs. `played_from_ms` = AppGame::played_from_ms (a new
// value starts SNAP); `enabled` = the EFFECTS setting (off: everything at
// rest, and nothing starts).
void screen_effects_update(ScreenEffects* effects, uint64_t played_from_ms, uint64_t now_ms, bool enabled,
                           ScreenEffectParams* params);

// The curves, `ms` after each effect started (merged into `params`: the
// stronger value of each knob wins). False once the effect has finished.
bool screen_effects_snap_at(uint64_t ms, ScreenEffectParams* params);
bool screen_effects_shutter_at(uint64_t ms, ScreenEffectParams* params);
bool screen_effects_connecting_at(uint64_t ms, ScreenEffectParams* params, ScreenEffectsCaption* caption);
bool screen_effects_tuning_at(uint64_t ms, ScreenEffectParams* params);

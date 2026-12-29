#pragma once

// Plays what the fingers hold of the overlay's loose buttons and menus
// (retroui's pad_extras.h): combos, macros and turbos on port 1's RetroPad,
// hotkeys, keys and mouse buttons. No GUI.
//
// A loose button plays while it's held. A menu's entry plays once when it's
// picked: a short press, a macro to its end. What only acts while held (FAST
// FORWARD, REWIND, SLOW MOTION, a turbo) goes on until the entry is picked
// again or, for a hotkey, its own key is pressed (Andrés, 2026-12-26: Space
// didn't stop the menu's FAST FORWARD); that press does nothing else. Picked
// while a double tap left it on (hold_latch.h), FAST FORWARD is one press,
// which turns it off.

#include <cstdint>
#include <vector>

#include "input_bindings.h"
#include "pad_extras.h"

constexpr uint32_t OVERLAY_TAP_FRAMES = 4;    // a picked entry's press
constexpr uint32_t OVERLAY_KEYS_MAX = 16;

struct OverlaySlot
{
    bool     down = false;       // last frame
    bool     on = false;         // picked and going on (FAST FORWARD)
    InputAction hotkey = InputAction::count;   // its hotkey, when it plays one
    uint32_t tap_left = 0;
    uint32_t held_frames = 0;    // a turbo's phase
    bool     playing = false;    // a macro
    uint32_t frame = 0;
};

struct OverlayRun
{
    std::vector<OverlaySlot> slots;       // per extra: itself, then its entries
    std::vector<uint32_t>    first;       // each extra's first slot
    uint16_t           buttons = 0;       // the RetroPad's, this frame
    uint16_t           mouse_buttons = 0; // bit = InputFrameMouse
    float              mouse_dx = 0.0f;   // not handed yet (the areas move by parts of a pixel)
    float              mouse_dy = 0.0f;
    uint32_t           mouse_tap_left = 0;
    bool               hotkey_held[INPUT_ACTION_COUNT] = {};
    bool               hotkey_pressed[INPUT_ACTION_COUNT] = {};
    bool               key_stopped[INPUT_ACTION_COUNT] = {};   // its key stopped a menu's; nothing more until it's let go
    const std::string* keys[OVERLAY_KEYS_MAX] = {};   // held now, by name (into the set)
    uint32_t           key_count = 0;
    bool               forward_on = false;   // from the app, before each update: a double tap left FAST FORWARD on
};

// Everything let go (a menu opened, the game closed, the set changed).
void overlay_run_clear(OverlayRun* run);

// One frame, after pad_extras_play.
void overlay_run_update(OverlayRun* run, const PadExtras* extras, const PadExtrasPlay* play, const InputSystem* input);

// Whether `entry` of the menu `extra` goes on since it was picked.
bool overlay_run_goes_on(const OverlayRun* run, size_t extra, size_t entry);

// The hotkeys and the mouse into the router's frame (port 1's).
void overlay_run_merge(OverlayRun* run, InputFrame* frame);

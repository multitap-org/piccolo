#pragma once

// A hotkey that acts while it is held and stays on after a double tap, until
// it is pressed again (FAST FORWARD; Andrés, 2026-12-28: "double tap hace
// FF"). The press that turns it off does nothing else. No GUI.

#include <cstdint>

constexpr uint64_t HOLD_LATCH_TAP_MS = 300;   // from one press to the next, at most

struct HoldLatch
{
    bool     on = false;         // a double tap left it on
    bool     down = false;       // held last frame
    bool     stopping = false;   // the press that turned it off is still held
    uint64_t press_ms = 0;       // the last press that may be a double tap's first (0: none)
};

// One frame: whether it acts now. `takes_press`: a press counts for the taps
// (no menu is up; what is on stays on under one).
bool hold_latch_update(HoldLatch* latch, bool held, bool takes_press, uint64_t now_ms);

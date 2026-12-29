#pragma once

// The state icons, a HUD widget (Andrés, 2026-11-21; piccolo-agents
// design-notes "Widgets: the API in code", mockup
// docs/mockups/widgets/icons-1-states.png): small square chips in the top
// right corner, one per state, right to left:
//
//   [||]   PAUSED (any cause)
//   [<<]   REWINDING (the REWIND hotkey held; in the DVR its strip says it)
//   [(/)]  the NO sign and the seconds left: no input is taken (MEASURE AGAIN);
//          alone, for a moment: what was asked for is off while consoles are
//          linked (REWIND, FAST FORWARD, a state...; Andrés, 2026-12-29)
//   [ >]   PLAY: the game plays on after the DVR's FORK FROM HERE (2.5 s),
//          or after the player's pause is lifted (1 s; testing round 3)
//   [>>]   FAST FORWARD
//   [pad START o]  TEST: trying a remap; its key held goes back to the remapper
//
// REC comes later, with gameplay recording (Andrés: not the rewind history,
// which records whenever REWIND is on).

#include <cstdint>

struct HudStack;
struct Localization;

constexpr uint64_t STATE_WIDGET_PLAY_MS = 2500;     // PLAY shows this long after FORK FROM HERE...
constexpr uint64_t STATE_WIDGET_RESUMED_MS = 1000;  // ...and this long after the player lifts a pause
constexpr uint64_t STATE_WIDGET_REFUSED_MS = 1500;  // the NO sign, after the last refusal (a held key keeps it up)

enum class StateIcon
{
    pause,
    rewind,
    play,
    fast_forward,
    no_input,
    test,          // a pad and its key held: trying a remap (the remapper's TEST)
    count,
};

constexpr uint32_t STATE_ICON_COUNT = static_cast<uint32_t>(StateIcon::count);

// What is true this frame (app_picture.cpp fills it).
struct StateFacts
{
    bool     paused = false;
    bool     rewinding = false;        // the REWIND hotkey rewinds
    uint64_t no_input_ms = 0;          // no input is taken for this long still (MEASURE AGAIN; 0 = it is)
    bool     fast_forwarding = false;
    bool     slow_motion = false;
    uint64_t played_from_ms = 0;       // the DVR's last FORK FROM HERE (0 = none)
    uint64_t resumed_ms = 0;           // the player's pause last lifted (0 = never)
    uint64_t refused_ms = 0;           // the link last refused something (0 = never)
    const char* test_key = nullptr;    // the remapper's TEST: the key held to go back (nullptr = not testing)
};

// MEASURE AGAIN's card, `left_ms` of `all_ms` still to go (0: no card).
void state_widget_add_measure_card(const Localization* strings, uint64_t left_ms, uint64_t all_ms, HudStack* stack);

// Its icons, into the frame's HUD stack.
void state_widget_add_hud(const StateFacts* facts, HudStack* stack, uint64_t now_ms);

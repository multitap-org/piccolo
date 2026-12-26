#pragma once

// A link cable's console played on a device away (Andrés, 2026-12-16): it
// leaves piccolo's screen, and comes back when the device leaves. Going, it
// first plays P2 CONNECTED and leaves when that ends (Andrés, 2026-12-08; its
// words, 2026-12-25: they were CONNECTING and SIGNAL BACK);
// coming back, it's there at once and plays P2 DISCONNECTED. With EFFECTS off it
// goes and comes at once. A pulse plays either one on a console that stays.
// No SDL, no GUI (tests/link_away_test.cpp).

#include <cstdint>

// The animation a console plays while it goes to a device away or comes
// back (the VHS look, vhs_effect.h).
enum class LinkConsoleSignal
{
    none,
    connecting,   // going: P2 CONNECTED: it leaves piccolo's screen when this ends
    back,         // P2 DISCONNECTED: the device left, or it's on piccolo's screen again
};

// One console's.
struct LinkAway
{
    bool     wanted = false;   // what the network asks
    bool     away = false;     // it follows `wanted`, once P2 CONNECTED has played
    LinkConsoleSignal signal = LinkConsoleSignal::none;
    uint64_t signal_start_ms = 0;
    bool     pulse = false;    // the signal is a pulse's: no move behind it
};

// What a console did this loop.
enum class LinkAwayMove
{
    none,
    gone,   // off piccolo's screen
    back,   // on it again
};

// Every loop: follows `wanted`, and ends an animation past its time.
LinkAwayMove link_away_update(LinkAway* state, bool effects, uint64_t now_ms);
// A device joined or left a console that stays on piccolo's screen: `signal`
// plays all the same. Not on one going or gone: it plays its own.
void link_away_pulse(LinkAway* state, LinkConsoleSignal signal, uint64_t now_ms);

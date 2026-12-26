// A link cable's console played on a device away (link_away.h).

#include "link_away.h"

#include "vhs_effect.h"   // VHS_CONNECTING_MS

static void set_signal(LinkAway* state, LinkConsoleSignal signal, uint64_t now_ms)
{
    state->signal = signal;
    state->signal_start_ms = now_ms;
    state->pulse = false;
}

LinkAwayMove link_away_update(LinkAway* state, bool effects, uint64_t now_ms)
{
    uint64_t ms = now_ms - state->signal_start_ms;
    if (state->wanted && !state->away)
    {
        bool connecting = state->signal == LinkConsoleSignal::connecting && !state->pulse;
        if (effects && !connecting)
        {
            set_signal(state, LinkConsoleSignal::connecting, now_ms);
            return LinkAwayMove::none;
        }
        if (effects && ms < VHS_CONNECTING_MS)
        {
            return LinkAwayMove::none;
        }
        state->away = true;
        state->signal = LinkConsoleSignal::none;
        return LinkAwayMove::gone;
    }
    if (!state->wanted && state->away)
    {
        state->away = false;
        set_signal(state, effects ? LinkConsoleSignal::back : LinkConsoleSignal::none, now_ms);
        return LinkAwayMove::back;
    }
    // Staying where it is: a P2 CONNECTED called off ends, and each ends in its time.
    bool called_off = state->signal == LinkConsoleSignal::connecting && !state->pulse;
    bool over = state->signal != LinkConsoleSignal::none && ms >= VHS_CONNECTING_MS;   // (both last the same)
    if (called_off || over)
    {
        state->signal = LinkConsoleSignal::none;
        state->pulse = false;
    }
    return LinkAwayMove::none;
}

void link_away_pulse(LinkAway* state, LinkConsoleSignal signal, uint64_t now_ms)
{
    if (state->away || state->wanted)
    {
        return;
    }
    set_signal(state, signal, now_ms);
    state->pulse = true;
}

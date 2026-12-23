// Checks a link console going to a device away and coming back (link_away.h):
// after CONNECTING, at once with EFFECTS off, called off, and a pulse on a
// console that stays.

#include "link_away.h"
#include "test_check.h"
#include "vhs_effect.h"

constexpr uint64_t START = 1000;
constexpr uint64_t END = START + VHS_CONNECTING_MS;

int main()
{
    // Going plays CONNECTING, then it leaves; coming back is at once, with SIGNAL BACK.
    LinkAway one = {};
    check(link_away_update(&one, true, START) == LinkAwayMove::none, "nothing asked: nothing");
    one.wanted = true;
    check(link_away_update(&one, true, START) == LinkAwayMove::none && !one.away && one.signal == LinkConsoleSignal::connecting,
          "asked: CONNECTING first");
    check(link_away_update(&one, true, END - 1) == LinkAwayMove::none && !one.away, "still on screen until it ends");
    check(link_away_update(&one, true, END) == LinkAwayMove::gone && one.away && one.signal == LinkConsoleSignal::none, "then it's gone");
    check(link_away_update(&one, true, END + 9000) == LinkAwayMove::none && one.away, "and stays gone");
    one.wanted = false;
    check(link_away_update(&one, true, START) == LinkAwayMove::back && !one.away && one.signal == LinkConsoleSignal::back,
          "back at once, with SIGNAL BACK");
    check(link_away_update(&one, true, END - 1) == LinkAwayMove::none && one.signal == LinkConsoleSignal::back, "it plays its time");
    link_away_update(&one, true, END);
    check(one.signal == LinkConsoleSignal::none, "and ends");

    // EFFECTS off: both at once, nothing played.
    LinkAway plain = {};
    plain.wanted = true;
    check(link_away_update(&plain, false, START) == LinkAwayMove::gone && plain.signal == LinkConsoleSignal::none, "no effects: gone at once");
    plain.wanted = false;
    check(link_away_update(&plain, false, START) == LinkAwayMove::back && plain.signal == LinkConsoleSignal::none, "no effects: back at once");

    // Called off while it plays: it ends there and never leaves.
    LinkAway off = {};
    off.wanted = true;
    link_away_update(&off, true, START);
    off.wanted = false;
    check(link_away_update(&off, true, START + 100) == LinkAwayMove::none && !off.away && off.signal == LinkConsoleSignal::none,
          "called off: CONNECTING ends");

    // A pulse on one that stays: it plays its time, with no move behind it.
    LinkAway stays = {};
    link_away_pulse(&stays, LinkConsoleSignal::connecting, START);
    check(link_away_update(&stays, true, END - 1) == LinkAwayMove::none && stays.signal == LinkConsoleSignal::connecting, "a pulse plays");
    check(link_away_update(&stays, true, END) == LinkAwayMove::none && !stays.away && stays.signal == LinkConsoleSignal::none, "and ends, still here");
    // Asked to go while a pulse's CONNECTING plays: its own starts over.
    link_away_pulse(&stays, LinkConsoleSignal::connecting, START);
    stays.wanted = true;
    link_away_update(&stays, true, START + 4000);
    check(stays.signal_start_ms == START + 4000 && !stays.pulse, "going: its own CONNECTING from the start");
    link_away_pulse(&stays, LinkConsoleSignal::back, START + 4100);
    check(stays.signal == LinkConsoleSignal::connecting, "no pulse on one that is going");

    return test_result("link away");
}

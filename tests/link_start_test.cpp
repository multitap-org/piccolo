// START on a link console's port (link_start.h): it opens the choice once per
// press, not on the press that joined, not with a menu up, and never reaches
// the game on that port.

#include <cstdio>

#include "link_start.h"

static int failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        failures++;
    }
}

constexpr uint16_t START = 1u << 3;
constexpr uint16_t A = 1u << 8;

int main()
{
    LinkStart state = {};
    bool offers[4] = {false, true, false, false};   // console 2 may start on port 2
    uint16_t pads[4] = {};

    // Port 1 (console 1's) keeps its START.
    pads[0] = START;
    check(link_start_update(&state, pads, 4, offers, -1, true) == -1, "port 1: no choice");
    check(pads[0] == START, "port 1: START goes to the game");

    // Port 2: START opens the choice and is taken from the game.
    pads[1] = START | A;
    check(link_start_update(&state, pads, 4, offers, -1, true) == 1, "port 2: START opens the choice");
    check(pads[1] == A, "port 2: START taken out, A stays");
    // Still held: no second choice.
    pads[1] = START;
    check(link_start_update(&state, pads, 4, offers, -1, true) == -1, "held: once per press");
    check(pads[1] == 0, "held: START still not the game's");
    pads[1] = 0;
    link_start_update(&state, pads, 4, offers, -1, true);

    // The START that joined port 2 opens nothing; the next press does.
    pads[1] = START;
    check(link_start_update(&state, pads, 4, offers, 1, true) == -1, "join: no choice");
    pads[1] = 0;
    link_start_update(&state, pads, 4, offers, -1, true);
    pads[1] = START;
    check(link_start_update(&state, pads, 4, offers, -1, true) == 1, "after the join: the next START opens it");
    pads[1] = 0;
    link_start_update(&state, pads, 4, offers, -1, true);

    // A menu up: nothing, and the press isn't kept for when it closes.
    pads[1] = START;
    check(link_start_update(&state, pads, 4, offers, -1, false) == -1, "menu up: no choice");
    check(link_start_update(&state, pads, 4, offers, -1, true) == -1, "menu closed, still held: no choice");

    // A port whose console can't start (runs, or the one before it doesn't): the game's START.
    LinkStart other = {};
    uint16_t pads2[4] = {0, 0, START, 0};
    check(link_start_update(&other, pads2, 4, offers, -1, true) == -1, "port 3 not offered: no choice");
    check(pads2[2] == START, "port 3 not offered: START goes to the game");

    if (failures == 0)
    {
        std::printf("link start: all checks passed\n");
    }
    return failures == 0 ? 0 : 1;
}

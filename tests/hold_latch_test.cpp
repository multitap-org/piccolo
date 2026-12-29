// FAST FORWARD's hotkey (hold_latch.h): on while held, and from a double tap
// to the next press.

#include "hold_latch.h"
#include "test_check.h"

int main()
{
    HoldLatch latch;
    check(hold_latch_update(&latch, true, true, 1000) && hold_latch_update(&latch, true, true, 3000), "on while held");
    check(!hold_latch_update(&latch, false, true, 3016), "off when let go");

    hold_latch_update(&latch, true, true, 5000);
    hold_latch_update(&latch, false, true, 5050);
    hold_latch_update(&latch, true, true, 5000 + HOLD_LATCH_TAP_MS + 1);
    check(!hold_latch_update(&latch, false, true, 5400), "two slow presses are just two presses");

    hold_latch_update(&latch, true, true, 7000);
    hold_latch_update(&latch, false, true, 7050);
    check(hold_latch_update(&latch, true, true, 7000 + HOLD_LATCH_TAP_MS), "a double tap");
    check(hold_latch_update(&latch, false, true, 7400) && hold_latch_update(&latch, false, true, 60000), "it stays on");

    check(hold_latch_update(&latch, true, false, 60100) && hold_latch_update(&latch, false, false, 60200),
          "a press in a menu doesn't turn it off");

    check(!hold_latch_update(&latch, true, true, 61000) && !hold_latch_update(&latch, true, true, 61500),
          "the next press turns it off, and does nothing else");
    check(!hold_latch_update(&latch, false, true, 61516), "let go: still off");
    check(hold_latch_update(&latch, true, true, 61600), "the one after acts while held again");
    check(!hold_latch_update(&latch, false, true, 61650), "and isn't a double tap with the one that turned it off");
    return test_result("hold latch");
}

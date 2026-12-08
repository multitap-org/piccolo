// Checks MACRO CREATOR's step actions (macro_steps.h) with no window: + STEP
// and + PAUSE right after a step (or at the start, or the end), DELETE, MOVE
// up and down (not past the ends), FRAMES kept to 1 .. the most, and where
// the selection goes after a DELETE.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "macro_steps.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static InputMacroStep step(uint16_t buttons, uint16_t frames)
{
    InputMacroStep made = {};
    made.buttons = buttons;
    made.frames = frames;
    return made;
}

int main()
{
    std::vector<InputMacroStep> steps;
    check(macro_steps_add(&steps, -1, 4) == 0 && steps.size() == 1 && steps[0].buttons == 0 && steps[0].frames == 4,
          "add: the first, empty (a pause until EDIT)");
    steps[0].buttons = 1;   // DOWN, say
    check(macro_steps_add(&steps, 0, 10) == 1 && steps[1].frames == 10, "add: + PAUSE after the first");
    check(macro_steps_add(&steps, 0, 6) == 1 && steps[2].frames == 10 && steps[1].frames == 6, "add: + STEP right after the first");
    check(macro_steps_add(&steps, 99, 2) == 3 && steps.size() == 4, "add: past the end: at the end");
    check(macro_steps_add(&steps, -1, 3) == 0 && steps[1].buttons == 1, "add: -1: at the start");
    steps = {step(1, 6), step(0, 10), step(2, 4), step(0, 8)};
    macro_steps_set_lengths(&steps, false, 1);
    check(steps[0].frames == 1 && steps[2].frames == 1 && steps[1].frames == 10 && steps[3].frames == 8,
          "lengths: ALL STEPS: 1 FRAME leaves the pauses");
    macro_steps_set_lengths(&steps, true, 1);
    check(steps[1].frames == 1 && steps[3].frames == 1 && steps[0].buttons == 1, "lengths: ALL PAUSES: 1 FRAME");
    steps = {step(1, 4), step(2, 4), step(4, 4)};
    check(macro_steps_move(&steps, 0, true) == 0 && steps[0].buttons == 1, "move: the first doesn't go up");
    check(macro_steps_move(&steps, 0, false) == 1 && steps[0].buttons == 2 && steps[1].buttons == 1, "move: down one");
    check(macro_steps_move(&steps, 2, false) == 2, "move: the last doesn't go down");
    check(macro_steps_move(&steps, 2, true) == 1 && steps[1].buttons == 4, "move: up one");
    macro_steps_set_frames(&steps, 0, 0, 9999);
    check(steps[0].frames == 1, "frames: at least 1");
    macro_steps_set_frames(&steps, 0, 20000, 9999);
    check(steps[0].frames == 9999, "frames: at most the limit");
    macro_steps_delete(&steps, 1);
    check(steps.size() == 2 && steps[1].buttons == 1, "delete: the step goes");
    macro_steps_delete(&steps, 9);
    check(steps.size() == 2, "delete: none there: nothing");
    check(macro_steps_after_delete(1, 1) == -1 && macro_steps_after_delete(3, 1) == 2 && macro_steps_after_delete(0, 1) == 0,
          "selection: gone with it, one up after it, the same before it");
    if (g_failures != 0)
    {
        std::printf("macro steps: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("macro steps: all checks passed\n");
    return 0;
}

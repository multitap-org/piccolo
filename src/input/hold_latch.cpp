#include "hold_latch.h"

bool hold_latch_update(HoldLatch* latch, bool held, bool takes_press, uint64_t now_ms)
{
    bool pressed = held && !latch->down && takes_press;
    latch->down = held;
    latch->stopping = latch->stopping && held;
    if (pressed && latch->on)
    {
        latch->on = false;
        latch->stopping = true;
        latch->press_ms = 0;
    }
    else if (pressed)
    {
        latch->on = latch->press_ms != 0 && now_ms - latch->press_ms <= HOLD_LATCH_TAP_MS;
        latch->press_ms = latch->on ? 0 : now_ms;
    }
    return latch->on || (held && !latch->stopping);
}

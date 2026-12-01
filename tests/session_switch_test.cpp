// Checks ENABLE NETWORK / ENABLE INTERNET DISCOVERY's switch (src/net/session_switch.h):
// on for this run only, the setting never written, and the setting ruling
// again once the user changes it.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "session_switch.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

int main()
{
    SessionSwitch sw = {};
    check(!session_switch_follow(&sw, false), "off: the setting off");
    check(session_switch_follow(&sw, true), "the setting on: on");
    check(!session_switch_follow(&sw, false), "the setting off again: off");

    // The button, with the setting off: on for this run.
    session_switch_turn_on(&sw, false);
    check(session_switch_follow(&sw, false), "the button: on, the setting still off");
    check(session_switch_follow(&sw, false), "the button: it stays on");
    check(session_switch_effective(&sw, false), "the button: on when only asked");

    // The user turns the setting on, then off: the setting rules.
    check(session_switch_follow(&sw, true), "the setting turned on: on");
    check(!sw.on, "the setting changed: the switch is forgotten");
    check(!session_switch_follow(&sw, false), "the setting turned off: off, the button forgotten");

    // The button while the setting is on (nothing to do), then the setting off.
    sw = {};
    session_switch_follow(&sw, true);
    session_switch_turn_on(&sw, true);
    check(!session_switch_follow(&sw, false), "the setting turned off after the button: off");

    if (g_failures == 0)
    {
        std::printf("session switch: all checks passed\n");
        return 0;
    }
    return 1;
}

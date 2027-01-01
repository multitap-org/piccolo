// Checks what piccolo does behind Android's other apps (background_plan.h):
// when the game goes on, when the loop sleeps and what the notification says.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include "background_plan.h"
#include "test_check.h"

static bool is(const BackgroundFacts* facts, BackgroundNotice notice, bool runs, bool sleeps)
{
    BackgroundPlan plan = background_plan(facts);
    return plan.notice == notice && plan.runs == runs && plan.sleeps == sleeps;
}

int main()
{
    BackgroundFacts facts = {};
    facts.game = true;
    facts.connected = true;
    facts.listening = true;
    check(is(&facts, BackgroundNotice::none, false, false), "on the screen: nothing, whatever runs");

    facts = {};
    facts.background = true;
    check(is(&facts, BackgroundNotice::none, false, true), "nothing open: no notification, asleep");
    facts.listening = true;
    check(is(&facts, BackgroundNotice::none, false, true), "NETWORK on with no game and nobody: the same");
    facts.connected = true;
    check(is(&facts, BackgroundNotice::connected, false, false), "a device connected: awake for it");

    facts = {};
    facts.background = true;
    facts.game = true;
    facts.paused = true;
    check(is(&facts, BackgroundNotice::paused, false, true), "a paused game alone: held, asleep");
    facts.listening = true;
    check(is(&facts, BackgroundNotice::paused, false, false), "a paused game with NETWORK on: a device may come for it");

    facts.connected = true;
    facts.paused = false;
    facts.away = true;
    check(is(&facts, BackgroundNotice::away, true, false), "HEADLESS MODE: the game goes on");
    facts.paused = true;
    check(is(&facts, BackgroundNotice::paused, false, false), "HEADLESS MODE paused by its player: it says so, still awake");
    facts.paused = false;
    facts.away = false;
    check(is(&facts, BackgroundNotice::running, true, false), "a netplay guest's game goes on");
    facts.connected = false;
    facts.listening = false;
    check(is(&facts, BackgroundNotice::running, true, false), "a game that runs never sleeps");
    return test_result("background_plan");
}

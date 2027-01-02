// Checks Android's notification and what piccolo does behind the other apps (background_plan.h):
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
    facts.connected = true;
    facts.listening = true;
    check(is(&facts, BackgroundNotice::none, false, false), "on the screen with no game: no notification, whoever is connected");
    facts.game = true;
    facts.played = true;
    check(is(&facts, BackgroundNotice::running, false, false) && !background_plan(&facts).awake,
          "a game on the screen: only the notification, the loop as always");
    facts.paused = true;
    check(is(&facts, BackgroundNotice::paused, false, false), "paused on the screen: it says so");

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
    check(is(&facts, BackgroundNotice::paused, false, false) && !background_plan(&facts).awake,
          "a paused game with NETWORK on: a device may come for it, until the device sleeps");

    facts.connected = true;
    facts.paused = false;
    facts.played = true;
    check(is(&facts, BackgroundNotice::away, true, false), "somebody plays elsewhere: the game goes on");
    facts.paused = true;
    check(is(&facts, BackgroundNotice::paused, false, false) && background_plan(&facts).awake, "paused by a player: it says so, still awake");
    facts.connected = false;
    facts.listening = false;
    check(is(&facts, BackgroundNotice::paused, false, false), "a netplay guest paused: awake for its host");
    facts.paused = false;
    facts.played = false;
    check(is(&facts, BackgroundNotice::running, true, false), "HEADLESS MODE resumed with nobody left: a game that runs never sleeps");

    facts = {};
    facts.background = true;
    check(background_plan(&facts).button == BackgroundPause::none, "no game: no PAUSE");
    facts.game = true;
    facts.played = true;
    check(background_plan(&facts).button == BackgroundPause::pause, "a game that goes on: PAUSE");
    facts.paused = true;
    check(background_plan(&facts).button == BackgroundPause::resume, "paused by a player: RESUME");
    facts.held = true;
    check(background_plan(&facts).button == BackgroundPause::none, "nobody else plays: RESUME would do nothing");
    facts.held = false;
    facts.paused = false;
    facts.not_ours = true;
    check(background_plan(&facts).button == BackgroundPause::none, "a netplay guest whose host decides: no PAUSE");
    facts.background = false;
    facts.not_ours = false;
    check(background_plan(&facts).button == BackgroundPause::pause, "on the screen: PAUSE too");
    facts.paused = true;
    facts.held = true;
    check(background_plan(&facts).button == BackgroundPause::none, "a menu pauses it: no RESUME");
    return test_result("background_plan");
}

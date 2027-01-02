// Checks Android's notification and what piccolo does behind the other apps (background_plan.h):
// when the game goes on, when the loop sleeps, what the notification says and when the game is saved.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include "background_plan.h"
#include "test_check.h"

static bool is(const BackgroundFacts* facts, BackgroundNotice notice, bool runs, bool sleeps)
{
    BackgroundPlan plan = background_plan(facts);
    return plan.notice == notice && plan.runs == runs && plan.sleeps == sleeps;
}

// As background_follow does, every loop.
static bool due(BackgroundSaves* saves, const BackgroundFacts* facts, uint64_t now_ms)
{
    BackgroundPlan plan = background_plan(facts);
    return background_save_due(saves, facts, &plan, now_ms);
}

static void test_saves()
{
    BackgroundSaves saves;
    BackgroundFacts facts = {};
    facts.game = true;
    facts.played = true;
    check(!due(&saves, &facts, 1000) && !due(&saves, &facts, 1000 + BACKGROUND_SAVE_MS), "on the screen: no saves");

    uint64_t since = 1000000;
    facts.background = true;
    check(!due(&saves, &facts, since), "going behind saved it already");
    check(!due(&saves, &facts, since + BACKGROUND_SAVE_MS - 1), "not yet");
    check(due(&saves, &facts, since + BACKGROUND_SAVE_MS), "it goes on behind: saved");
    check(!due(&saves, &facts, since + BACKGROUND_SAVE_MS + 16), "...once");
    check(due(&saves, &facts, since + 2 * BACKGROUND_SAVE_MS), "...and again as long after");

    facts.paused = true;
    check(due(&saves, &facts, since + 2 * BACKGROUND_SAVE_MS + 5000), "it pauses behind: saved");
    check(!due(&saves, &facts, since + 9 * BACKGROUND_SAVE_MS), "...once, however long it stays paused");
    facts.paused = false;
    check(!due(&saves, &facts, since + 9 * BACKGROUND_SAVE_MS + 16), "it resumes: the wait starts again");

    facts.background = false;
    check(!due(&saves, &facts, since + 9 * BACKGROUND_SAVE_MS + 32), "back on the screen: nothing to save");
    facts.background = true;
    check(!due(&saves, &facts, since + 20 * BACKGROUND_SAVE_MS), "behind again: the wait starts again");
    facts.game = false;
    check(!due(&saves, &facts, since + 20 * BACKGROUND_SAVE_MS + 16), "closed behind: its end saved it");

    saves = BackgroundSaves{};
    facts.game = true;
    facts.paused = true;
    check(!due(&saves, &facts, since) && !due(&saves, &facts, since + BACKGROUND_SAVE_MS), "paused as piccolo went behind: that save is enough");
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
    test_saves();
    return test_result("background_plan");
}

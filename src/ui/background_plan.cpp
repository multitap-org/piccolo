#include "background_plan.h"

BackgroundPlan background_plan(const BackgroundFacts* facts)
{
    BackgroundPlan plan;
    if (facts->game && !facts->held && !facts->not_ours)
    {
        plan.button = facts->paused ? BackgroundPause::resume : BackgroundPause::pause;
    }
    if (!facts->background)
    {
        // On the screen the loop runs as always: only the notification, ready for when piccolo isn't.
        if (facts->game)
        {
            plan.notice = facts->paused ? BackgroundNotice::paused : BackgroundNotice::running;
        }
        return plan;
    }
    plan.runs = facts->game && !facts->paused;
    if (plan.runs)
    {
        plan.notice = facts->played ? BackgroundNotice::away : BackgroundNotice::running;
    }
    else if (facts->game)
    {
        plan.notice = BackgroundNotice::paused;
    }
    else if (facts->connected)
    {
        plan.notice = BackgroundNotice::connected;
    }
    plan.awake = plan.runs || (facts->game && facts->played);
    // (A netplay guest isn't among the connected: its host is the one it connected to.)
    plan.sleeps = !plan.runs && !facts->connected && !(facts->game && (facts->listening || facts->played));
    return plan;
}

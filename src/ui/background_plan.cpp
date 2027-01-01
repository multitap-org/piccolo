#include "background_plan.h"

BackgroundPlan background_plan(const BackgroundFacts* facts)
{
    BackgroundPlan plan;
    if (!facts->background)
    {
        return plan;
    }
    plan.runs = facts->game && !facts->paused;
    if (plan.runs)
    {
        plan.notice = facts->away ? BackgroundNotice::away : BackgroundNotice::running;
    }
    else if (facts->game)
    {
        plan.notice = BackgroundNotice::paused;
    }
    else if (facts->connected)
    {
        plan.notice = BackgroundNotice::connected;
    }
    plan.sleeps = !plan.runs && !facts->connected && !(facts->game && facts->listening);
    return plan;
}

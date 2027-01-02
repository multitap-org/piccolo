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

bool background_save_due(BackgroundSaves* saves, const BackgroundFacts* facts, const BackgroundPlan* plan, uint64_t now_ms)
{
    bool was_running = saves->running;
    saves->running = plan->runs;
    if (!plan->runs)
    {
        // Paused behind: nothing more changes until it resumes. (Closed, its
        // end saved it; on the screen again, nothing can end it unseen.)
        return was_running && facts->background && facts->game;
    }
    if (!was_running)
    {
        saves->saved_ms = now_ms;
        return false;
    }
    if (now_ms - saves->saved_ms < BACKGROUND_SAVE_MS)
    {
        return false;
    }
    saves->saved_ms = now_ms;
    return true;
}

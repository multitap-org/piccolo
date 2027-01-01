#pragma once

// piccolo behind Android's other apps: its notification, its sound and whether
// its loop goes on (the rule: background_plan.h). Nothing on the other
// platforms. (app_background.cpp)

#include <string>

#include "background_plan.h"

union SDL_Event;
struct App;

// What app_background.cpp keeps between frames (app->background).
struct AppBackground
{
    BackgroundPlan plan;    // this loop's
    // The notification as Android was last told.
    BackgroundNotice told = BackgroundNotice::none;
    BackgroundPause  told_button = BackgroundPause::none;
    bool             told_awake = false;
    std::string      told_title;
};

// Every loop, before update_pause: what the notification's PAUSE button asked for.
void background_take_pause(App* app);
// Every loop, after update_pause: the plan, and the notification that follows it.
void background_follow(App* app);
// Nothing of piccolo is on a screen, and the game runs for others: no
// presents, the Exact timer paces it.
bool background_game_unseen(const App* app);
// Every loop, once the sound's settings are known: the sound's device is let go while nobody hears it.
void background_follow_sound(App* app);
// Before the loop's events: with nothing to do until piccolo is back, waits for that here.
void background_wait(const App* app);
// The next event of this loop, as SDL_PollEvent.
bool background_next_event(const App* app, SDL_Event* event);

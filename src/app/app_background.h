#pragma once

// Android's notification while a game is open, and piccolo behind the other
// apps: its sound and whether its loop goes on (the rule: background_plan.h).
// Nothing on the other platforms. (app_background.cpp)
//
// On a TV that has picture-in-picture, leaving piccolo while somebody plays
// from another device leaves the game's picture in a small window, with none
// of piccolo's menus or widgets. Not with GO HEADLESS: the player chose to
// leave the screen. A game played only here pauses, with no small window.

#include <string>

#include "background_plan.h"

union SDL_Event;
struct App;

// What app_background.cpp keeps between frames (app->background).
struct AppBackground
{
    BackgroundPlan plan;    // this loop's
    BackgroundSaves saves;  // when the game was saved behind
    // The notification as Android was last told.
    BackgroundNotice told = BackgroundNotice::none;
    BackgroundPause  told_button = BackgroundPause::none;
    bool             told_awake = false;
    std::string      told_title;
};

// Every loop, before update_pause: what Android says: the notification's PAUSE
// button was pressed, the small window came or went.
void background_read(App* app);
// Every loop, after update_pause: the plan, the game's saves while it goes on
// behind, and the notification that follows the plan.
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

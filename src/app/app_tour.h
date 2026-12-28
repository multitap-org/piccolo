#pragma once

// The first start's tour (tour.h) in the app: when it shows, what it opens so
// the arrow has something to point at, and its keys.
// (app_tour.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "tour_widget.h"

struct App;
struct InputFrame;
struct UiView;

struct AppTour
{
    TourWidget widget;
    bool     skipped = false;       // --skip-tutorial: none shows by itself
    uint64_t quiet_since_ms = 0;    // since when it could show (0: it can't)
    uint64_t skip_since_ms = 0;     // a gamepad's CANCEL held: SKIP (0: not held)
};

void app_tour_follow(App* app);
void app_tour_again(App* app);
void app_tour_back(App* app);
void app_tour_end(App* app);
void app_tour_input(App* app, InputFrame* frame);
bool app_tour_shows_pad(const App* app);
void app_tour_view(App* app, UiView* view);
void app_tour_apply(App* app, TourPress press);

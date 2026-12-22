#pragma once

// TOOLS > PAIR and pairing requests: the PAIR window's glue, and what a
// request in the game (its card) reads. PAIR A DEVICE runs on FILE TRANSFER's
// connection (app_share.h).
// (app_pair.cpp; each function's comment is at its definition.)

#include "pair_window.h"
#include "pairing.h"

struct App;

// TOOLS > PAIR: what app_pair.cpp keeps between frames (app->pair).
struct AppPair
{
    PairWindow window;    // our code, to be let into another piccolo
    Pairing    pairing;   // what it is doing: the process, without the window (pairing.h)
};

void pair_update(App* app);
void pair_apply(App* app, const PairWindowAction* action);
void pair_expire(App* app);
bool pair_request_in_game(const App* app);
bool pair_accept_held(const App* app);

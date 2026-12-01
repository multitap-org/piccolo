#pragma once

// TOOLS > PAIR and pairing requests: the PAIR window's glue, and what a
// request in the game (its card) reads. Its state is app->share's
// (app_share.h): PAIR A DEVICE runs on FILE TRANSFER's connection.
// (app_pair.cpp; each function's comment is at its definition.)

#include "pair_window.h"

struct App;

void pair_update(App* app);
void pair_apply(App* app, const PairWindowAction* action);
void pair_expire(App* app);
bool pair_request_in_game(const App* app);
bool pair_accept_held(const App* app);

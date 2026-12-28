#pragma once

// HELP (help_window.h) in the app: the keys it names, which of its buttons
// do something now, and what a press does.
// (app_help.cpp; each function's comment is at its definition.)

struct App;
struct HelpKeys;
struct HelpWindowAction;
struct HelpWindowState;

void app_help_keys(const App* app, HelpKeys* keys);
void app_help_view(const App* app, HelpWindowState* state);
void app_help_apply(App* app, const HelpWindowAction* action);

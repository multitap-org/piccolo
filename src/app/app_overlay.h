#pragma once

// The touch gamepad's loose buttons and menus (pad_extras.h) in the app: the
// set of the core or game that runs, the names of what they play, and what
// they do to the router's frame and the core's keyboard.
//
// Kept in <settings>/overlay_buttons.cfg, a section per core
// ([buttons:snes9x]) and, with SCOPE on GAME, one per game
// ([buttons:snes9x/<game>]: a whole copy, as the remaps'). The user's glyphs
// are the PNGs in piccolo's glyphs folder.
// (app_overlay.cpp; each function's comment is at its definition.)

struct App;
struct InputFrame;
struct OverlayWindowAction;

void app_overlay_init(App* app);
void app_overlay_update(App* app);
void app_overlay_merge(App* app, InputFrame* frame);
void app_overlay_apply(App* app, const OverlayWindowAction* action);

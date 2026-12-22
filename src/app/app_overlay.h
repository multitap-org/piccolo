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

#include <string>
#include <vector>

#include "overlay_window.h"
#include "settings_file.h"

struct App;
struct InputFrame;

// The touch gamepad's loose buttons: whose set is loaded, its file (app->input_state.overlay).
struct AppOverlay
{
    SettingsFile             file;
    std::string              path;
    std::string              core;                 // the set's
    std::string              game;
    bool                     game_scope = false;   // the game has its own
    bool                     playing = false;      // last frame
    bool                     editing = false;
    OverlayChoices           choices;
    std::vector<std::string> keys_down;            // the keys the core was told are held
};

void app_overlay_init(App* app);
void app_overlay_update(App* app);
void app_overlay_merge(App* app, InputFrame* frame);
void app_overlay_apply(App* app, const OverlayWindowAction* action);

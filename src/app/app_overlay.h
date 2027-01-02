#pragma once

// The touch gamepad's loose buttons and menus (pad_extras.h) in the app: the
// layout follows the core, the folder and the game that run (onscreen_pad.h
// keeps it, by EDIT LAYOUT's SCOPE), and this names what they play and does it to
// the router's frame and the core's keyboard.
//
// The user's glyphs are the PNGs in piccolo's glyphs folder.
// (app_overlay.cpp; each function's comment is at its definition.)

#include <string>
#include <vector>

#include "overlay_window.h"
#include "pad_extras.h"
#include "touch_scopes.h"

struct App;
struct InputFrame;

// The touch gamepad's loose buttons (app->input_state.overlay).
struct AppOverlay
{
    TouchScopes              scopes;               // whose layout is loaded
    bool                     playing = false;      // last frame
    OverlayChoices           choices;
    // What `choices` and the buttons' names were made from (app_overlay_update):
    bool                     editing = false;      // EDIT LAYOUT was open last frame
    bool                     picking = false;      // ...and OVERLAY BUTTON over it
    std::string              language;
    PadExtras                named;                // the buttons as they were then
    std::vector<std::string> keys_down;            // the keys the core was told are held
};

void app_overlay_init(App* app);
void app_overlay_update(App* app);
void app_overlay_merge(App* app, InputFrame* frame);
void app_overlay_apply(App* app, const OverlayWindowAction* action);

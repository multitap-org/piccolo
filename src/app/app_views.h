#pragma once
// The game's views (feature-viewports): when the core sends a map of its frame
// (RETRO_ENVIRONMENT_SET_VIDEO_VIEWS, a DS's TOP and BOTTOM), piccolo lays each
// view out on its own with SCREEN LAYOUT (screen_layout.h), draws each one,
// maps the mouse / touch back into the core's frame, and moves the views with
// QUICK SWITCH and the PRIMARY peek. Mockup: docs/mockups/ds-viewports.
//
// While the views are laid out, the picture is drawn plain (FILTER: nearest or
// bilinear, no shader preset, no screen effect): a preset runs on one picture,
// not per view (not built yet). A game with a shader preset on keeps the
// core's own packed frame (piccolo doesn't say it presents views).

#include <cstdint>

#include "screen_layout.h"

struct App;
struct HudStack;
struct UiView;
struct ViewportInput;

// A view that isn't part of the core's frame: one console of the link cable,
// from its own texture. Given each frame with app_views_set_sources.
struct AppViewSource
{
    uint64_t ui_texture = 0;   // the GUI's handle (ui_texture.h)
    float    u_min = 0.0f;
    float    v_min = 0.0f;
    float    u_max = 1.0f;
    float    v_max = 1.0f;
    float    aspect = 0.0f;    // display aspect (width / height), > 0
    bool     excluded = false; // not drawn here (hidden information, a remote seat)
};

struct AppViews
{
    // This frame: the views laid out (false: the packed frame, as always).
    bool              shown = false;
    uint32_t          count = 0;
    uint32_t          source[SCREEN_LAYOUT_MAX_VIEWS][4] = {};   // each view in the core's frame: x, y, width, height
    uint32_t          frame_width = 0;
    uint32_t          frame_height = 0;
    ScreenReflow      reflow = {};
    ScreenReflowFrame places = {};   // where each view is drawn this frame (window pixels)

    // The link cable's consoles, when it gives them (they win over a core's map).
    AppViewSource external[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t      external_count = 0;

    // QUICK SWITCH's primary (this game only), and the PRIMARY peek.
    uint32_t primary = 0;
    bool     peeking = false;
    uint64_t peek_until_ms = 0;
    float    mouse_x = -1.0f;
    float    mouse_y = -1.0f;

    // The notification card: F7 SCREEN MANAGER and the layout in use, after a change.
    uint64_t card_since_ms = 0;
    uint64_t card_until_ms = 0;
    bool     was_shown = false;
    uint32_t last_mode = 0;
    uint32_t last_primary = 0;
};

// Whether piccolo would lay a map out now (GET_VIDEO_VIEWS_STATUS: PRESENTS).
// Updated once a frame, before the core runs.
void app_views_update_status(App* app);

// Lays the views out and fills the game picture with one image per view.
// False: no views this frame (the caller draws the packed frame as always).
bool app_views_prepare(App* app, const ViewportInput* input, UiView* view);

// The mouse / touch at (x, y) in window pixels: the point in the core's frame
// (0..1 each way) of the view under it. False: on no view (off screen).
bool app_views_cursor(const App* app, float x, float y, float* frame_x, float* frame_y);

// The link cable's consoles as views, one per console in a fixed order (the
// index is the console's id), given each frame before the picture is drawn;
// count 0: none. A console coming or going slides in or out by itself.
void app_views_set_sources(App* app, const AppViewSource* sources, uint32_t count);

// The view under (x, y) in window pixels and the point on it (0..1 each way),
// or -1: for the link cable's consoles, whose input isn't one core's frame.
int32_t app_views_hit(const App* app, float x, float y, float* view_x, float* view_y);

// The primary view, set from outside (a console leaving gives it back to console 1).
void app_views_set_primary(App* app, uint32_t primary);

// QUICK SWITCH: the primary view one back (-1) or on (+1).
void app_views_quick_switch(App* app, int32_t direction);

// The layout card, while it shows.
void app_views_add_hud(App* app, HudStack* stack, uint64_t now_ms);

// SCREEN MANAGER's hotkey (F7). Until the widget exists: the layout card.
void app_views_screen_manager(App* app);

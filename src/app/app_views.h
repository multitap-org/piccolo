#pragma once
// The game's views (feature-viewports): when the core sends a map of its frame
// (RETRO_ENVIRONMENT_SET_VIDEO_VIEWS, a DS's TOP and BOTTOM), piccolo lays each
// view out on its own with SCREEN LAYOUT (screen_layout.h), draws each one,
// maps the mouse / touch back into the core's frame, and moves the views with
// QUICK SWITCH and the PRIMARY peek. Mockup: docs/mockups/ds-viewports.
//
// While the views are laid out, each view goes through the shader stages on
// its own (pass 0 and the preset, or the final scale), each with its own
// chain at that view's size (video_output_prepare_view; Andrés, 2026-12-16:
// the applied preset runs on every view). Only the primary and the views of
// its size do (the grids); PRIMARY / SECONDARY's smaller views skip the
// chain and are drawn plain with SHARP BILINEAR (Andrés, 2026-12-16). Where
// the stages can't run, a view is drawn plain with FILTER. Integer VIDEO
// SCALING sizes the primary (screen_layout.h). A view's screen effect comes
// with its source (AppViewSource::effect: a link console's P2 CONNECTED and
// P2 DISCONNECTED); the picture's own effects (SNAP, SHUTTER) aren't drawn on views.

#include <cstdint>

#include "bottom_sheet.h"
#include "vhs_osd.h"
#include "vhs_params.h"
#include "screen_layout.h"
#include "settings.h"

struct App;
struct HudStack;
struct LibretroVideoViews;
struct UiActions;
struct UiView;
struct VideoTexture;
struct ViewportInput;

// The screens in a core's frame, from its map (SET_VIDEO_VIEWS): one per
// screen (a stereo pair's left eye). count 0: none, or it doesn't fit the frame.
struct AppScreens
{
    uint32_t count = 0;
    uint32_t place[SCREEN_LAYOUT_MAX_VIEWS][4] = {};   // each one in the frame: x, y, width, height
    float    aspect[SCREEN_LAYOUT_MAX_VIEWS] = {};     // display aspect, 0: unknown
};
void app_views_screens(const LibretroVideoViews* map, uint32_t frame_width, uint32_t frame_height, AppScreens* screens);

// A view that isn't part of the game's frame: one console of the link cable
// from its own texture, or one of its screens. Given each frame with app_views_set_sources.
struct AppViewSource
{
    uint64_t ui_texture = 0;   // the GUI's handle (ui_texture.h)
    VideoTexture* texture = nullptr;   // the picture itself, for its shader chain (video_output_prepare_view)
    uint32_t place[4] = {};    // the view in the texture's picture: x, y, width, height, in the core's pixels
    float    aspect = 0.0f;    // display aspect (width / height), > 0
    bool     excluded = false; // not drawn here: a console with no picture (starting, or stopped between others)
    VhsParams vhs = {};        // its P2 CONNECTED or P2 DISCONNECTED this frame (at rest: none)
    VhsOsd    words = {};      // and their words (alpha 0: none)
    uint64_t  noise_ms = 0;    // GO HEADLESS took it: on white noise since then, never the primary (0: it isn't)
};

struct AppViews
{
    // This frame: the views laid out (false: the packed frame, as always).
    bool              shown = false;
    uint32_t          count = 0;
    AppScreens        game = {};     // the views, when they are the game's screens
    uint32_t          frame_width = 0;
    uint32_t          frame_height = 0;
    ScreenReflow      reflow = {};
    ScreenReflowFrame places = {};   // where each view is drawn this frame (window pixels)
    uint32_t          visible = 0;   // of them, those with a picture (SCREENS aside): 2 or more to lay out

    // The link cable's consoles, when it gives them (they win over a core's
    // map): `screens` views each, one console after another.
    AppViewSource external[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t      external_count = 0;
    uint32_t      screens = 1;

    // QUICK SWITCH's primary (this game only), and the PRIMARY peek.
    uint32_t primary = 0;
    bool     peeking = false;
    uint64_t peek_until_ms = 0;
    float    mouse_x = -1.0f;
    float    mouse_y = -1.0f;

    // The notification card: F7 SCREEN MANAGER and the layout in use, after a
    // change; the labels (TOP / BOTTOM, TOUCH) at the same moments, shorter.
    uint64_t card_since_ms = 0;
    uint64_t card_until_ms = 0;
    uint64_t labels_until_ms = 0;

    // SCREEN MANAGER (UiLayer::screen_manager).
    bool     manager_open = false;
    bool     manager_opening = false;   // its first frame: the focus goes to the layout in use
    bool     manager_changed = false;   // a layout was chosen in it: saved when it closes
    BottomSheet manager_sheet;          // its sheet (it slides up when it opens)
    bool             was_shown = false;
    ScreenLayoutMode last_mode = ScreenLayoutMode::automatic;
    uint32_t         last_primary = 0;    // the chosen primary (QUICK SWITCH; the first with a picture if it has none), for the card
    uint32_t         drawn_primary = 0;   // the one drawn (the peek's other view while it shows)
    uint32_t         area_width = 0;      // the window the views were laid out in (a change cuts)
    uint32_t         area_height = 0;
    uint32_t         game_starts = 0;     // the game the primary belongs to (AppFiles::game_starts)
    bool             chained[SCREEN_LAYOUT_MAX_VIEWS] = {};   // the view has had a shader chain since it was freed
};

// Whether piccolo would lay a map out now (GET_VIDEO_VIEWS_STATUS: PRESENTS).
// Updated once a frame, before the core runs.
void app_views_update_status(App* app);

// Lays the views out and fills the game picture with one image per view.
// False: no views this frame (the caller draws the packed frame as always).
bool app_views_prepare(App* app, const ViewportInput* input, UiView* view);

// The mouse / touch at (x, y) in window pixels: the console whose view is under
// it (1: the game's), and the point in that console's frame (0..1 each way).
// False: on no view (off screen).
bool app_views_point(const App* app, float x, float y, uint32_t* console, float* frame_x, float* frame_y);
// The window's part with a linked console's screens (all of them inside it). False: it shows none.
bool app_views_console_area(const App* app, uint32_t console, ScreenRect* area);

// The link cable's consoles as views in a fixed order: `screens` views per
// console (view i is console i / screens + 1, always; one with no picture yet,
// or stopped between others, is excluded), given each frame before the picture
// is drawn; count 0: none. A console coming or going slides in or out by
// itself. QUICK SWITCH and the peek go console by console and skip the
// excluded ones. A console's words are its first view's: they go over all of it.
void app_views_set_sources(App* app, const AppViewSource* sources, uint32_t count, uint32_t screens);

// The whole picture as drawn this frame, in window pixels: the game's, or
// around all the views that show while it is laid out in views.
ScreenRect app_views_picture(const App* app, const UiView* view);

// Whether the layout in use puts two views apart, so SCREEN GAP means something.
bool app_views_apart(const App* app);

// The primary view, set from outside (a console leaving gives it back to console 1).
void app_views_set_primary(App* app, uint32_t primary);

// QUICK SWITCH: the primary view one back (-1) or on (+1).
void app_views_quick_switch(App* app, int32_t direction);

// The layout card, while it shows.
void app_views_add_hud(App* app, HudStack* stack, uint64_t now_ms);

// SCREEN MANAGER's hotkey (F7): opens it, or closes it when it's up.
void app_views_screen_manager(App* app);
// QUICK MENU > PICTURE > SCREEN LAYOUT: opens it, writing at the row's SCOPE.
// Opens SCREEN MANAGER's state (app_open_widget): false (and a card saying
// so) when fewer than two views have a picture.
bool app_views_manager_open(App* app);
// It closed (app_close): what was chosen in it is saved.
void app_views_manager_closed(App* app);
// The frame's SCREEN MANAGER, and what was done in it.
void app_views_view(App* app, UiView* view);
void app_views_apply(App* app, const UiActions* actions);
// Whether the game's views are laid out now, two or more with a picture
// (QUICK MENU > PICTURE's rows show only then; SCREEN MANAGER opens only then).
bool app_views_relevant(const App* app);

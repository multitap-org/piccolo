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
// with its source (AppViewSource::effect: a link console's CONNECTING and
// TUNING); the picture's own effects (SNAP, SHUTTER) aren't drawn on views.

#include <cstdint>

#include "bottom_sheet.h"
#include "screen_effect_params.h"
#include "screen_layout.h"
#include "settings.h"

struct App;
struct HudStack;
struct UiActions;
struct UiView;
struct VideoTexture;
struct ViewportInput;

// A view that isn't part of the core's frame: one console of the link cable,
// from its own texture. Given each frame with app_views_set_sources.
struct AppViewSource
{
    uint64_t ui_texture = 0;   // the GUI's handle (ui_texture.h)
    VideoTexture* texture = nullptr;   // the picture itself, for its shader chain (video_output_prepare_view)
    float    u_min = 0.0f;
    float    v_min = 0.0f;
    float    u_max = 1.0f;
    float    v_max = 1.0f;
    float    aspect = 0.0f;    // display aspect (width / height), > 0
    bool     excluded = false; // not drawn here: a console with no picture (starting, or stopped between others)
    ScreenEffectParams effect = {};   // its screen effect this frame (at rest: none)
    float    caption_y = 0.5f;        // CONNECTING over it: its middle, 0..1 of the view's height
    float    caption_alpha = 0.0f;    // 0 = no caption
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
    uint32_t          visible = 0;   // of them, those with a picture (not excluded): 2 or more to lay out

    // The link cable's consoles, when it gives them (they win over a core's map).
    AppViewSource external[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t      external_count = 0;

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
    bool     card_preview = false;   // MENU > DEBUG's: shown without views

    // SCREEN MANAGER (UiLayer::screen_manager).
    bool     manager_open = false;
    bool     manager_opening = false;   // its first frame: the focus goes to the layout in use
    bool     manager_changed = false;   // a layout was chosen in it: saved when it closes
    bool     manager_scoped = false;    // opened from QUICK MENU > PICTURE: it writes at the app's one SCOPE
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

// The mouse / touch at (x, y) in window pixels: the point in the core's frame
// (0..1 each way) of the view under it. False: on no view (off screen). With
// the link cable's consoles: console 1's (the game's) only; the others' input
// is the link cable's (app_views_hit).
bool app_views_cursor(const App* app, float x, float y, float* frame_x, float* frame_y);

// The link cable's consoles as views, one per console in a fixed order (view
// i is console i + 1, always; one with no picture yet, or stopped between
// others, is excluded), given each frame before the picture is drawn; count
// 0: none. A console coming or going slides in or out by itself. QUICK
// SWITCH and the peek skip the excluded ones.
void app_views_set_sources(App* app, const AppViewSource* sources, uint32_t count);

// The view under (x, y) in window pixels and the point on it (0..1 each way),
// or -1: for the link cable's consoles, whose input isn't one core's frame.
int32_t app_views_hit(const App* app, float x, float y, float* view_x, float* view_y);

// The primary view, set from outside (a console leaving gives it back to console 1).
void app_views_set_primary(App* app, uint32_t primary);

// QUICK SWITCH: the primary view one back (-1) or on (+1).
void app_views_quick_switch(App* app, int32_t direction);

// The layout card's preview (MENU > DEBUG): shown a while, as for two DS screens.
void app_views_preview_card(App* app);

// The layout card, while it shows.
void app_views_add_hud(App* app, HudStack* stack, uint64_t now_ms);

// SCREEN MANAGER's hotkey (F7): opens it, or closes it when it's up.
void app_views_screen_manager(App* app);
// QUICK MENU > PICTURE > SCREEN LAYOUT: opens it, writing at the row's SCOPE.
void app_views_open_manager_at(App* app);
// Opens SCREEN MANAGER's state (app_open_widget): false (and a card saying
// so) when fewer than two views have a picture.
bool app_views_manager_open(App* app);
// It closed (app_close): what was chosen in it is saved.
void app_views_manager_closed(App* app);
// SCREEN LAYOUT written at its layer: opened from PICTURE, the row's SCOPE;
// from its hotkey, the game's or folder's when it comes from there, else the core's.
void app_views_set_layout(App* app, ScreenLayoutMode mode);
// The frame's SCREEN MANAGER, and what was done in it.
void app_views_view(App* app, UiView* view);
void app_views_apply(App* app, const UiActions* actions);
// Whether the game's views are laid out now, two or more with a picture
// (QUICK MENU > PICTURE's rows show only then; SCREEN MANAGER opens only then).
bool app_views_relevant(const App* app);

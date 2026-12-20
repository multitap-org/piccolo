#pragma once

// The game's picture and its timing: the window, the viewport, the frame
// delay, and what is drawn behind the windows (background, HUD, snow).
// (app_picture.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "debug_window.h"
#include "fps_meter.h"
#include "frame_delay.h"
#include "hud_view.h"
#include "level_widget.h"
#include "libretro.h"
#include "retro_ui.h"
#include "snow_view.h"
#include "state_widget.h"
#include "ui.h"
#include "video_output.h"

struct App;
struct AdjustPanel;

// The finger (the mouse too) that has STATISTICS' card.
struct StatisticsDrag
{
    bool         held = false;      // one does
    bool         moving = false;    // it went far enough: the card follows it, at `spot`
    float        grab_x = 0.0f;     // where it took the card, from its top left (window pixels)
    float        grab_y = 0.0f;
    float        start_x = 0.0f;    // where it went down
    float        start_y = 0.0f;
    FpsMeterSpot spot = {};
};

// The picture and its timing: what app_picture.cpp keeps between frames (app->picture).
struct AppPicture
{
    VideoOutput   video = {};            // the game on screen: pass 0 + the shader preset, or plain (viewport + filter)
    // The part of the core's frame on screen (a cursor maps from it to the
    // whole frame), and the ports' cursors for the core (mouse, pointer, lightgun).
    uint32_t           view_source[4] = {};      // x, y, width, height in core pixels
    uint32_t           view_frame[2] = {};       // the frame's width, height
    double             shown_aspect = 0.0;       // the picture's width / height on screen (0: none)
    FpsMeter           fps_meter = {};           // SHOW FPS (fps_meter.h)
    FpsMeterPlaces    fps_places = {};         // where it and its buttons were drawn last
    bool               fps_search_held = false;  // a finger or the mouse is on SEARCH AGAIN...
    bool               fps_level_held = false;   // ... on the level's
    StatisticsDrag     fps_drag = {};
    bool               fps_from_env = false;     // PICCOLO_SHOW_FPS=1 (the page's DEV channel)
    // AUTO FRAME DELAY (frame_delay.h): the delay it found, for this game.
    AutoFrameDelay auto_delay = {};
    char           delay_found_with[512] = {};   // what drew the picture then (delay_drawn_with)
    uint64_t       delay_last_ns = 0;      // last loop it was fed (0 = not applying)
    uint32_t       frame_delay_ms = 0;     // the delay used last loop
    // The menu snow (retroui's snow_view), an easter egg with no setting
    // (Andrés, 2026-11-25): it falls by itself in season on the empty
    // background and MAIN MENU. MENU > DEBUG forces it (memory only).
    SnowView  snow = {};
    bool      snow_started = false;          // snow_view_start done once
    bool      snow_was_shown = false;        // it showed last frame
    DebugSnow snow_debug = DebugSnow::automatic;
    bool      snow_in_season = false;        // the local date, checked once a minute
    bool      snow_sleigh_day = false;
    uint64_t  snow_date_checked_ms = 0;
    HudStack    hud;                   // what the HUD widgets show this frame (retroui's hud_view)
    HudArea     hud_area;              // where it was drawn (a finger on a card: hud_view_finger_hold)
    StateWidget state_icons;           // PAUSED, REWINDING, PLAY, FAST FORWARD in the top right (state_widget.h)
    LevelWidget levels;                // VOLUME and ZOOM as they change (level_widget.h)
    bool        levels_game = false;   // a game ran last frame: when that changes the levels aren't the player's
};

// The window and the picture
void toggle_fullscreen(App* app);
void update_window(App* app);
void prepare_game_picture(App* app, UiView* view);

// Frame delay
void search_frame_delay_again(App* app);
bool stream_delay_overrides(const App* app);
bool frame_delay_can_search(const App* app);
void statistics_fingers_update(App* app);
void statistics_hotkey(App* app);
void frame_delay(App* app);

// Behind the windows: background, HUD, snow
uint32_t screen_color(const App* app, const RetroUiPalette* palette);
const AdjustPanel* adjust_panel_shown(const App* app);
bool adjust_panel_is_image(const App* app);
bool adjust_panel_room(const App* app, float* width, float* height);
uint32_t menu_backdrop(const App* app);
void hud_fill(App* app, UiView* view);
void snow_fill(App* app, UiView* view);

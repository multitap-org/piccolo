#pragma once

// STATISTICS: a card in a corner (POSITION) with what the last second of play
// looked like, so speed can be judged without guessing (Andrés, 2026-11-21,
// first test on a phone's browser; in levels since 2026-12-15; piccoletto's HUD
// card since 2026-12-18, piccolo-agents docs/mockups/piccoletto-hud, 16 to 21).
// A finger or the mouse drags it anywhere (Andrés, 2026-12-20), as the web page's.
// The button in its bottom left corner goes to the next level (Andrés, 2026-12-20).
//
//   FPS       59.7 FPS          core frames run in the last second
//   DETAILED  CORE 59.7 / 60.0  the same, against the core's own rate
//             SCREEN 120 HZ     loops (frames presented) in the last second
//             WORK 9.4 MS       the loop's own work per loop, on average
//                               (input, core, drawing; not the time spent
//                               waiting for the display)
//             RENDERER VULKAN   what draws
//   TIMING    a graph of the last second's frame times, AUDIO (queued sound
//             and its target), FRAME DELAY, and what went wrong in the last
//             second, only when it did: CAUGHT UP, MISSED, UNDERRUNS
//
// A slow core frame shows as CORE under its rate with WORK near or over the
// screen's period; a pacing problem shows as CORE under its rate with WORK low.
// Shown when the setting isn't OFF, or (DETAILED) with PICCOLO_SHOW_FPS=1 in
// the environment (the browser page's DEV channel sets it).
//
// fps_meter_card turns the numbers into the card's lines; fps_meter_draw draws
// them, and the web page gets the same lines (web_quick.cpp).

#include <cstdint>

#include "retro_ui_font.h"

// What the card shows (PICCOLO_STATISTICS_FPS / _DETAILED / _TIMING) and where.
enum class FpsMeterLevel
{
    fps,
    detailed,
    timing,
};

// Its place: shares (0..1) of the room the card's top left can move in, so it
// stays put when the card changes size or the window does. 0, 0: the top left
// corner; 1, 1: the bottom right one.
struct FpsMeterSpot
{
    float x = 0.0f;
    float y = 0.0f;
};

constexpr uint32_t FPS_METER_TIMES = 256;   // frame times kept: the last second's, up to 240 Hz

struct FpsMeter
{
    uint64_t second_start_ns = 0;   // where the current second began (0: not yet)
    uint32_t loops           = 0;   // counted in the current second
    uint32_t core_frames     = 0;
    uint64_t work_ns         = 0;
    // The last whole second, shown.
    double   core_fps    = 0.0;
    double   screen_hz   = 0.0;
    double   work_ms     = 0.0;
    uint32_t caught_up   = 0;
    uint32_t missed      = 0;
    uint32_t underruns   = 0;
    bool     has_numbers = false;
    // The totals where the current second began.
    uint64_t caught_up_from = 0;
    uint64_t missed_from    = 0;
    uint64_t underruns_from = 0;
    // From one loop's start to the next, a ring (times_next: the oldest once full).
    uint64_t loop_start_ns = 0;
    float    times_ms[FPS_METER_TIMES] = {};
    uint32_t times_next  = 0;
    uint32_t times_count = 0;
};

// One loop of the frontend.
struct FpsMeterLoop
{
    uint64_t now_ns      = 0;   // SDL_GetTicksNS(), at the end of the loop's work
    uint32_t core_frames = 0;   // run in it (more than one when a late loop caught up)
    uint64_t work_ns     = 0;   // the loop so far, its own work...
    uint64_t wait_ns     = 0;   // ... but for this: waiting for the display
    // Totals since the game started.
    uint64_t caught_up = 0;
    uint64_t missed    = 0;
    uint64_t underruns = 0;
};
void fps_meter_loop(FpsMeter* meter, const FpsMeterLoop* loop);

// Forgets what was counted (a game started or stopped, the meter was shown).
void fps_meter_reset(FpsMeter* meter);

// The words, in the app's language.
struct FpsMeterWords
{
    const char* core        = "CORE";
    const char* screen      = "SCREEN";
    const char* work        = "WORK";
    const char* renderer    = "RENDERER";
    const char* last_second = "THE LAST SECOND";
    const char* audio       = "AUDIO";
    const char* frame_delay = "FRAME DELAY";
    const char* caught_up   = "CAUGHT UP";
    const char* missed      = "MISSED";
    const char* underruns   = "UNDERRUNS";
    const char* automatic   = "AUTO";
    const char* searching   = "SEARCHING";
    const char* latency     = "LATENCY";
    const char* optimize = "OPTIMIZE";
};

// What the meter doesn't count itself.
struct FpsMeterFacts
{
    double   target_fps      = 0.0;     // the core's own rate
    const char* renderer     = nullptr; // what draws: "VULKAN", "OPENGL ES"...; null: no line
    double   period_ms       = 0.0;     // the time a frame has (fps_meter_period_ms); 0: unknown
    uint32_t audio_queued_ms = 0;
    uint32_t audio_target_ms = 0;
    bool     audio_automatic = false;
    uint32_t frame_delay_ms  = 0;
    bool     frame_delay_automatic = false;
    const char* latency_preset = nullptr;     // LATENCY's preset in use; null: no line
    bool     frame_delay_can_search = false;  // the card has OPTIMIZE's button
    bool     frame_delay_searching = false;   // AUTO hasn't found it yet: said in AUTO's place
};

enum class FpsMeterTone
{
    normal,
    warning,
    bad,
};

constexpr uint32_t FPS_METER_LINES = 10;
constexpr uint32_t FPS_METER_COLUMNS = 60;   // the graph's

struct FpsMeterLine
{
    const char*  label = "";
    char         text[32] = {};
    char         room[32] = {};   // the widest text to keep room for, so the card doesn't change size; empty: none
    FpsMeterTone tone = FpsMeterTone::normal;
};

struct FpsMeterCard
{
    char         title[24] = {};   // "59.7 FPS"
    FpsMeterLine lines[FPS_METER_LINES];
    uint32_t     line_count  = 0;
    uint32_t     graph_after = 0;   // the graph goes after this many lines
    uint32_t     columns     = 0;   // 0: no graph
    float        column_ms[FPS_METER_COLUMNS] = {};   // oldest first, each the longest frame in its part of the second
    double       period_ms   = 0.0;
    const char*  graph_label = "";
    bool         trouble     = false;   // a line isn't normal: the edge turns amber
    const char*  button      = nullptr; // a button under the lines (the mouse and fingers only); null: none
    bool         button_held = false;
    FpsMeterLevel level      = FpsMeterLevel::fps;   // the level button's lines: one, three or five
    bool         level_held  = false;
};

// Window pixels; no width: it wasn't drawn.
struct FpsMeterRect
{
    float x      = 0.0f;
    float y      = 0.0f;
    float width  = 0.0f;
    float height = 0.0f;
};

// Where the card and its parts went. `room`: where its top left can be, for
// dragging it. The buttons: the level's, always in its bottom left corner (the
// area a finger has for it: the whole corner), and OPTIMIZE.
struct FpsMeterPlaces
{
    FpsMeterRect card;
    FpsMeterRect room;
    FpsMeterRect level;
    FpsMeterRect search;
};

// The top of a card `card_height` tall at `spot_y` of `room` (its height
// the whole of it): the spot's line, raised only as far as the bottom needs.
float fps_meter_card_top(const FpsMeterRect* room, float spot_y, float card_height);

// The spot of a card whose top left is at (x, y), kept inside `room`.
FpsMeterSpot fps_meter_spot_at(const FpsMeterRect* room, float x, float y);

// The level after `level`, round and round: never OFF, which would take the button away.
FpsMeterLevel fps_meter_next_level(FpsMeterLevel level);

// How long a frame has, which WORK and the graph are judged against: one
// refresh while the loop follows the display (`vsync`); else the core's own
// frame, or the display's if that's longer. A 120 Hz phone playing at 60 was
// in amber with half of its time to spare (Andrés, 2026-12-20). 0: unknown.
double fps_meter_period_ms(bool vsync, double core_fps, double display_hz);

void fps_meter_card(const FpsMeter* meter, FpsMeterLevel level, const FpsMeterFacts* facts, const FpsMeterWords* words,
                    FpsMeterCard* card);

// A frame of `ms`, against the time it had: amber past 1.3 times, red past 2.5.
FpsMeterTone fps_meter_frame_tone(float ms, double period_ms);

// Draws the card at `spot` of a `display_width` x `display_height` screen;
// `top`: the height taken at the top (the menu bar), the card goes under
// it. `front`: over the windows (else behind them, and behind the touch pad).
// `places`: where it all went; whoever has the fingers presses them. In
// the theme's colors, but for what is wrong: amber and red in every theme.
void fps_meter_draw(const FpsMeterCard* card, const FpsMeterSpot* spot, RetroUiFont* pixel_font, int32_t scale,
                    float display_width, float display_height, float top, bool front, FpsMeterPlaces* places);

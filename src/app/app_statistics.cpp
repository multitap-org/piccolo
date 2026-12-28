// STATISTICS (SHOW FPS) over the game: its card's numbers, and its buttons,
// dragging and hotkey.

#include "app_statistics.h"

#include "app.h"

#include <cmath>
#include <cstdint>

#include "audio_output.h"
#include "core_session.h"
#include "fps_meter.h"
#include "frame_timing.h"
#include "onscreen_pad.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "settings.h"

#include "app_files.h"
#include "app_picture.h"

// STATISTICS' level; OFF is DETAILED, what PICCOLO_SHOW_FPS=1 shows then.
static FpsMeterLevel statistics_level(uint32_t statistics)
{
    switch (statistics)
    {
    case PICCOLO_STATISTICS_FPS:
        return FpsMeterLevel::fps;
    case PICCOLO_STATISTICS_TIMING:
        return FpsMeterLevel::timing;
    default:
        return FpsMeterLevel::detailed;
    }
}

// STATISTICS' card (fps_meter.h): the meter's numbers, the timing's and the sound's.
void app_statistics_card(const App* app, uint32_t statistics, FpsMeterCard* card)
{
    FpsMeterWords words = {};
    words.core = piccolo_text(&app->strings, Str::hud_core);
    words.screen = piccolo_text(&app->strings, Str::hud_screen);
    words.work = piccolo_text(&app->strings, Str::hud_work);
    words.renderer = piccolo_text(&app->strings, Str::hud_renderer);
    words.last_second = piccolo_text(&app->strings, Str::hud_last_second);
    words.audio = piccolo_text(&app->strings, Str::hud_audio);
    words.frame_delay = piccolo_text(&app->strings, Str::hud_frame_delay);
    words.searching = piccolo_text(&app->strings, Str::hud_searching);
    words.latency = piccolo_text(&app->strings, Str::hud_latency);
    words.optimize = piccolo_text(&app->strings, Str::frame_delay_optimize);
    words.caught_up = piccolo_text(&app->strings, Str::hud_caught_up);
    words.missed = piccolo_text(&app->strings, Str::hud_missed);
    words.underruns = piccolo_text(&app->strings, Str::hud_underruns);
    words.automatic = piccolo_text(&app->strings, Str::value_latency_auto);
    FpsMeterFacts facts = {};
    facts.renderer = app->shell.api == GpuApi::vulkan ? "VULKAN" : (PICCOLO_BROWSER ? "WEBGL" : "OPENGL ES");   // (names: not translated)
    if (!PICCOLO_BROWSER)   // (the browser waits for the screen its own way: no LATENCY settings there)
    {
        uint32_t preset = piccolo_settings_latency_preset(&app->settings, SettingLayer::game);
        facts.latency_preset = piccolo_text(&app->strings, piccolo_settings_latency_preset_name(preset));
    }
    const CoreSession* session = &app->session;
    facts.target_fps = core_session_target_fps(session);
    facts.period_ms = fps_meter_period_ms(session->timing.effective == TimingMode::vsync, session->host->av_info.timing.fps,
                                          session->timing.display_hz);
    facts.audio_queued_ms = audio_output_level_ms(&session->audio);
    facts.audio_target_ms = static_cast<uint32_t>(session->audio.rate.target_ms);
    facts.audio_automatic = session->audio.rate.automatic;
    facts.frame_delay_ms = app->picture.frame_delay_ms;
    facts.frame_delay_automatic = settings_get_bool(&app->settings, PICCOLO_LATENCY_FRAME_DELAY_AUTO);
    const AutoFrameDelay* auto_delay = &app->picture.auto_delay;
    facts.frame_delay_can_search = frame_delay_can_search(app);
    facts.frame_delay_searching = facts.frame_delay_can_search && auto_delay->started && !auto_delay->locked;
    fps_meter_card(&app->picture.fps_meter, statistics_level(statistics), &facts, &words, card);
}

// A finger (the mouse too) on one of STATISTICS' buttons, its own from when it goes down there (`owner`);
// `held` while it stays on it. True when it comes up still on it. The touch pad's parts are drawn over the card, so
// where they meet the finger is the pad's.
static bool statistics_button_pressed(OnscreenPad* pad, const FpsMeterRect* button, const char* owner, bool* held)
{
    TouchFingers* fingers = &pad->fingers;
    bool pressed = false;
    for (int32_t i = 0; i < fingers->count; i++)
    {
        TouchFinger* finger = &fingers->fingers[i];
        bool on_it = finger->x >= button->x && finger->x < button->x + button->width && finger->y >= button->y &&
                     finger->y < button->y + button->height;
        if (on_it && finger->began && finger->owner == nullptr && !onscreen_pad_has(pad, finger->x, finger->y))
        {
            finger->owner = owner;
        }
        if (finger->owner != owner || !on_it)
        {
            continue;
        }
        *held = *held || !finger->lifted;
        pressed = pressed || finger->lifted;
    }
    return pressed;
}

// Kept as SETTINGS would.
static void set_statistics(App* app, uint32_t statistics)
{
    settings_set_enum(&app->settings, SettingLayer::global, PICCOLO_STATISTICS, statistics);
    save_settings(app);
}

static uint32_t statistics_of(FpsMeterLevel level)
{
    switch (level)
    {
    case FpsMeterLevel::fps:
        return PICCOLO_STATISTICS_FPS;
    case FpsMeterLevel::detailed:
        return PICCOLO_STATISTICS_DETAILED;
    case FpsMeterLevel::timing:
        return PICCOLO_STATISTICS_TIMING;
    }
    return PICCOLO_STATISTICS_FPS;
}

// The level's button: the next level, never OFF (it would take the button away).
static void statistics_next_level(App* app)
{
    set_statistics(app, statistics_of(fps_meter_next_level(statistics_level(piccolo_settings_statistics(&app->settings)))));
}

// The hotkey (F10): OFF, FPS, DETAILED, TIMING and OFF again (Andrés, 2026-12-20: "el hotkey sí tiene off").
void statistics_hotkey(App* app)
{
    uint32_t statistics = piccolo_settings_statistics(&app->settings);
    set_statistics(app, statistics >= PICCOLO_STATISTICS_TIMING ? PICCOLO_STATISTICS_OFF : statistics + 1);
}

bool statistics_shown(const App* app)
{
    return piccolo_settings_statistics(&app->settings) != PICCOLO_STATISTICS_OFF;
}

// The overlay's square, the GAME menu and the QUICK MENU: OFF, or the level it had (FPS, whose
// card has the level's button, before any).
void statistics_toggle(App* app)
{
    uint32_t statistics = piccolo_settings_statistics(&app->settings);
    if (statistics_shown(app))
    {
        app->picture.fps_last_level = statistics;
        set_statistics(app, PICCOLO_STATISTICS_OFF);
        return;
    }
    set_statistics(app, app->picture.fps_last_level);
}

constexpr float STATISTICS_DRAG_FROM = 3.0f;   // retro pixels a finger moves before the card follows (else a tap)

// A finger that goes down on the card, off its buttons, has it until it comes up: the game doesn't get it. Let go
// after moving, the card stays there (POSITION becomes CUSTOM).
static void statistics_drag_update(App* app)
{
    static const char* const CARD_OWNER = "statistics card";
    OnscreenPad* pad = &app->input_state.onscreen_pad;
    StatisticsDrag* drag = &app->picture.fps_drag;
    const FpsMeterRect* card = &app->picture.fps_places.card;
    TouchFinger* holder = nullptr;
    for (int32_t i = 0; i < pad->fingers.count && holder == nullptr; i++)
    {
        TouchFinger* finger = &pad->fingers.fingers[i];
        bool on_it = finger->x >= card->x && finger->x < card->x + card->width && finger->y >= card->y &&
                     finger->y < card->y + card->height;
        if (on_it && finger->began && finger->owner == nullptr && !onscreen_pad_has(pad, finger->x, finger->y))
        {
            finger->owner = CARD_OWNER;
            *drag = StatisticsDrag{};
            drag->grab_x = finger->x - card->x;
            drag->grab_y = finger->y - card->y;
            drag->start_x = finger->x;
            drag->start_y = finger->y;
        }
        holder = finger->owner == CARD_OWNER ? finger : nullptr;
    }
    drag->held = holder != nullptr;
    if (holder != nullptr)
    {
        float tap = STATISTICS_DRAG_FROM * static_cast<float>(app->hud_scale > 0 ? app->hud_scale : 1);
        drag->moving = drag->moving || std::fabs(holder->x - drag->start_x) > tap || std::fabs(holder->y - drag->start_y) > tap;
        if (drag->moving)
        {
            drag->spot = fps_meter_spot_at(&app->picture.fps_places.room, holder->x - drag->grab_x, holder->y - drag->grab_y);
        }
        if (!holder->lifted)
        {
            return;
        }
    }
    if (drag->moving)   // (also a finger gone without a lift seen: where it was)
    {
        piccolo_settings_set_statistics_spot(&app->settings, app->ui_display_height > app->ui_display_width, drag->spot.x, drag->spot.y);
        save_settings(app);
        drag->moving = false;
    }
}

// STATISTICS' card and its buttons, the level's and OPTIMIZE, for the mouse and fingers only (Andrés, 2026-12-19): no button
// of a controller gets to them. Over the game, before the touch pad sees the fingers.
void statistics_fingers_update(App* app)
{
    static const char* const SEARCH_OWNER = "statistics search";
    static const char* const LEVEL_OWNER = "statistics level";
    AppPicture* picture = &app->picture;
    OnscreenPad* pad = &app->input_state.onscreen_pad;
    picture->fps_search_held = false;
    picture->fps_level_held = false;
    if (statistics_button_pressed(pad, &picture->fps_places.level, LEVEL_OWNER, &picture->fps_level_held))
    {
        statistics_next_level(app);
    }
    if (statistics_button_pressed(pad, &picture->fps_places.search, SEARCH_OWNER, &picture->fps_search_held) &&
        frame_delay_can_search(app))
    {
        search_frame_delay_again(app);
    }
    statistics_drag_update(app);
}

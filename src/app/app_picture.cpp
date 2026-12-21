// The game's picture and its timing: the window, the viewport, the frame
// delay, and what is drawn behind the windows (background, HUD, snow).

#include "app_picture.h"
#include "input_window.h"

#include "app.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

#include "app_loop.h"
#include "adjust_panel.h"
#include "core_session.h"
#include "debug_preview.h"
#include "dvr_widget.h"
#include "frame_timing.h"
#include "guest_window.h"
#include "message_widget.h"
#include "net_stream.h"
#include "pair_window.h"
#include "pairing.h"
#include "piccolo_settings.h"
#include "piccolo_window.h"
#include "remap_widget.h"
#include "retro_ui.h"   // retro_ui_bottom_reserved
#include "screen_effect_params.h"
#include "screen_effects.h"
#include "app_vhs.h"
#include "settings.h"
#include "side_panel.h"   // SIDE_PANEL_GUIDE
#include "settings_file.h"
#include "ui_mode.h"
#include "ui_toolkit.h"
#include "viewport.h"

#include "app_files.h"
#include "app_input.h"   // app_hud_touch
#include "app_game.h"
#include "app_pair.h"
#include "app_shaders.h"
#include "app_share.h"
#include "app_ui.h"
#include "app_ui_modes.h"

// --- The window and the picture ---------------------------------------------

// F11 / Alt+Enter: the global fullscreen setting, saved on exit. Not on
// KMS/DRM: always full screen there (piccolo_window_kms_drm).
void toggle_fullscreen(App* app)
{
    if (piccolo_window_kms_drm())
    {
        return;
    }
    bool fullscreen = settings_get_bool(&app->settings, PICCOLO_DISPLAY_FULLSCREEN);
    settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_DISPLAY_FULLSCREEN, !fullscreen);
}

// The running game's picture for the dynamic window mode: the core's base
// size (what it normally shows) with the Picture settings. False when no
// game runs.
static bool game_picture(const App* app, ViewportInput* picture)
{
    if (!game_running(app))
    {
        return false;
    }
    const retro_game_geometry* geometry = &app->session.host->av_info.geometry;
    if (geometry->base_width == 0 || geometry->base_height == 0)
    {
        return false;
    }
    *picture = ViewportInput{};
    picture->frame_width = geometry->base_width;
    picture->frame_height = geometry->base_height;
    picture->core_aspect = static_cast<double>(geometry->aspect_ratio);
    piccolo_settings_viewport(&app->settings, picture);
    return true;
}

void update_window(App* app)
{
    ViewportInput picture = {};
    bool has_picture = game_picture(app, &picture);
    if (!app_loop_window_follows_page())
    {
        piccolo_window_apply(&app->window, app->shell.window, &app->settings, has_picture ? &picture : nullptr);
    }
}

// IMAGE SETTINGS or PARAMETERS (adjust_panel.h): the one drawn, its own or the
// preview's (nullptr: none).
const AdjustPanel* adjust_panel_shown(const App* app)
{
    const DebugPreviews* previews = &app->debug.debug_previews;
    if (debug_preview_shows_panel(previews))
    {
        return debug_preview_shows_image(previews) ? &previews->image : &previews->params.panel;
    }
    const SettingsWindow* settings = &app->settings_state.settings_window;
    return settings->image_open ? &settings->image : app->modes.params.open ? &app->modes.params.panel : nullptr;
}

bool adjust_panel_is_image(const App* app)
{
    const AdjustPanel* panel = adjust_panel_shown(app);
    return panel == &app->settings_state.settings_window.image || panel == &app->debug.debug_previews.image;
}

// The game's room beside it, window pixels. False: no game, or no panel.
bool adjust_panel_room(const App* app, float* width, float* height)
{
    if (adjust_panel_shown(app) == nullptr || !game_running(app))
    {
        return false;
    }
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    adjust_panel_game_area(screen_width, screen_height - retro_ui_bottom_reserved(),
                           static_cast<float>(app->session.host->av_info.geometry.aspect_ratio), width, height);
    return true;
}

// The panels that leave the game seen: where it goes, over piccolo_settings_viewport's.
// The phone's DVR: upright the top, full width; sideways the left, at its top.
// IMAGE SETTINGS and PARAMETERS: the same sides, sideways centered up and down;
// PARAMETERS keeps its size (a CRT shader depends on it), the panel over it.
static bool beside_panel(const App* app, float screen_width, float screen_height, ViewportInput* input, ViewportAnchor* anchor)
{
    float aspect = static_cast<float>(input->core_aspect);
    float width = 0.0f;
    float height = 0.0f;
    bool same_size = false;
    *anchor = ViewportAnchor::top;
    if (!app->phone_ui || !dvr_widget_phone_game_area(&app->game.dvr, &app->game.rewind, screen_width, screen_height, app->ui_scale,
                                                      aspect, &width, &height))
    {
        const AdjustPanel* panel = adjust_panel_shown(app);
        if (!adjust_panel_room(app, &width, &height) || adjust_panel_hidden(panel))
        {
            return false;   // (HIDE held: the whole screen, the split in its middle)
        }
        same_size = !adjust_panel_is_image(app);
        if (screen_width >= screen_height)
        {
            *anchor = same_size ? ViewportAnchor::left : ViewportAnchor::center;
        }
    }
    if (!same_size)
    {
        input->window_width = static_cast<uint32_t>(width);
        input->window_height = static_cast<uint32_t>(height);
    }
    return true;
}

// The game's picture for this frame: placed, its shaders and screen effect
// set, and what the game view widget shows (view->game_image), behind every
// window. The cursors learn where it is.
void prepare_game_picture(App* app, UiView* view)
{
    CoreSession* session = &app->session;
    video_output_skip(&app->picture.video);
    app->input.view_width = 0.0f;   // (until it is drawn)
    view->view_count = 0;
    view->vhs_words_count = 0;
    app_views_update_status(app);
    app->picture.shown_aspect = 0.0;
    if (!game_running(app) || !session->texture.has_content || session->texture.ui_texture == 0)
    {
        video_output_free_views(&app->picture.video, &app->shaders.library, &app->shell, 0);
        return;
    }
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    ViewportInput input = {};
    input.frame_width = session->texture.content_width;
    input.frame_height = session->texture.content_height;
    input.core_aspect = static_cast<double>(session->host->av_info.geometry.aspect_ratio);
    input.window_width = static_cast<uint32_t>(screen_width);
    input.window_height = static_cast<uint32_t>(screen_height);
    if (app->input_state.onscreen_pad.below)
    {
        // Upright with the touch gamepad under it: the picture keeps the top.
        input.window_height = static_cast<uint32_t>(app->input_state.onscreen_pad.picture_height);
    }
    float strip = app->phone_ui ? 0.0f : dvr_widget_strip_height(&app->game.dvr, &app->game.rewind, app->ui_scale);
    if (strip > 0.0f && static_cast<float>(input.window_height) > strip)
    {
        // The DVR's strip at the bottom: the game shrinks into the space above.
        input.window_height -= static_cast<uint32_t>(strip);
    }
    ViewportAnchor anchor = ViewportAnchor::center;
    bool beside = beside_panel(app, screen_width, screen_height, &input, &anchor);
    piccolo_settings_viewport(&app->settings, &input);
    if (beside)
    {
        input.anchor = anchor;
    }
    // A phone held upright: the picture always at the top, centered, menu up
    // or not (Andrés, 2026-11-25: opening the menu hid the pad and the picture
    // moved to the middle; the top left corner looked lost).
    if (app->phone_ui && screen_height > screen_width)
    {
        input.anchor = ViewportAnchor::top;
    }

    // The stages first: the single picture and each view use them.
    update_shader_stages(app, input.filter, false);

    // A game whose views piccolo lays out (a DS's screens): one image per view, each through its
    // own chain; the cursors live on the whole area and find their view (app_views_cursor).
    app_vhs_update(app, SDL_GetTicks());   // REWIND, FAST FORWARD: on the picture or on every view
    app_second_views(app);   // the link cable's consoles, when they show
    if (app_views_prepare(app, &input, view))
    {
        app->input.view_x = 0.0f;
        app->input.view_y = 0.0f;
        app->input.view_width = static_cast<float>(input.window_width);
        app->input.view_height = static_cast<float>(input.window_height);
        app->picture.view_frame[0] = input.frame_width;
        app->picture.view_frame[1] = input.frame_height;
        app->picture.shown_aspect = static_cast<double>(input.window_width) / static_cast<double>(input.window_height);
        app_vhs_fill_words(app, view);
        return;
    }

    // ALTERNATE held (or ORIGINAL's button) in IMAGE SETTINGS or PARAMETERS:
    // the left half before the changes (Andrés, 2026-12-04): IMAGE SETTINGS'
    // the plain game, PARAMETERS' the preset at its own values. PARAMETERS
    // keeps its second chain while it's open (the next hold starts at once).
    const AdjustPanel* panel = adjust_panel_shown(app);
    bool image = panel != nullptr && adjust_panel_is_image(app);
    // Always while it's open (Andrés, 2026-12-17); HIDE held only takes the panel away.
    VideoCompare compare = VideoCompare::none;
    if (panel != nullptr)
    {
        compare = image ? VideoCompare::preset : VideoCompare::defaults;   // IMAGE SETTINGS: the shader still on
    }
    video_output_set_compare(&app->picture.video, &app->shaders.library, &app->shell, compare, panel != nullptr && !image);

    // This frame's screen effect (the DVR's PLAY FROM HERE starts SNAP).
    ScreenEffectParams effect = {};
    app->screenshots.screen_effects.snap_on = settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_REWIND);
    app->screenshots.screen_effects.shutter_on = settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_SCREENSHOT);
    screen_effects_update(&app->screenshots.screen_effects, app->game.played_from_ms, SDL_GetTicks(),
                          settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS), &effect);
    video_output_set_effect(&app->picture.video, &effect);
    video_output_set_vhs(&app->picture.video, &app->vhs.params);

    ViewportResult viewport = {};
    bool shown = false;
    if (viewport_compute(&input, &viewport))
    {
        shown = video_output_prepare(&app->picture.video, &app->shell, &session->texture, &viewport);
    }
    if (shown)
    {
        // Where the cursors live (window pixels), and the part of the frame it shows.
        app->input.view_x = static_cast<float>(viewport.x);
        app->input.view_y = static_cast<float>(viewport.y);
        app->input.view_width = static_cast<float>(viewport.width);
        app->input.view_height = static_cast<float>(viewport.height);
        app->picture.view_source[0] = viewport.source_x;
        app->picture.view_source[1] = viewport.source_y;
        app->picture.view_source[2] = viewport.source_width;
        app->picture.view_source[3] = viewport.source_height;
        app->picture.view_frame[0] = input.frame_width;
        app->picture.view_frame[1] = input.frame_height;
        if (viewport.height > 0)
        {
            app->picture.shown_aspect = static_cast<double>(viewport.width) / static_cast<double>(viewport.height);
        }
        // The game view widget: behind every window, menu bar included.
        view->game_shown = video_output_shown_image(&app->picture.video, &session->texture, 0.0f, 0.0f, &view->game_image);
        view->compare_shown =
            video_output_compare_image(&app->picture.video, &session->texture, 0.0f, 0.0f, &view->compare_image);
        app_vhs_fill_words(app, view);
    }
}

// --- Frame delay ------------------------------------------------------------

static void forget_saved_delay(App* app)
{
    if (app->game.core_name[0] != '\0' &&
        settings_file_remove(&app->files.frame_delay_saved, frame_delay_section(app).c_str(), "delay_ms"))
    {
        save_frame_delay_file(app);
    }
}

// FRAME DELAY MARGIN: what AUTO leaves free under the longest delay that works.
static uint32_t frame_delay_margin_ms(const App* app)
{
    int32_t margin_ms = settings_get_int(&app->settings, PICCOLO_LATENCY_FRAME_DELAY_MARGIN);
    return static_cast<uint32_t>(margin_ms > 0 ? margin_ms : 0);
}

// What a delay is found with: the renderer and the shader preset, and the margin. One found with others says little
// about these (Andrés, 2026-12-19). What else changes the load (the window's size, a heavier scene) AUTO
// notices by itself when frames go missing.
static void delay_drawn_with(const App* app, char* text, size_t size)
{
    const char* preset = settings_get_text(&app->settings, PICCOLO_VIDEO_SHADER_PRESET);
    std::snprintf(text, size, "%s, margin %u, %s", app->shell.api == GpuApi::vulkan ? "vulkan" : "gl",
                  frame_delay_margin_ms(app), preset[0] != '\0' ? preset : "no shader");
}

// OPTIMIZE: forget this game's delay and start the search over.
void search_frame_delay_again(App* app)
{
    forget_saved_delay(app);
    auto_frame_delay_reset(&app->picture.auto_delay);
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Frame delay: searching again (automatic)");
}

// Does a streaming device's tuning decide the frame delay now (not "host")?
bool stream_delay_overrides(const App* app)
{
    return app->remote.stream_tuning_on && app->remote.stream_tuning.delay != NetStreamDelay::host;
}

// AUTO FRAME DELAY searches, or has found, this game's delay: OPTIMIZE does something.
bool frame_delay_can_search(const App* app)
{
    return game_running(app) && settings_get_bool(&app->settings, PICCOLO_LATENCY_FRAME_DELAY_AUTO) &&
           settings_get_bool(&app->settings, PICCOLO_LATENCY_WAIT_FOR_PRESENT) &&
           app->session.timing.effective == TimingMode::vsync && !stream_delay_overrides(app);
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
    if (app_statistics_preview(app))
    {
        return;   // MENU > DEBUG's: always TIMING
    }
    set_statistics(app, statistics_of(fps_meter_next_level(app_statistics_level(piccolo_settings_statistics(&app->settings)))));
}

// The hotkey (F6): OFF, FPS, DETAILED, TIMING and OFF again (Andrés, 2026-12-20: "el hotkey sí tiene off").
void statistics_hotkey(App* app)
{
    uint32_t statistics = piccolo_settings_statistics(&app->settings);
    set_statistics(app, statistics >= PICCOLO_STATISTICS_TIMING ? PICCOLO_STATISTICS_OFF : statistics + 1);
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

// The frame delay a streaming device asked for (stream_tuning): OFF, N ms or
// AUTO with its own search. Only in memory: nothing is saved, and the game's
// local AUTO isn't fed (its step starts over, as for a pause).
static void stream_frame_delay(App* app)
{
    auto_frame_delay_interrupt(&app->picture.auto_delay);
    app->picture.frame_delay_ms = 0;
    bool applies = game_running(app) && !app->session.paused && !core_session_fast_forwarding(&app->session) &&
                   app->session.timing.effective == TimingMode::vsync &&
                   app->remote.stream_tuning.delay != NetStreamDelay::off;
    if (!applies)
    {
        app->remote.stream_delay_last_ns = 0;
        auto_frame_delay_interrupt(&app->remote.stream_auto_delay);
        return;
    }
    uint32_t use = app->remote.stream_tuning.delay_ms;
    if (app->remote.stream_tuning.delay == NetStreamDelay::automatic)
    {
        // The player is on the phone: focus doesn't matter here, the menu does.
        if (app->ui_derived.frame_delay_interrupt)
        {
            auto_frame_delay_interrupt(&app->remote.stream_auto_delay);
        }
        uint64_t now = SDL_GetTicksNS();
        double elapsed =
            app->remote.stream_delay_last_ns > 0 ? static_cast<double>(now - app->remote.stream_delay_last_ns) / 1e9 : 0.0;
        app->remote.stream_delay_last_ns = now;
        use = auto_frame_delay_update(&app->remote.stream_auto_delay, app->session.timing.missed, elapsed,
                                      auto_frame_delay_max_ms(app->session.timing.display_hz), frame_delay_margin_ms(app));
    }
    app->picture.frame_delay_ms = use;
    if (use > 0)
    {
        SDL_DelayPrecise(static_cast<Uint64>(use) * 1000000u);
    }
}

// Low latency: in Vsync timing the loop is paced by the display, so waiting
// a few ms here (right after presenting) moves the next input read and core
// frame closer to the next refresh. Only after waiting for present: without
// it the loop blocks in acquire later, after the input read, and a delay here
// only adds latency (the setting is greyed out then).
// FRAME DELAY, or with AUTO FRAME DELAY the delay it is finding or found for
// this game (frame_delay.h). AUTO watches this loop's missed refresh
// (frame_timing) while nothing else is going on: the menu, a pause, fast
// forward or another window having focus start its step over.
void frame_delay(App* app)
{
    if (stream_delay_overrides(app))
    {
        stream_frame_delay(app);
        return;
    }
    bool automatic = settings_get_bool(&app->settings, PICCOLO_LATENCY_FRAME_DELAY_AUTO);
    int32_t manual_ms = settings_get_int(&app->settings, PICCOLO_LATENCY_FRAME_DELAY);
    bool waits = settings_get_bool(&app->settings, PICCOLO_LATENCY_WAIT_FOR_PRESENT);
    app->picture.frame_delay_ms = 0;
    // Not while fast-forwarding: the delay would eat the time fast forward runs
    // extra frames in, and those loops say nothing about this game's pacing
    // (AUTO's step starts over, like a pause; the delay comes back after).
    bool applies = waits && game_running(app) && !app->session.paused &&
                   !core_session_fast_forwarding(&app->session) &&
                   app->session.timing.effective == TimingMode::vsync && (automatic || manual_ms > 0);
    if (!applies)
    {
        app->picture.delay_last_ns = 0;
        auto_frame_delay_interrupt(&app->picture.auto_delay);
        return;
    }
    uint32_t use = static_cast<uint32_t>(manual_ms > 0 ? manual_ms : 0);
    if (automatic)
    {
        if (app->ui_derived.frame_delay_interrupt || !app->window_focused)
        {
            auto_frame_delay_interrupt(&app->picture.auto_delay);
        }
        uint64_t now = SDL_GetTicksNS();
        double elapsed = app->picture.delay_last_ns > 0 ? static_cast<double>(now - app->picture.delay_last_ns) / 1e9 : 0.0;
        app->picture.delay_last_ns = now;
        char drawn_with[sizeof(app->picture.delay_found_with)] = {};
        delay_drawn_with(app, drawn_with, sizeof(drawn_with));
        if (app->picture.auto_delay.started && std::strcmp(drawn_with, app->picture.delay_found_with) != 0)
        {
            search_frame_delay_again(app);
        }
        if (!app->picture.auto_delay.started)
        {
            std::snprintf(app->picture.delay_found_with, sizeof(app->picture.delay_found_with), "%s", drawn_with);
        }
        if (!app->picture.auto_delay.started && app->game.core_name[0] != '\0')
        {
            // Found before for this game, drawn the same way: locked at it from the start.
            std::string section = frame_delay_section(app);
            const char* saved = settings_file_get(&app->files.frame_delay_saved, section.c_str(), "delay_ms");
            const char* with = settings_file_get(&app->files.frame_delay_saved, section.c_str(), "found_with");
            bool same = with != nullptr && std::strcmp(with, drawn_with) == 0;
            long ms = saved != nullptr && same ? std::strtol(saved, nullptr, 10) : -1;
            if (ms > 0 && ms <= 1000)   // (0, kept by versions before 2026-12-20: it searches)
            {
                auto_frame_delay_restore(&app->picture.auto_delay, static_cast<uint32_t>(ms));
                SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Frame delay: %ld ms, found before for this game (automatic)", ms);
            }
        }
        bool started = app->picture.auto_delay.started;
        uint32_t before = app->picture.auto_delay.delay_ms;
        bool was_locked = app->picture.auto_delay.locked;
        bool was_aside = app->picture.auto_delay.aside;
        bool was_kept = auto_frame_delay_worth_keeping(&app->picture.auto_delay);
        uint32_t found_before = app->picture.auto_delay.found_ms;
        use = auto_frame_delay_update(&app->picture.auto_delay, app->session.timing.missed, elapsed,
                                      auto_frame_delay_max_ms(app->session.timing.display_hz), frame_delay_margin_ms(app));
        if (!started)
        {
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Frame delay: searching from %u ms (automatic)", use);
        }
        else if (use != before)
        {
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Frame delay: %u -> %u ms (automatic)", before, use);
        }
        if (was_locked && !app->picture.auto_delay.locked)
        {
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Frame delay: %s, searching again (automatic)",
                        found_before == 0 ? "0 ms goes well" : "frames keep going missing");
        }
        if (app->picture.auto_delay.aside && !was_aside)
        {
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Frame delay: frames keep going missing, 0 ms until it passes (automatic)");
        }
        uint32_t found = app->picture.auto_delay.found_ms;
        if (app->picture.auto_delay.locked && (!was_locked || found != found_before))
        {
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Frame delay: locked at %u ms", found);
        }
        if (auto_frame_delay_worth_keeping(&app->picture.auto_delay) && (!was_kept || found != found_before))
        {
            if (app->game.core_name[0] != '\0')
            {
                char number[16] = {};
                std::snprintf(number, sizeof(number), "%u", found);
                std::string section = frame_delay_section(app);
                settings_file_set(&app->files.frame_delay_saved, section.c_str(), "delay_ms", number);
                settings_file_set(&app->files.frame_delay_saved, section.c_str(), "found_with", drawn_with);
                save_frame_delay_file(app);
            }
        }
    }
    app->picture.frame_delay_ms = use;
    if (use > 0)
    {
        SDL_DelayPrecise(static_cast<Uint64>(use) * 1000000u);
    }
}

// --- Behind the windows: background, HUD, snow ------------------------------

// `color` at `percent` over black: opaque, as it looks over a game's borders.
static uint32_t color_over_black(uint32_t color, uint32_t percent)
{
    uint32_t opacity = percent > 100 ? 100 : percent;
    uint32_t red = ((color >> 16) & 0xFFu) * opacity / 100u;
    uint32_t green = ((color >> 8) & 0xFFu) * opacity / 100u;
    uint32_t blue = (color & 0xFFu) * opacity / 100u;
    return 0xFF000000u | (red << 16) | (green << 8) | blue;
}

// The screen's own color, behind the game and everything else (the only
// background: nothing else fills the space the picture leaves empty):
//   - The touch gamepad shows: the theme's PAD BACKGROUND at BACKGROUND
//     OPACITY. Here and not drawn with the pad, whose layer is over
//     STATISTICS and the HUD's cards: it covered them (Andrés, 2026-12-19).
//   - A game: black (the menu's backdrop covers it in BACKGROUND at its
//     transparency).
//   - No game: the same color that makes over black, so the menu bar stands
//     out as it does over a game (Andrés, testing round 3).
// After the frame's UI: the pad is placed and EDIT LAYOUT's sliders applied.
uint32_t screen_color(const App* app, const RetroUiPalette* palette)
{
    if (app->input_state.onscreen_pad.shown)
    {
        PadLook look = onscreen_pad_look(&app->settings);
        return color_over_black(palette->pad_background, static_cast<uint32_t>(look.background * 100.0f + 0.5f));
    }
    if (game_running(app))
    {
        return 0xFF000000u;
    }
    uint32_t transparency = palette->background_transparency > 100 ? 100 : palette->background_transparency;
    return color_over_black(palette->background, 100u - transparency);
}

// INTERFACE > BACKGROUND TRANSPARENCY: while the menu or any window is up
// (DEVICES too), the whole screen is covered by the theme's BACKGROUND
// color, with that much of what's behind showing through, behind every
// window (the menu bar stays on top of it): the UI reads well over any
// picture, in the theme's color (Andrés, testing round 3: black looked like
// the background had gone). One backdrop for everything (testing round 1):
// with or without a game, and also for the windows that open over the game
// itself (a pairing request, PAIR, REMOTE PLAY), but never under the DVR.
// Widgets and modals don't dim the screen themselves. ARGB; alpha 0 for none.
uint32_t menu_backdrop(const App* app)
{
    if (rewind_measuring(app))
    {
        return 0;   // MEASURE AGAIN: the game alone
    }
    RetroUiPalette palette = {};
    piccolo_settings_palette(&app->settings, &palette);
    uint32_t transparency = palette.background_transparency > 100 ? 100 : palette.background_transparency;
    // (Not DEBUG: it's watched while playing.)
    bool window_over_game = (app->share.pairing.offer.request && !pair_request_in_game(app));
    // (No game: the screen is that color already, screen_color.)
    if ((!ui_is_up(app) && !window_over_game) || transparency >= 100 || !game_running(app))
    {
        return 0;
    }
    // The DVR is about the game's picture: never dimmed under it (Andrés,
    // 2026-11-25: "the game darkens a lot on DVR"), on every platform; nor
    // beside IMAGE SETTINGS and PARAMETERS.
    float width = 0.0f;
    float height = 0.0f;
    // A full-screen widget covers the game itself, always at 90 % (Andrés, r2a058): no second dimming.
    if (ui_top(&app->ui) == UiLayer::dvr || ui_top(&app->ui) == UiLayer::remapper || adjust_panel_room(app, &width, &height))
    {
        return 0;
    }
    uint32_t alpha = (100u - transparency) * 255u / 100u;
    return (alpha << 24) | (palette.background & 0xFFFFFFu);
}

// The HUD widgets' state icons and notification cards (retroui's hud_view),
// behind every window. The cards stand above the DVR's strip while it's open.
void hud_fill(App* app, UiView* view)
{
    uint64_t now_ms = SDL_GetTicks();
    hud_view_clear(&app->picture.hud);
    StateFacts facts = {};
    facts.paused = game_running(app) && app->session.paused;
    // (REWIND and FAST FORWARD: the VHS look's words say it, when they show.)
    bool words = app->vhs.effect.mode != VhsMode::none && app->vhs.test == VhsMode::none;
    facts.rewinding = app->game.dvr.rewinding && !words;   // (not the DVR: its strip says it)
    uint64_t measure_left = 0;
    if (app->game.measure_until_ms > now_ms)
    {
        measure_left = app->game.measure_until_ms - now_ms;
    }
    facts.no_input_ms = measure_left;
    facts.fast_forwarding = game_running(app) && core_session_fast_forwarding(&app->session) && !words;
    facts.played_from_ms = app->game.played_from_ms;
    facts.resumed_ms = app->game.resumed_ms;
    // TEST: trying a remap; its key held (the ring) goes back (Andrés, 2026-12-17).
    char test_key[12] = {};
    if (app->input_state.remap_trip && game_running(app) && ui_top(&app->ui) == UiLayer::none)
    {
        input_window_action_label(&app->input, &app->input_state.input_sdl, &app->files.layouts, app->input_state.remapper.controller,
                                  InputAction::hotkey_remap, test_key, sizeof(test_key));
        facts.test_key = test_key[0] != '\0' ? test_key : "START";
    }
    state_widget_add_hud(&app->picture.state_icons, &facts, &app->picture.hud, now_ms);
    dvr_widget_add_hud(&app->game.dvr, &app->picture.hud, now_ms);
    state_widget_add_measure_card(&app->strings, measure_left, REWIND_MEASURE_MS, &app->picture.hud);
    remap_widget_add_hud(&app->input_state.remap_prompt, &app->input, &app->input_state.input_sdl, &app->files.layouts, &app->strings,
                         app_hud_touch(app), &app->picture.hud, now_ms);
    app_link_ui_add_hud(app, &app->picture.hud, now_ms);
    guest_window_add_hud(&app->guest.session, &app->strings, &app->picture.hud, now_ms);
    pair_window_add_hud(&app->share.pair_window, &app->share.pairing, &app->strings, pair_request_in_game(app), app_hud_touch(app),
                        &app->picture.hud, now_ms);
    debug_preview_add_hud(&app->debug.debug_previews, &app->strings, &app->picture.hud, now_ms);
    // VOLUME and ZOOM show when they change, whoever changed them; a game
    // starting or ending brings its own settings in, which isn't a change.
    LevelValues levels = {};
    levels.volume = settings_get_int(&app->settings, PICCOLO_AUDIO_VOLUME);
    levels.muted = settings_get_bool(&app->settings, PICCOLO_AUDIO_MUTE);
    levels.zoom = piccolo_settings_ui_size_offset(&app->settings);
    levels.zoom_labels = &app->ui_size_labels;
    if (app->picture.levels_game != game_running(app))
    {
        level_widget_rebase(&app->picture.levels);
        app->picture.levels_game = game_running(app);
    }
    level_widget_watch(&app->picture.levels, &levels, now_ms);
    level_widget_add_hud(&app->picture.levels, &levels, &app->strings, &app->picture.hud, now_ms);
    app_views_add_hud(app, &app->picture.hud, now_ms);
    message_widget_add_hud(&app->game.messages, &app->picture.hud, now_ms);

    float block = static_cast<float>(app->hud_scale > 0 ? app->hud_scale : 1);   // HUD SIZE's
    HudArea area = {};
    area.right = view->screen_width / block;
    area.top = 0.0f;
    area.bottom = view->screen_height / block - HUD_VIEW_MARGIN;
    // QUICK MENU covers the right of the screen: the cards go beside it, or
    // over it when there's no room there (a phone held upright).
    view->hud_front = false;
    if (quick_menu_drawn_here(app) && !app->modes.quick_menu.window)   // (the desktop's window leaves the edge free)
    {
        // (Its left in the UI's retro pixels, the cards' in the HUD's.)
        float room = app->modes.quick_menu.panel_left * static_cast<float>(app->ui_scale) / block;
        bool beside = room >= HUD_VIEW_CARD_WIDTH + 2.0f * HUD_VIEW_MARGIN;
        area.right = beside ? room : area.right;
        view->hud_front = !beside;
    }
    // Beside IMAGE SETTINGS or PARAMETERS: over the game.
    float game_width = 0.0f;
    float game_height = 0.0f;
    if (adjust_panel_room(app, &game_width, &game_height))
    {
        float panel_left = adjust_panel_shown(app)->panel_left;
        area.right = (panel_left > 0.0f && panel_left < game_width ? panel_left : game_width) / block;
        area.bottom = game_height / block - HUD_VIEW_MARGIN;
    }
    if (view->guide.shown)
    {
        area.bottom -= SIDE_PANEL_GUIDE;   // over the button guide
    }
    float strip = app->phone_ui ? 0.0f : dvr_widget_strip_height(&app->game.dvr, &app->game.rewind, app->ui_scale) / block;
    if (strip > 0.0f && view->screen_height / block - strip - HUD_VIEW_GAP < area.bottom)
    {
        area.bottom = view->screen_height / block - strip - HUD_VIEW_GAP;
    }
    view->hud = &app->picture.hud;
    view->hud_area = area;
    app->picture.hud_area = area;
    view->hud_now_ms = now_ms;
    view->hud_scale = app->hud_scale > 0 ? app->hud_scale : 1;
}

// The menu snow: in season (December 24 to 28, local date) or forced
// from MENU > DEBUG, whenever the menu or a widget is up (the empty
// background, the menu over a game, QUICK MENU, DEVICES, the DVR...); never
// in GAME or EDIT LAYOUT (Andrés, 2026-11-26). Shown again after a
// while away, it starts from the sky. The sleigh crosses on December 25.
constexpr uint64_t SNOW_DATE_CHECK_MS = 60 * 1000;

void snow_fill(App* app, UiView* view)
{
    uint64_t now_ms = SDL_GetTicks();
    if (app->picture.snow_date_checked_ms == 0 || now_ms - app->picture.snow_date_checked_ms >= SNOW_DATE_CHECK_MS)
    {
        app->picture.snow_date_checked_ms = now_ms > 0 ? now_ms : 1;
        SDL_Time time = 0;
        SDL_DateTime date = {};
        if (SDL_GetCurrentTime(&time) && SDL_TimeToDateTime(time, &date, true))
        {
            app->picture.snow_in_season = snow_view_in_season(date.month, date.day);
            app->picture.snow_sleigh_day = snow_view_is_sleigh_day(date.month, date.day);
        }
    }
    bool wanted = app->picture.snow_in_season;
    if (app->picture.snow_debug == DebugSnow::on)
    {
        wanted = true;
    }
    else if (app->picture.snow_debug == DebugSnow::off)
    {
        wanted = false;
    }
    bool shown = wanted && (view->menu_shown || ui_layer_needs_game(ui_top(&app->ui)));
    if (shown && !app->picture.snow_was_shown)
    {
        if (!app->picture.snow_started)
        {
            snow_view_start(&app->picture.snow, static_cast<uint32_t>(SDL_GetPerformanceCounter()));
            app->picture.snow_started = true;
        }
        else
        {
            snow_view_restart(&app->picture.snow);
        }
    }
    app->picture.snow_was_shown = shown;
    view->snow = nullptr;
    if (!shown)
    {
        return;
    }
    float block = static_cast<float>(app->ui_scale > 0 ? app->ui_scale : 1);
    // Whole retro pixels, the last one cut by the screen's edge included.
    int32_t width = static_cast<int32_t>(std::ceil(view->screen_width / block));
    int32_t height = static_cast<int32_t>(std::ceil(view->screen_height / block));
    snow_view_set_area(&app->picture.snow, width, height);
    snow_view_set_sleigh_day(&app->picture.snow, app->picture.snow_sleigh_day);
    snow_view_update(&app->picture.snow, now_ms);
    view->snow = &app->picture.snow;
}

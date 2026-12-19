// REWIND's and FAST FORWARD's tape on the game picture (app_vhs.h).

#include "app_vhs.h"

#include "app.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "ui.h"

constexpr uint64_t TEST_MS = 8000;         // how long a held one's preview lasts
constexpr uint32_t TEST_SILENT_MS = 1000;  // RECONNECTING shows after a silent second
constexpr float    TEST_SPEED = 4.0f;      // the preview's tape, against real time

// Where the rewind is: the time gone back from NOW, and the cursor's place in the history.
static void rewind_facts(AppVhs* vhs, const CoreRewind* rewind)
{
    CoreRewindPosition position = {};
    core_rewind_dvr_position(rewind, &position);
    uint64_t newest = position.on_kept ? position.kept_newest : position.newest;
    if (newest <= position.oldest || position.cursor > newest)
    {
        return;
    }
    double fps = rewind->fps > 1.0 ? rewind->fps : 60.0;
    vhs->facts.seconds = static_cast<float>(static_cast<double>(newest - position.cursor) / fps);
    uint64_t gone = position.cursor > position.oldest ? position.cursor - position.oldest : 0;
    vhs->effect.marker = static_cast<float>(static_cast<double>(gone) / static_cast<double>(newest - position.oldest));
}

static void test_facts(AppVhs* vhs, uint64_t now_ms)
{
    uint64_t ms = now_ms - vhs->test_start_ms;
    float part = static_cast<float>(ms) / static_cast<float>(TEST_MS);
    vhs->facts.seconds = static_cast<float>(ms) / 1000.0f * TEST_SPEED;
    vhs->facts.ping_ms = TEST_SILENT_MS + static_cast<uint32_t>(ms);
    vhs->facts.seconds_left = vhs_seconds_left(ms, TEST_MS);
    if (vhs->test != VhsMode::connecting && vhs->test != VhsMode::signal_back)
    {
        vhs->effect.marker = part < 1.0f ? 1.0f - part : 0.0f;
    }
}

void app_vhs_update(App* app, uint64_t now_ms)
{
    AppVhs* vhs = &app->vhs;
    if (!settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS))
    {
        vhs_effect_stop(&vhs->effect);
        vhs->params = VhsParams{};
        vhs->test = VhsMode::none;
        return;
    }
    const CoreSession* session = &app->session;
    bool rewinding = app->game.dvr.rewinding && settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_REWIND);
    bool forwarding = !rewinding && core_session_fast_forwarding(session) &&
                      settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_FAST_FORWARD);
    if (rewinding || forwarding || (vhs->test != VhsMode::none && now_ms - vhs->test_start_ms >= TEST_MS))
    {
        vhs->test = VhsMode::none;
    }
    if (vhs->test == VhsMode::none)
    {
        if (forwarding && (vhs->effect.mode != VhsMode::fast_forward || vhs->effect.releasing))
        {
            vhs->frames_from = session->stats.frames;
        }
        vhs_effect_hold(&vhs->effect, VhsMode::reconnecting, false, now_ms);   // (a preview's end)
        vhs_effect_hold(&vhs->effect, VhsMode::rewind, rewinding, now_ms);
        vhs_effect_hold(&vhs->effect, VhsMode::fast_forward, forwarding, now_ms);
        if (rewinding)
        {
            rewind_facts(vhs, &app->game.rewind);
        }
        else if (forwarding)
        {
            double fps = session->host->av_info.timing.fps > 1.0 ? session->host->av_info.timing.fps : 60.0;
            uint64_t frames = session->stats.frames >= vhs->frames_from ? session->stats.frames - vhs->frames_from : 0;
            vhs->facts.seconds = static_cast<float>(static_cast<double>(frames) / fps);
        }
    }
    else
    {
        test_facts(vhs, now_ms);
    }
    vhs_effect_update(&vhs->effect, now_ms, &vhs->params);
}

void app_vhs_words(const App* app, const VhsEffect* effect, const VhsOsdFacts* facts, VhsOsd* osd)
{
    VhsOsdWords words = {};
    words.play = piccolo_text(&app->strings, Str::vhs_play);
    words.pause = piccolo_text(&app->strings, Str::vhs_pause);
    words.rewind = piccolo_text(&app->strings, Str::vhs_rewind);
    words.fast_forward = piccolo_text(&app->strings, Str::vhs_fast_forward);
    words.connecting = piccolo_text(&app->strings, Str::view_connecting);
    words.signal_back = piccolo_text(&app->strings, Str::vhs_signal_back);
    words.reconnecting = piccolo_text(&app->strings, Str::vhs_reconnecting);
    words.weak_signal = piccolo_text(&app->strings, Str::vhs_weak_signal);
    words.ping = piccolo_text(&app->strings, Str::vhs_ping);
    vhs_osd_fill(osd, effect, &words, facts);
}

void app_vhs_fill_words(App* app, UiView* view)
{
    if (!view->game_shown || app->vhs.effect.mode == VhsMode::none || view->vhs_words_count >= SCREEN_LAYOUT_MAX_VIEWS)
    {
        return;
    }
    VhsOsd* osd = &view->vhs_words[view->vhs_words_count];
    app_vhs_words(app, &app->vhs.effect, &app->vhs.facts, osd);
    float left = view->game_image.x;
    float top = view->game_image.y;
    float right = left + view->game_image.width;
    float bottom = top + view->game_image.height;
    if (app->views.shown)
    {
        const ScreenRect* rect = &app->views.places.rect[app->views.drawn_primary];
        left = rect->x;
        top = rect->y;
        right = rect->x + rect->width;
        bottom = rect->y + rect->height;
    }
    // A picture bigger than the screen: on the part that shows.
    left = left < 0.0f ? 0.0f : left;
    top = top < 0.0f ? 0.0f : top;
    right = right > view->screen_width ? view->screen_width : right;
    bottom = bottom > view->screen_height ? view->screen_height : bottom;
    osd->x = left;
    osd->y = top;
    osd->width = right - left;
    osd->height = bottom - top;
    view->vhs_words_count++;
}

void app_vhs_test(App* app, VhsMode mode, uint64_t now_ms)
{
    app->vhs.test = mode;
    app->vhs.test_start_ms = now_ms;
    vhs_effect_start(&app->vhs.effect, mode, now_ms);
}

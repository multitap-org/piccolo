// REWIND's and FAST FORWARD's tape on the game picture (app_vhs.h).

#include "app_vhs.h"

#include <cstdio>

#include <SDL3/SDL.h>

#include "app.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "ui.h"

// White noise, every console on a device: at full strength for a while, then
// slowly to black, so it isn't tiring (Andrés, 2026-12-25).
constexpr uint64_t NOISE_MS = 10000;
constexpr uint64_t NOISE_FADE_MS = 5000;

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

void app_vhs_update(App* app, uint64_t now_ms)
{
    AppVhs* vhs = &app->vhs;
    if (app->remote.headless_noise)
    {
        // Every console is played on a device: only white noise here, EFFECTS
        // off or not, since it hides the picture (Andrés, 2026-12-25).
        vhs_effect_stop(&vhs->effect);
        vhs->params = VhsParams{};
        vhs->params.level = 1.0f;
        vhs->params.noise = 1.0f;
        vhs->params.seed = static_cast<float>(now_ms / 16 % 256);
        vhs->noise_ms = vhs->noise_ms != 0 ? vhs->noise_ms : now_ms;
        return;
    }
    vhs->noise_ms = 0;
    if (!settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECTS))
    {
        vhs_effect_stop(&vhs->effect);
        vhs->params = VhsParams{};
        return;
    }
    const CoreSession* session = &app->session;
    bool rewinding = app->game.dvr.rewinding && settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_REWIND);
    bool forwarding = !rewinding && core_session_fast_forwarding(session) &&
                      settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_FAST_FORWARD);
    if (forwarding && (vhs->effect.mode != VhsMode::fast_forward || vhs->effect.releasing))
    {
        vhs->frames_from = session->stats.frames;
    }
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
    vhs_effect_update(&vhs->effect, now_ms, &vhs->params);
}

// `player` (1..): whose console it is, for a device joining it or leaving it
// (Andrés, 2026-12-25: on piccolo's screen nothing is connecting nor comes
// back, a player does; piccoletto's own says CONNECTING). 0: none.
void app_vhs_words(const App* app, const VhsEffect* effect, const VhsOsdFacts* facts, uint32_t player, VhsOsd* osd)
{
    char joined[sizeof(osd->bottom_left)] = {};
    char left[sizeof(osd->bottom_left)] = {};
    std::snprintf(joined, sizeof(joined), piccolo_text(&app->strings, Str::vhs_player_connected), static_cast<unsigned>(player));
    std::snprintf(left, sizeof(left), piccolo_text(&app->strings, Str::vhs_player_disconnected), static_cast<unsigned>(player));
    VhsOsdWords words = {};
    words.play = piccolo_text(&app->strings, Str::vhs_play);
    words.pause = piccolo_text(&app->strings, Str::vhs_pause);
    words.rewind = piccolo_text(&app->strings, Str::vhs_rewind);
    words.fast_forward = piccolo_text(&app->strings, Str::vhs_fast_forward);
    words.connecting = joined;
    words.signal_back = left;
    words.reconnecting = piccolo_text(&app->strings, Str::vhs_reconnecting);
    words.weak_signal = piccolo_text(&app->strings, Str::vhs_weak_signal);
    words.ping = piccolo_text(&app->strings, Str::vhs_ping);
    vhs_osd_fill(osd, effect, &words, facts);
}

// The whole picture when it is laid out in views: around all that show. The
// tape is one for all of them, so its words are said once, over everything
// (Andrés, 2026-12-25: four consoles had them small on the first one).
static void views_bounds(const AppViews* views, float* left, float* top, float* right, float* bottom)
{
    bool first = true;
    for (uint32_t i = 0; i < views->count; i++)
    {
        const ScreenRect* rect = &views->places.rect[i];
        if (rect->width <= 0.0f || rect->height <= 0.0f || views->places.alpha[i] <= 0.0f)
        {
            continue;   // left out, or gone
        }
        *left = first || rect->x < *left ? rect->x : *left;
        *top = first || rect->y < *top ? rect->y : *top;
        *right = first || rect->x + rect->width > *right ? rect->x + rect->width : *right;
        *bottom = first || rect->y + rect->height > *bottom ? rect->y + rect->height : *bottom;
        first = false;
    }
}

void app_vhs_fill_words(App* app, UiView* view)
{
    uint64_t noise = app->vhs.noise_ms != 0 ? SDL_GetTicks() - app->vhs.noise_ms : 0;
    if (noise > NOISE_MS)
    {
        uint64_t gone = noise - NOISE_MS < NOISE_FADE_MS ? noise - NOISE_MS : NOISE_FADE_MS;
        view->game_cover = static_cast<uint32_t>(gone * 255 / NOISE_FADE_MS) << 24;   // black, over the noise
    }
    if (!view->game_shown || app->vhs.effect.mode == VhsMode::none || view->vhs_words_count >= SCREEN_LAYOUT_MAX_VIEWS)
    {
        return;
    }
    VhsOsd* osd = &view->vhs_words[view->vhs_words_count];
    app_vhs_words(app, &app->vhs.effect, &app->vhs.facts, 0, osd);
    float left = view->game_image.x;
    float top = view->game_image.y;
    float right = left + view->game_image.width;
    float bottom = top + view->game_image.height;
    if (app->views.shown)
    {
        views_bounds(&app->views, &left, &top, &right, &bottom);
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

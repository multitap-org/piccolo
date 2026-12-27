// REWIND's, FAST FORWARD's, SLOW MOTION's and the DVR's tape on the game picture (app_vhs.h).

#include "app_vhs.h"

#include <cmath>
#include <cstdio>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_views.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "ui.h"

constexpr uint64_t NOISE_MS = 10000;       // white noise at full strength...
constexpr uint64_t NOISE_FADE_MS = 5000;   // ...then covered this slowly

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

void app_vhs_white_noise(uint64_t now_ms, VhsParams* params)
{
    *params = VhsParams{};
    params->level = 1.0f;
    params->noise = 1.0f;
    params->seed = static_cast<float>(now_ms / 16 % 256);
}

uint32_t app_vhs_noise_cover(uint64_t since_ms, uint64_t now_ms, uint32_t most)
{
    uint64_t shown = now_ms - since_ms;
    if (shown <= NOISE_MS)
    {
        return 0;
    }
    uint64_t gone = shown - NOISE_MS < NOISE_FADE_MS ? shown - NOISE_MS : NOISE_FADE_MS;
    return static_cast<uint32_t>(gone * most / NOISE_FADE_MS);
}

void app_vhs_update(App* app, uint64_t now_ms)
{
    AppVhs* vhs = &app->vhs;
    if (app->remote.headless_noise)
    {
        // Every console is played on a device: only white noise here.
        vhs_effect_stop(&vhs->effect);
        app_vhs_white_noise(now_ms, &vhs->params);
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
    // The DVR moves the tape too (Andrés, 2026-12-26), its playback as softly as fast forward.
    DvrTape tape = dvr_widget_tape(&app->game.dvr, &app->game.rewind, now_ms);
    bool forward_effect = settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_FAST_FORWARD);
    bool dvr = app->game.dvr.open;
    bool rewinding = tape == DvrTape::back && settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_REWIND);
    bool forwarding = forward_effect && (dvr ? tape == DvrTape::forward : tape == DvrTape::still && core_session_fast_forwarding(session));
    bool playing = forward_effect && tape == DvrTape::play;
    bool slow = tape == DvrTape::still && core_session_slow_motion(session) &&
                settings_get_bool(&app->settings, PICCOLO_SCREEN_EFFECT_SLOW_MOTION);
    if (forwarding && (vhs->effect.mode != VhsMode::fast_forward || vhs->effect.releasing))
    {
        vhs->frames_from = session->stats.frames;
    }
    vhs_effect_hold(&vhs->effect, VhsMode::rewind, rewinding, now_ms);
    vhs_effect_hold(&vhs->effect, VhsMode::fast_forward, forwarding, now_ms);
    vhs_effect_hold(&vhs->effect, VhsMode::slow_motion, slow, now_ms);
    vhs_effect_hold(&vhs->effect, VhsMode::play, playing, now_ms);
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
    words.slow_motion = piccolo_text(&app->strings, Str::vhs_slow_motion);
    words.connecting = joined;
    words.signal_back = left;
    words.reconnecting = piccolo_text(&app->strings, Str::vhs_reconnecting);
    words.weak_signal = piccolo_text(&app->strings, Str::vhs_weak_signal);
    words.ping = piccolo_text(&app->strings, Str::vhs_ping);
    vhs_osd_fill(osd, effect, &words, facts);
}

void app_vhs_fill_words(App* app, UiView* view)
{
    if (app->vhs.noise_ms != 0)
    {
        view->game_cover = app_vhs_noise_cover(app->vhs.noise_ms, SDL_GetTicks(), 0xFF) << 24;   // to black
    }
    // (The DVR's strip says what it does and where: no words over it.)
    if (!view->game_shown || app->game.dvr.open || app->vhs.effect.mode == VhsMode::none || view->vhs_words_count >= SCREEN_LAYOUT_MAX_VIEWS)
    {
        return;
    }
    VhsOsd* osd = &view->vhs_words[view->vhs_words_count];
    app_vhs_words(app, &app->vhs.effect, &app->vhs.facts, 0, osd);
    // The tape is one for every view, so its words are said once, over all of
    // them (Andrés, 2026-12-25: four consoles had them small on the first
    // one). A picture bigger than the screen: on the part that shows.
    ScreenRect picture = app_views_picture(app, view);
    osd->x = std::fmax(picture.x, 0.0f);
    osd->y = std::fmax(picture.y, 0.0f);
    osd->width = std::fmin(picture.x + picture.width, view->screen_width) - osd->x;
    osd->height = std::fmin(picture.y + picture.height, view->screen_height) - osd->y;
    view->vhs_words_count++;
}

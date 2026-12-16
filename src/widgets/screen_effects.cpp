#include "screen_effects.h"

// 0..1 of the way through, slowing down at the end (cubic ease-out).
static float ease_out(uint64_t ms, uint64_t length_ms)
{
    if (ms >= length_ms)
    {
        return 1.0f;
    }
    float t = static_cast<float>(ms) / static_cast<float>(length_ms);
    float rest = 1.0f - t;
    return 1.0f - rest * rest * rest;
}

static float max_of(float a, float b)
{
    return a > b ? a : b;
}

bool screen_effects_snap_at(uint64_t ms, ScreenEffectParams* params)
{
    if (ms >= SCREEN_EFFECTS_SNAP_MS)
    {
        return false;
    }
    float settled = ease_out(ms, SCREEN_EFFECTS_SNAP_MS);
    params->zoom = max_of(params->zoom, 1.05f - 0.05f * settled);
    params->desaturate = max_of(params->desaturate, 1.0f - settled);
    if (ms < SCREEN_EFFECTS_SNAP_FLASH_MS)
    {
        // A faint white flash, fading straight out.
        float flash = 0.25f * (1.0f - static_cast<float>(ms) / static_cast<float>(SCREEN_EFFECTS_SNAP_FLASH_MS));
        params->flash = max_of(params->flash, flash);
        params->flash_red = 1.0f;
        params->flash_green = 1.0f;
        params->flash_blue = 1.0f;
    }
    return true;
}

bool screen_effects_shutter_at(uint64_t ms, ScreenEffectParams* params)
{
    uint64_t total = SCREEN_EFFECTS_SHUTTER_CLOSE_MS + SCREEN_EFFECTS_SHUTTER_OPEN_MS;
    if (ms >= total)
    {
        return false;
    }
    // Each bar covers up to half the height: fully closed at 0.5.
    float closed = 0.0f;
    if (ms < SCREEN_EFFECTS_SHUTTER_CLOSE_MS)
    {
        closed = static_cast<float>(ms) / static_cast<float>(SCREEN_EFFECTS_SHUTTER_CLOSE_MS);
    }
    else
    {
        closed = 1.0f - ease_out(ms - SCREEN_EFFECTS_SHUTTER_CLOSE_MS, SCREEN_EFFECTS_SHUTTER_OPEN_MS);
    }
    params->bars = max_of(params->bars, 0.5f * closed);
    return true;
}

// 0..1 of the way from `from_ms` to `to_ms` (straight).
static float between(uint64_t ms, uint64_t from_ms, uint64_t to_ms)
{
    if (ms <= from_ms)
    {
        return 0.0f;
    }
    if (ms >= to_ms)
    {
        return 1.0f;
    }
    return static_cast<float>(ms - from_ms) / static_cast<float>(to_ms - from_ms);
}

// The noise's pattern: a new one every 33 ms (about 30 a second, as on a TV).
static float noise_seed(uint64_t ms)
{
    return static_cast<float>((ms / 33) % 256);
}

constexpr uint64_t CONNECTING_IN_MS = 300;      // the noise and the bar come in
constexpr uint64_t CONNECTING_FILLED_MS = 1700; // the bar is full
constexpr uint64_t CONNECTING_OUT_MS = 1900;    // the bar starts going down and off, the noise fades
constexpr float    CONNECTING_NOISE = 0.4f;
constexpr float    CONNECTING_BAR_HEIGHT = 0.18f;

bool screen_effects_connecting_at(uint64_t ms, ScreenEffectParams* params, ScreenEffectsCaption* caption)
{
    *caption = ScreenEffectsCaption{};
    if (ms >= SCREEN_EFFECTS_CONNECTING_MS)
    {
        return false;
    }
    float in = between(ms, 0, CONNECTING_IN_MS);
    float out = between(ms, CONNECTING_OUT_MS, SCREEN_EFFECTS_CONNECTING_MS);
    params->noise = max_of(params->noise, CONNECTING_NOISE * in * (1.0f - out));
    params->seed = noise_seed(ms);
    params->tracking_height = CONNECTING_BAR_HEIGHT * ease_out(ms, CONNECTING_IN_MS);
    params->tracking_y = 0.5f + 0.8f * out * out;   // speeding up as it goes
    params->tracking_fill = between(ms, CONNECTING_IN_MS, CONNECTING_FILLED_MS);
    caption->y = params->tracking_y;
    caption->alpha = in * (1.0f - out);
    return true;
}

bool screen_effects_tuning_at(uint64_t ms, ScreenEffectParams* params)
{
    if (ms >= SCREEN_EFFECTS_TUNING_MS)
    {
        return false;
    }
    // Two whole rolls, fast first and settling: it ends on a whole number, still.
    params->roll = 2.0f * ease_out(ms, SCREEN_EFFECTS_TUNING_MS);
    params->noise = max_of(params->noise, 0.25f * (1.0f - between(ms, 0, SCREEN_EFFECTS_TUNING_MS)));
    params->seed = noise_seed(ms);
    return true;
}

void screen_effects_shutter(ScreenEffects* effects, uint64_t now_ms)
{
    if (!effects->shutter_on)
    {
        return;
    }
    effects->shutter = true;
    effects->shutter_start_ms = now_ms;
}

void screen_effects_test_snap(ScreenEffects* effects, uint64_t now_ms)
{
    effects->snap = true;
    effects->snap_start_ms = now_ms;
}

void screen_effects_test_shutter(ScreenEffects* effects, uint64_t now_ms)
{
    effects->shutter = true;
    effects->shutter_start_ms = now_ms;
}

void screen_effects_test_connecting(ScreenEffects* effects, uint64_t now_ms)
{
    effects->connecting = true;
    effects->connecting_start_ms = now_ms;
}

void screen_effects_test_tuning(ScreenEffects* effects, uint64_t now_ms)
{
    effects->tuning = true;
    effects->tuning_start_ms = now_ms;
}

void screen_effects_update(ScreenEffects* effects, uint64_t played_from_ms, uint64_t now_ms, bool enabled,
                           ScreenEffectParams* params)
{
    *params = ScreenEffectParams{};
    effects->caption = ScreenEffectsCaption{};
    if (played_from_ms != effects->played_from_seen)
    {
        effects->played_from_seen = played_from_ms;
        if (played_from_ms != 0 && effects->snap_on)
        {
            effects->snap = true;
            effects->snap_start_ms = now_ms;
        }
    }
    if (!enabled)
    {
        effects->snap = false;
        effects->shutter = false;
        effects->connecting = false;
        effects->tuning = false;
        return;
    }
    if (effects->connecting)
    {
        uint64_t ms = now_ms >= effects->connecting_start_ms ? now_ms - effects->connecting_start_ms : 0;
        effects->connecting = screen_effects_connecting_at(ms, params, &effects->caption);
    }
    if (effects->tuning)
    {
        uint64_t ms = now_ms >= effects->tuning_start_ms ? now_ms - effects->tuning_start_ms : 0;
        effects->tuning = screen_effects_tuning_at(ms, params);
    }
    if (effects->snap)
    {
        uint64_t ms = now_ms >= effects->snap_start_ms ? now_ms - effects->snap_start_ms : 0;
        effects->snap = screen_effects_snap_at(ms, params);
    }
    if (effects->shutter)
    {
        uint64_t ms = now_ms >= effects->shutter_start_ms ? now_ms - effects->shutter_start_ms : 0;
        effects->shutter = screen_effects_shutter_at(ms, params);
    }
}

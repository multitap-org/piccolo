// Checks piccolo's screen effects (src/widgets/screen_effects.h) with no window: when
// SNAP and SHUTTER start and end, their curves, and the EFFECTS switch; the
// link consoles' CONNECTING and TUNING curves.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "screen_effects.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void test_snap()
{
    ScreenEffects effects = {};
    ScreenEffectParams params = {};
    screen_effects_update(&effects, 0, 1000, true, &params);
    check(screen_effect_params_at_rest(&params), "nothing played from: at rest");

    screen_effects_update(&effects, 5000, 5000, true, &params);
    check(params.zoom > 1.04f && params.desaturate > 0.99f && params.flash > 0.24f, "PLAY FROM HERE: grey, zoomed, flash");
    screen_effects_update(&effects, 5000, 5100, true, &params);
    check(params.zoom > 1.0f && params.zoom < 1.05f && params.desaturate < 1.0f && params.flash > 0.0f,
          "100 ms in: settling");
    screen_effects_update(&effects, 5000, 5200, true, &params);
    check(params.flash <= 0.0f && params.desaturate > 0.0f, "200 ms in: the flash is gone, still a little grey");
    screen_effects_update(&effects, 5000, 5400, true, &params);
    check(screen_effect_params_at_rest(&params), "400 ms in: at rest");
    screen_effects_update(&effects, 5000, 9000, true, &params);
    check(screen_effect_params_at_rest(&params), "the same PLAY FROM HERE doesn't start it again");

    screen_effects_update(&effects, 9500, 9500, true, &params);
    check(params.desaturate > 0.99f, "a new PLAY FROM HERE starts it again");
}

static void test_shutter()
{
    ScreenEffects effects = {};
    ScreenEffectParams params = {};
    screen_effects_shutter(&effects, 100);
    screen_effects_update(&effects, 0, 100, true, &params);
    check(params.bars <= 0.0f, "0 ms: open");
    screen_effects_update(&effects, 0, 135, true, &params);
    check(params.bars > 0.24f && params.bars < 0.26f, "35 ms: half closed");
    screen_effects_update(&effects, 0, 170, true, &params);
    check(params.bars > 0.49f, "70 ms: closed");
    screen_effects_update(&effects, 0, 260, true, &params);
    check(params.bars > 0.0f && params.bars < 0.5f, "160 ms: opening");
    screen_effects_update(&effects, 0, 350, true, &params);
    check(screen_effect_params_at_rest(&params), "250 ms: at rest");
}

static void test_switch()
{
    ScreenEffects effects = {};
    ScreenEffectParams params = {};
    screen_effects_shutter(&effects, 0);
    screen_effects_update(&effects, 50, 50, false, &params);
    check(screen_effect_params_at_rest(&params), "EFFECTS off: at rest");
    screen_effects_update(&effects, 50, 60, true, &params);
    check(screen_effect_params_at_rest(&params), "turned on again: what started while off doesn't play");
}

static void test_connecting()
{
    ScreenEffectParams params = {};
    ScreenEffectCaption caption = {};
    check(screen_effect_connecting_at(0, &params, &caption), "CONNECTING: plays from 0 ms");
    params = {};
    screen_effect_connecting_at(1000, &params, &caption);
    check(params.noise > 0.3f && params.noise < 0.5f, "CONNECTING 1 s: noise over the picture, which still shows");
    check(params.tracking_height > 0.1f && params.tracking_y == 0.5f, "CONNECTING 1 s: the bar in the middle");
    check(params.tracking_fill > 0.3f && params.tracking_fill < 0.7f, "CONNECTING 1 s: the bar half full");
    check(caption.alpha == 1.0f && caption.y == 0.5f, "CONNECTING 1 s: the caption on the bar");
    params = {};
    screen_effect_connecting_at(1800, &params, &caption);
    check(params.tracking_fill == 1.0f, "CONNECTING 1.8 s: the bar full");
    params = {};
    screen_effect_connecting_at(2300, &params, &caption);
    check(params.tracking_y > 0.5f && caption.alpha < 0.5f, "CONNECTING 2.3 s: the bar going down, the caption fading");
    params = {};
    check(!screen_effect_connecting_at(SCREEN_EFFECT_CONNECTING_MS, &params, &caption), "CONNECTING: over at 2.4 s");
    check(screen_effect_params_at_rest(&params) && caption.alpha == 0.0f, "CONNECTING over: at rest");
}

// CONNECTING held (frontends-common's screen_effect_signal.h; Andrés,
// 2026-12-17): a silent session's wait, the bar running down as its
// countdown, then let go as CONNECTING's own end.
static void test_connecting_held()
{
    ScreenEffectParams params = {};
    ScreenEffectCaption caption = {};
    screen_effect_connecting_held_at(1000, 59000, &params, &caption);
    check(params.noise > 0.3f && params.tracking_y == 0.5f && params.tracking_height > 0.1f && caption.alpha == 1.0f,
          "CONNECTING held: the noise, the bar in the middle, the caption on it");
    check(params.tracking_fill > 0.95f, "CONNECTING held 1 s: the bar nearly full");
    params = {};
    screen_effect_connecting_held_at(40000, 59000, &params, &caption);
    check(params.noise > 0.3f && params.tracking_fill > 0.3f && params.tracking_fill < 0.35f,
          "CONNECTING held 40 s of 59: still there, the bar a third full");
    check(screen_effect_seconds_left(1000, 60000) == 59 && screen_effect_seconds_left(59001, 60000) == 1 &&
              screen_effect_seconds_left(60000, 60000) == 0,
          "the countdown's seconds, rounded up");
    params = {};
    check(screen_effect_connecting_release_at(0, 0.5f, &params, &caption) && params.tracking_fill == 0.5f &&
              params.tracking_y == 0.5f,
          "CONNECTING let go: the bar as it was");
    params = {};
    check(!screen_effect_connecting_release_at(SCREEN_EFFECT_CONNECTING_MS, 0.5f, &params, &caption),
          "CONNECTING let go: over");
}

static void test_tuning()
{
    ScreenEffectParams params = {};
    check(screen_effect_tuning_at(200, &params), "TUNING: plays at 200 ms");
    check(!screen_effect_params_at_rest(&params), "TUNING 200 ms: rolling");
    float early = params.roll;
    params = {};
    screen_effect_tuning_at(1700, &params);
    check(params.roll > early && params.roll < 2.0f, "TUNING 1.7 s: still rolling, slower");
    params = {};
    check(!screen_effect_tuning_at(SCREEN_EFFECT_TUNING_MS, &params), "TUNING: over at 1.8 s");
    params.roll = 2.0f;   // two whole rolls: the picture where it started
    check(screen_effect_params_at_rest(&params), "a whole roll: at rest");
}

int main()
{
    test_snap();
    test_shutter();
    test_switch();
    test_connecting();
    test_connecting_held();
    test_tuning();
    if (g_failures == 0)
    {
        std::printf("screen effects: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

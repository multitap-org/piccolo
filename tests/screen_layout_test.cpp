// Checks piccolo's view layout (src/ui/screen_layout.h) with no window: AUTO on the
// mockup's screens, the SCREEN MANAGER's modes, SCREEN GAP, excluded views, the
// hit test and the reflow (docs/mockups/ds-viewports in piccolo-agents).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cmath>
#include <cstdio>

#include "screen_layout.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static bool near(float a, float b)
{
    return std::fabs(a - b) < 0.6f;
}

static bool rect_is(const ScreenRect* rect, float x, float y, float width, float height)
{
    return near(rect->x, x) && near(rect->y, y) && near(rect->width, width) && near(rect->height, height);
}

// Two DS screens (4:3) on a screen of that size.
static ScreenLayoutInput ds(float width, float height, ScreenLayoutMode mode)
{
    ScreenLayoutInput input = {};
    input.area.width = width;
    input.area.height = height;
    input.view_count = 2;
    input.aspect[0] = 4.0f / 3.0f;
    input.aspect[1] = 4.0f / 3.0f;
    input.mode = mode;
    return input;
}

static void test_auto()
{
    ScreenLayoutResult result = {};
    ScreenLayoutInput tv = ds(1280.0f, 720.0f, ScreenLayoutMode::automatic);
    screen_layout_compute(&tv, &result);
    check(result.columns == 2 && result.rows == 1, "16:9: AUTO picks side by side");
    check(rect_is(&result.rect[0], 0.0f, 120.0f, 640.0f, 480.0f) && rect_is(&result.rect[1], 640.0f, 120.0f, 640.0f, 480.0f),
          "16:9: two 640 × 480 screens, touching, centred");

    ScreenLayoutInput phone = ds(360.0f, 700.0f, ScreenLayoutMode::automatic);
    screen_layout_compute(&phone, &result);
    check(result.columns == 1 && result.rows == 2, "phone upright: AUTO stacks them");
    check(rect_is(&result.rect[0], 0.0f, 80.0f, 360.0f, 270.0f) && rect_is(&result.rect[1], 0.0f, 350.0f, 360.0f, 270.0f),
          "phone upright: TOP over BOTTOM, 360 × 270 each");

    ScreenLayoutInput wide = ds(1260.0f, 540.0f, ScreenLayoutMode::automatic);
    screen_layout_compute(&wide, &result);
    check(result.columns == 2 && near(result.rect[0].width, 630.0f), "21:9: side by side, 630 wide");

    ScreenLayoutInput vertical = ds(405.0f, 720.0f, ScreenLayoutMode::automatic);
    screen_layout_compute(&vertical, &result);
    check(result.rows == 2 && near(result.rect[0].width, 405.0f), "vertical monitor: stacked, full width");

    // Four consoles of 3:2 on 16:9: 2 × 2 beats a row of four.
    ScreenLayoutInput four = {};
    four.area.width = 1280.0f;
    four.area.height = 720.0f;
    four.view_count = 4;
    for (uint32_t i = 0; i < 4; i++)
    {
        four.aspect[i] = 1.5f;
    }
    screen_layout_compute(&four, &result);
    check(result.columns == 2 && result.rows == 2, "four 3:2 consoles on 16:9: 2 × 2");

    // Three: the short last row is centred.
    four.view_count = 3;
    screen_layout_compute(&four, &result);
    check(result.columns == 2 && near(result.rect[2].x + result.rect[2].width * 0.5f, 640.0f), "three: the third one centred under the others");
}

static void test_modes()
{
    ScreenLayoutResult result = {};
    ScreenLayoutInput stacked = ds(1280.0f, 720.0f, ScreenLayoutMode::stacked);
    screen_layout_compute(&stacked, &result);
    check(rect_is(&result.rect[0], 400.0f, 0.0f, 480.0f, 360.0f) && rect_is(&result.rect[1], 400.0f, 360.0f, 480.0f, 360.0f),
          "TOP / BOTTOM on 16:9: 480 × 360 each");

    ScreenLayoutInput side = ds(360.0f, 700.0f, ScreenLayoutMode::side_by_side);
    screen_layout_compute(&side, &result);
    check(result.columns == 2 && near(result.rect[0].width, 180.0f), "SIDE BY SIDE even upright");

    ScreenLayoutInput big = ds(1280.0f, 720.0f, ScreenLayoutMode::primary_secondary);
    screen_layout_compute(&big, &result);
    check(rect_is(&result.rect[0], 0.0f, 0.0f, 960.0f, 720.0f), "PRIMARY / SECONDARY: TOP large, 960 × 720");
    check(rect_is(&result.rect[1], 960.0f, 240.0f, 320.0f, 240.0f), "PRIMARY / SECONDARY: BOTTOM small at its side");
    big.primary = 1;
    screen_layout_compute(&big, &result);
    check(near(result.rect[1].width, 960.0f) && near(result.rect[0].width, 320.0f), "QUICK SWITCH: BOTTOM large");

    ScreenLayoutInput upright = ds(360.0f, 700.0f, ScreenLayoutMode::primary_secondary);
    screen_layout_compute(&upright, &result);
    check(result.rect[1].y >= result.rect[0].y + result.rect[0].height - 0.5f && result.rect[1].width < result.rect[0].width,
          "PRIMARY / SECONDARY upright: the small one under the large one");

    ScreenLayoutInput solo = ds(1280.0f, 720.0f, ScreenLayoutMode::primary);
    solo.primary = 1;
    screen_layout_compute(&solo, &result);
    check(result.shown[1] && !result.shown[0], "PRIMARY: only the primary is shown");
    check(rect_is(&result.rect[1], 160.0f, 0.0f, 960.0f, 720.0f), "PRIMARY: 960 × 720, centred");
}

static void test_gap_and_excluded()
{
    ScreenLayoutResult result = {};
    ScreenLayoutInput gap = ds(1280.0f, 720.0f, ScreenLayoutMode::stacked);
    gap.gap = 90.0f;
    screen_layout_compute(&gap, &result);
    check(rect_is(&result.rect[0], 430.0f, 0.0f, 420.0f, 315.0f) && rect_is(&result.rect[1], 430.0f, 405.0f, 420.0f, 315.0f),
          "SCREEN GAP DS: 90 px between the screens, the pair centred");

    ScreenLayoutInput side = ds(1280.0f, 720.0f, ScreenLayoutMode::side_by_side);
    side.gap = 20.0f;
    screen_layout_compute(&side, &result);
    check(near(result.rect[1].x - (result.rect[0].x + result.rect[0].width), 20.0f), "the gap side by side");

    ScreenLayoutInput excluded = ds(1280.0f, 720.0f, ScreenLayoutMode::primary_secondary);
    excluded.excluded[0] = true;
    screen_layout_compute(&excluded, &result);
    check(!result.shown[0] && result.shown[1] && result.primary == 1, "an excluded primary moves on to the next view");
    check(rect_is(&result.rect[1], 160.0f, 0.0f, 960.0f, 720.0f), "the one view left fills the screen");

    ScreenLayoutInput none = ds(1280.0f, 720.0f, ScreenLayoutMode::automatic);
    none.excluded[0] = true;
    none.excluded[1] = true;
    screen_layout_compute(&none, &result);
    check(!result.shown[0] && !result.shown[1], "nothing shown when every view is excluded");
}

static void test_hit()
{
    ScreenLayoutResult result = {};
    ScreenLayoutInput tv = ds(1280.0f, 720.0f, ScreenLayoutMode::automatic);
    screen_layout_compute(&tv, &result);
    float alpha[SCREEN_LAYOUT_MAX_VIEWS] = {1.0f, 1.0f};
    check(screen_layout_hit(result.rect, alpha, 2, 100.0f, 300.0f) == 0, "a point on TOP hits view 0");
    check(screen_layout_hit(result.rect, alpha, 2, 1000.0f, 300.0f) == 1, "a point on BOTTOM hits view 1");
    check(screen_layout_hit(result.rect, alpha, 2, 100.0f, 50.0f) == -1, "the bars hit nothing");
    alpha[1] = 0.0f;
    check(screen_layout_hit(result.rect, alpha, 2, 1000.0f, 300.0f) == -1, "a hidden view is never hit");
}

static void test_reflow()
{
    ScreenLayoutResult side = {};
    ScreenLayoutResult solo = {};
    ScreenLayoutInput input = ds(1280.0f, 720.0f, ScreenLayoutMode::side_by_side);
    screen_layout_compute(&input, &side);
    input.mode = ScreenLayoutMode::primary;
    screen_layout_compute(&input, &solo);

    ScreenReflow reflow = {};
    ScreenReflowFrame frame = {};
    screen_reflow_set_target(&reflow, &side, ScreenReflowStyle::slide, 1000);
    screen_reflow_frame(&reflow, 1000, &frame);
    check(!frame.moving && rect_is(&frame.rect[0], 0.0f, 120.0f, 640.0f, 480.0f), "the first layout is a cut");

    screen_reflow_set_target(&reflow, &solo, ScreenReflowStyle::slide, 2000);
    screen_reflow_frame(&reflow, 2000, &frame);
    check(frame.moving && rect_is(&frame.rect[0], 0.0f, 120.0f, 640.0f, 480.0f) && frame.alpha[1] > 0.99f,
          "a change starts where the views are");
    screen_reflow_frame(&reflow, 2100, &frame);
    check(frame.rect[0].width > 640.0f && frame.rect[0].width < 960.0f && frame.alpha[1] < 1.0f && frame.alpha[1] > 0.0f,
          "100 ms in: growing, the other one going");
    screen_reflow_frame(&reflow, 2000 + SCREEN_REFLOW_MS, &frame);
    check(!frame.moving && rect_is(&frame.rect[0], 160.0f, 0.0f, 960.0f, 720.0f) && frame.alpha[1] <= 0.0f,
          "350 ms: settled, BOTTOM gone");

    // The same layout again doesn't restart the move.
    screen_reflow_set_target(&reflow, &solo, ScreenReflowStyle::slide, 5000);
    screen_reflow_frame(&reflow, 5000, &frame);
    check(!frame.moving, "the same layout again: nothing moves");

    // Half way back, a new target starts from where the views are.
    screen_reflow_set_target(&reflow, &side, ScreenReflowStyle::slide, 6000);
    screen_reflow_frame(&reflow, 6100, &frame);
    float mid_width = frame.rect[0].width;
    screen_reflow_set_target(&reflow, &solo, ScreenReflowStyle::slide, 6100);
    screen_reflow_frame(&reflow, 6100, &frame);
    check(near(frame.rect[0].width, mid_width), "a target mid-move starts from the current place");

    // The PRIMARY peek: BOTTOM fades in where TOP is.
    ScreenLayoutResult peek = {};
    input.primary = 1;
    screen_layout_compute(&input, &peek);
    ScreenReflow fade = {};
    screen_reflow_set_target(&fade, &solo, ScreenReflowStyle::slide, 0);
    screen_reflow_set_target(&fade, &peek, ScreenReflowStyle::fade, 1000);
    screen_reflow_frame(&fade, 1100, &frame);
    check(rect_is(&frame.rect[1], 160.0f, 0.0f, 960.0f, 720.0f) && frame.alpha[1] > 0.0f && frame.alpha[1] < 1.0f,
          "peek: BOTTOM fades in in place");
    check(rect_is(&frame.rect[0], 160.0f, 0.0f, 960.0f, 720.0f) && frame.alpha[0] < 1.0f, "peek: TOP fades out in place");

    ScreenReflow cut = {};
    cut.duration_ms = 0;
    screen_reflow_set_target(&cut, &side, ScreenReflowStyle::slide, 0);
    screen_reflow_set_target(&cut, &solo, ScreenReflowStyle::slide, 10);
    screen_reflow_frame(&cut, 10, &frame);
    check(!frame.moving && near(frame.rect[0].width, 960.0f), "no animations: a cut");
}

// Review G4 / G9: SCREEN GAP between the secondaries too; a resize cuts.
static void test_review_fixes()
{
    ScreenLayoutInput three = ds(1280.0f, 720.0f, ScreenLayoutMode::primary_secondary);
    three.view_count = 3;
    three.aspect[2] = 4.0f / 3.0f;
    three.gap = 20.0f;
    ScreenLayoutResult result = {};
    screen_layout_compute(&three, &result);
    const ScreenRect* a = &result.rect[1];
    const ScreenRect* b = &result.rect[2];
    check(b->y - (a->y + a->height) >= 20.0f - 0.5f, "PRIMARY / SECONDARY: SCREEN GAP between the secondaries");
    check(a->x >= result.rect[0].x + result.rect[0].width + 20.0f - 0.5f, "PRIMARY / SECONDARY: and between the primary and the strip");

    ScreenLayoutInput side = ds(1280.0f, 720.0f, ScreenLayoutMode::side_by_side);
    ScreenLayoutResult small = {};
    screen_layout_compute(&side, &small);
    ScreenReflow reflow = {};
    ScreenReflowFrame frame = {};
    screen_reflow_set_target(&reflow, &small, ScreenReflowStyle::slide, 1000);
    side.area.width = 1920.0f;
    side.area.height = 1080.0f;
    ScreenLayoutResult large = {};
    screen_layout_compute(&side, &large);
    screen_reflow_set_target(&reflow, &large, ScreenReflowStyle::slide, 2000);
    screen_reflow_cut(&reflow);
    screen_reflow_frame(&reflow, 2000, &frame);
    check(!frame.moving && rect_is(&frame.rect[0], large.rect[0].x, large.rect[0].y, large.rect[0].width, large.rect[0].height),
          "a resize: the views are at once where they go");
}

int main()
{
    test_review_fixes();
    test_auto();
    test_modes();
    test_gap_and_excluded();
    test_hit();
    test_reflow();
    if (g_failures > 0)
    {
        std::printf("screen layout: %d checks failed\n", g_failures);
        return 1;
    }
    std::printf("screen layout: all checks passed\n");
    return 0;
}

// Checks piccolo's view layout (src/ui/screen_layout.h) with no window: AUTO on the
// mockup's screens, the SCREEN MANAGER's modes, SCREEN GAP, excluded views, the
// hit test and the reflow (docs/mockups/ds-viewports in piccolo-agents).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cmath>

#include "screen_layout.h"
#include "test_check.h"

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

// `consoles` linked DS on a screen of that size: each one's TOP, then its BOTTOM.
static ScreenLayoutInput linked(uint32_t consoles, float width, float height, ScreenLayoutMode mode)
{
    ScreenLayoutInput input = ds(width, height, mode);
    input.view_count = consoles * 2;
    input.group_size = 2;
    for (uint32_t i = 0; i < input.view_count; i++)
    {
        input.aspect[i] = 4.0f / 3.0f;
        input.base_height[i] = 192.0f;
    }
    return input;
}

static void test_consoles()
{
    ScreenLayoutResult result = {};
    ScreenLayoutInput two = linked(2, 1920.0f, 1080.0f, ScreenLayoutMode::automatic);
    screen_layout_compute(&two, &result);
    check(rect_is(&result.rect[0], 240.0f, 0.0f, 720.0f, 540.0f) && rect_is(&result.rect[1], 240.0f, 540.0f, 720.0f, 540.0f) &&
              rect_is(&result.rect[2], 960.0f, 0.0f, 720.0f, 540.0f) && rect_is(&result.rect[3], 960.0f, 540.0f, 720.0f, 540.0f),
          "two DS, AUTO on 16:9: each one's TOP over its BOTTOM, the two side by side");

    two.mode = ScreenLayoutMode::stacked;
    screen_layout_compute(&two, &result);
    check(rect_is(&result.rect[0], 240.0f, 0.0f, 720.0f, 540.0f) && rect_is(&result.rect[1], 240.0f, 540.0f, 720.0f, 540.0f) &&
              rect_is(&result.rect[2], 960.0f, 0.0f, 720.0f, 540.0f),
          "two DS, TOP / BOTTOM: each one's TOP over its BOTTOM, the two side by side");

    two.mode = ScreenLayoutMode::side_by_side;
    screen_layout_compute(&two, &result);
    check(rect_is(&result.rect[0], 240.0f, 0.0f, 720.0f, 540.0f) && rect_is(&result.rect[1], 960.0f, 0.0f, 720.0f, 540.0f) &&
              rect_is(&result.rect[2], 240.0f, 540.0f, 720.0f, 540.0f),
          "two DS, SIDE BY SIDE: each one's screens side by side, a console over the other");

    two.mode = ScreenLayoutMode::primary;
    two.primary = 2;
    screen_layout_compute(&two, &result);
    check(!result.shown[0] && !result.shown[1] && rect_is(&result.rect[2], 0.0f, 180.0f, 960.0f, 720.0f) &&
              rect_is(&result.rect[3], 960.0f, 180.0f, 960.0f, 720.0f),
          "two DS, PRIMARY: both screens of the second one");

    two.mode = ScreenLayoutMode::primary_secondary;
    screen_layout_compute(&two, &result);
    check(near(result.rect[2].width, 720.0f) && near(result.rect[3].width, 720.0f) && near(result.rect[0].width, 240.0f) &&
              near(result.rect[1].width, 240.0f),
          "two DS, PRIMARY / SECONDARY: one console large, the other small");

    // SCREENS: TOP: one screen each, laid out as any two views.
    ScreenLayoutInput top = linked(2, 1920.0f, 1080.0f, ScreenLayoutMode::automatic);
    top.excluded[1] = true;
    top.excluded[3] = true;
    screen_layout_compute(&top, &result);
    check(rect_is(&result.rect[0], 0.0f, 180.0f, 960.0f, 720.0f) && rect_is(&result.rect[2], 960.0f, 180.0f, 960.0f, 720.0f) &&
              !result.shown[1] && !result.shown[3],
          "two DS, only TOP: 960 × 720 each");
    ScreenLayoutInput bottom = linked(2, 1920.0f, 1080.0f, ScreenLayoutMode::primary);
    bottom.excluded[0] = true;
    bottom.excluded[2] = true;
    bottom.primary = 2;
    screen_layout_compute(&bottom, &result);
    check(result.primary == 3 && result.shown[3] && !result.shown[1], "only BOTTOM: the primary stays on its console");

    // The other console away: the one left, as a lone DS.
    ScreenLayoutInput left = linked(2, 1920.0f, 1080.0f, ScreenLayoutMode::automatic);
    left.excluded[2] = true;
    left.excluded[3] = true;
    screen_layout_compute(&left, &result);
    check(rect_is(&result.rect[0], 0.0f, 180.0f, 960.0f, 720.0f) && rect_is(&result.rect[1], 960.0f, 180.0f, 960.0f, 720.0f),
          "one console left: its screens as a lone DS's");

    // A gap between the screens and between the consoles; everything stays on the screen.
    ScreenLayoutInput gapped = linked(3, 1280.0f, 720.0f, ScreenLayoutMode::automatic);
    screen_layout_compute_gap_share(&gapped, 0.4f, &result);
    bool inside = true;
    for (uint32_t i = 0; i < 6; i++)
    {
        const ScreenRect* rect = &result.rect[i];
        inside = inside && result.shown[i] && rect->x > -0.6f && rect->y > -0.6f && rect->x + rect->width < 1280.6f &&
                 rect->y + rect->height < 720.6f && near(rect->width, rect->height * 4.0f / 3.0f);
    }
    check(inside, "three DS with a gap: all on the screen, 4:3");
    check(result.rect[1].y - (result.rect[0].y + result.rect[0].height) > 10.0f ||
              result.rect[1].x - (result.rect[0].x + result.rect[0].width) > 10.0f,
          "...and a gap between a console's screens");

    // Integer scaling: whole multiples of 192 lines, on whole pixels.
    ScreenLayoutInput integer = linked(2, 1920.0f, 1080.0f, ScreenLayoutMode::automatic);
    integer.scaling = ScreenLayoutScaling::integer_under;
    screen_layout_compute(&integer, &result);
    check(result.rect[0].height == 384.0f && result.rect[0].width == 512.0f && result.rect[1].y == result.rect[0].y + 384.0f,
          "two DS, INTEGER (UNDER): 2x each screen, touching");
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

// Two DS screens of 256 × 192 with integer VIDEO SCALING.
static ScreenLayoutInput ds_integer(float width, float height, ScreenLayoutMode mode, ScreenLayoutScaling scaling)
{
    ScreenLayoutInput input = ds(width, height, mode);
    input.scaling = scaling;
    input.base_height[0] = 192.0f;
    input.base_height[1] = 192.0f;
    return input;
}

static void test_integer_grids()
{
    ScreenLayoutResult result = {};
    // SIDE BY SIDE on 1280 × 720: 640 × 480 each would be 2.5×.
    ScreenLayoutInput side = ds_integer(1280.0f, 720.0f, ScreenLayoutMode::side_by_side, ScreenLayoutScaling::integer_under);
    screen_layout_compute(&side, &result);
    check(rect_is(&result.rect[0], 128.0f, 168.0f, 512.0f, 384.0f) && rect_is(&result.rect[1], 640.0f, 168.0f, 512.0f, 384.0f),
          "integer UNDER, SIDE BY SIDE: both 2× (512 × 384), touching, centred");
    side.scaling = ScreenLayoutScaling::integer_over;
    screen_layout_compute(&side, &result);
    check(rect_is(&result.rect[0], -128.0f, 72.0f, 768.0f, 576.0f) && rect_is(&result.rect[1], 640.0f, 72.0f, 768.0f, 576.0f),
          "integer OVER, SIDE BY SIDE: both 3×, the block past the edges, centred");

    // TOP / BOTTOM on 1280 × 720: 480 × 360 each would be 1.875×.
    ScreenLayoutInput stacked = ds_integer(1280.0f, 720.0f, ScreenLayoutMode::stacked, ScreenLayoutScaling::integer_under);
    screen_layout_compute(&stacked, &result);
    check(rect_is(&result.rect[0], 512.0f, 168.0f, 256.0f, 192.0f) && rect_is(&result.rect[1], 512.0f, 360.0f, 256.0f, 192.0f),
          "integer UNDER, TOP / BOTTOM: both 1×, touching");
    stacked.scaling = ScreenLayoutScaling::integer_over;
    screen_layout_compute(&stacked, &result);
    check(rect_is(&result.rect[0], 384.0f, -24.0f, 512.0f, 384.0f) && rect_is(&result.rect[1], 384.0f, 360.0f, 512.0f, 384.0f),
          "integer OVER, TOP / BOTTOM: both 2×");

    // AUTO 2 × 2: four GBA consoles (240 × 160) on 1920 × 1080, 810 × 540 each would be 3.375×.
    ScreenLayoutInput four = {};
    four.area.width = 1920.0f;
    four.area.height = 1080.0f;
    four.view_count = 4;
    for (uint32_t i = 0; i < 4; i++)
    {
        four.aspect[i] = 1.5f;
        four.base_height[i] = 160.0f;
    }
    four.scaling = ScreenLayoutScaling::integer_under;
    screen_layout_compute(&four, &result);
    check(result.columns == 2 && result.rows == 2, "integer AUTO: four consoles 2 × 2");
    check(rect_is(&result.rect[0], 240.0f, 60.0f, 720.0f, 480.0f) && rect_is(&result.rect[3], 960.0f, 540.0f, 720.0f, 480.0f),
          "integer UNDER, AUTO 2 × 2: all 3× (720 × 480), one block, centred");
    four.scaling = ScreenLayoutScaling::integer_over;
    screen_layout_compute(&four, &result);
    check(rect_is(&result.rect[0], 0.0f, -100.0f, 960.0f, 640.0f) && rect_is(&result.rect[3], 960.0f, 540.0f, 960.0f, 640.0f),
          "integer OVER, AUTO 2 × 2: all 4×");

    // Different aspects: the primary (a GBA) whole, the GB fills its cell.
    ScreenLayoutInput mixed = {};
    mixed.area.width = 1280.0f;
    mixed.area.height = 720.0f;
    mixed.view_count = 2;
    mixed.aspect[0] = 1.5f;
    mixed.aspect[1] = 10.0f / 9.0f;
    mixed.base_height[0] = 160.0f;
    mixed.base_height[1] = 144.0f;
    mixed.mode = ScreenLayoutMode::side_by_side;
    mixed.scaling = ScreenLayoutScaling::integer_under;
    screen_layout_compute(&mixed, &result);
    check(rect_is(&result.rect[0], 80.0f, 200.0f, 480.0f, 320.0f), "integer, mixed aspects: the primary 2×, centred in its cell");
    check(near(result.rect[1].height, 576.0f), "integer, mixed aspects: another size fills its cell");

    // No lines known, or FILL: as before.
    ScreenLayoutInput unknown = ds(1280.0f, 720.0f, ScreenLayoutMode::side_by_side);
    unknown.scaling = ScreenLayoutScaling::integer_under;
    screen_layout_compute(&unknown, &result);
    check(rect_is(&result.rect[0], 0.0f, 120.0f, 640.0f, 480.0f), "integer without the lines: the views fill");
}

static void test_integer_primary()
{
    ScreenLayoutResult result = {};
    // PRIMARY / SECONDARY on 1280 × 720: the large one would be 960 × 720 (3.75×).
    ScreenLayoutInput both = ds_integer(1280.0f, 720.0f, ScreenLayoutMode::primary_secondary, ScreenLayoutScaling::integer_under);
    screen_layout_compute(&both, &result);
    check(rect_is(&result.rect[0], 96.0f, 72.0f, 768.0f, 576.0f), "integer UNDER, PRIMARY / SECONDARY: the primary 3×");
    check(rect_is(&result.rect[1], 864.0f, 240.0f, 320.0f, 240.0f),
          "integer UNDER, PRIMARY / SECONDARY: the small one fills its place (not integer)");
    both.scaling = ScreenLayoutScaling::integer_over;
    screen_layout_compute(&both, &result);
    check(rect_is(&result.rect[0], 0.0f, -24.0f, 1024.0f, 768.0f), "integer OVER, PRIMARY / SECONDARY: the primary 4×");
    check(rect_is(&result.rect[1], 1024.0f, 264.0f, 256.0f, 192.0f), "integer OVER, PRIMARY / SECONDARY: the small one in what's left");
    both.primary = 1;
    screen_layout_compute(&both, &result);
    check(near(result.rect[1].height, 768.0f) && near(result.rect[0].height, 192.0f), "integer, QUICK SWITCH: BOTTOM 4×");

    // PRIMARY: as the single picture (viewport_compute: 3×, 768 × 576 at 256, 72).
    ScreenLayoutInput solo = ds_integer(1280.0f, 720.0f, ScreenLayoutMode::primary, ScreenLayoutScaling::integer_under);
    screen_layout_compute(&solo, &result);
    check(rect_is(&result.rect[0], 256.0f, 72.0f, 768.0f, 576.0f), "integer UNDER, PRIMARY: 3×, centred");
    solo.scaling = ScreenLayoutScaling::integer_over;
    screen_layout_compute(&solo, &result);
    check(rect_is(&result.rect[0], 128.0f, -24.0f, 1024.0f, 768.0f), "integer OVER, PRIMARY: 4×, past the edges");

    // A size that is already whole stays (720 = 5 × 144, no OVER to 6×).
    ScreenLayoutInput exact = {};
    exact.area.width = 800.0f;
    exact.area.height = 720.0f;
    exact.view_count = 2;
    exact.aspect[0] = 10.0f / 9.0f;
    exact.aspect[1] = 10.0f / 9.0f;
    exact.base_height[0] = 144.0f;
    exact.base_height[1] = 144.0f;
    exact.mode = ScreenLayoutMode::primary;
    exact.scaling = ScreenLayoutScaling::integer_over;
    screen_layout_compute(&exact, &result);
    check(rect_is(&result.rect[0], 0.0f, 0.0f, 800.0f, 720.0f), "integer OVER on an exact fit: stays 5×");
}

// Which views run the shader chain: the primary's size only.
static void test_primary_size()
{
    ScreenLayoutResult result = {};
    ScreenReflow reflow = {};
    reflow.duration_ms = SCREEN_REFLOW_MS;
    ScreenLayoutInput both = ds_integer(1280.0f, 720.0f, ScreenLayoutMode::primary_secondary, ScreenLayoutScaling::integer_under);
    screen_layout_compute(&both, &result);
    screen_reflow_set_target(&reflow, &result, ScreenReflowStyle::slide, 1000);
    check(screen_reflow_primary_size(&reflow, result.primary, 0) && !screen_reflow_primary_size(&reflow, result.primary, 1),
          "PRIMARY / SECONDARY: the chain on the primary only");

    // QUICK SWITCH: the shader follows the large one at once (the target's sizes).
    both.primary = 1;
    screen_layout_compute(&both, &result);
    screen_reflow_set_target(&reflow, &result, ScreenReflowStyle::slide, 2000);
    check(!screen_reflow_primary_size(&reflow, result.primary, 0) && screen_reflow_primary_size(&reflow, result.primary, 1),
          "QUICK SWITCH: the chain moves to BOTTOM");

    ScreenLayoutInput side = ds_integer(1280.0f, 720.0f, ScreenLayoutMode::side_by_side, ScreenLayoutScaling::integer_under);
    screen_layout_compute(&side, &result);
    screen_reflow_set_target(&reflow, &result, ScreenReflowStyle::slide, 3000);
    check(screen_reflow_primary_size(&reflow, result.primary, 0) && screen_reflow_primary_size(&reflow, result.primary, 1),
          "SIDE BY SIDE: the chain on both");

    // PRIMARY: the one sliding away is smaller than the primary (plain);
    // the peek's cross fade swaps two of the same size (both with the chain).
    ScreenLayoutInput solo = ds(1280.0f, 720.0f, ScreenLayoutMode::primary);
    screen_layout_compute(&solo, &result);
    screen_reflow_set_target(&reflow, &result, ScreenReflowStyle::slide, 4000);
    check(!screen_reflow_primary_size(&reflow, result.primary, 1), "PRIMARY: the view sliding out, smaller, goes plain");
    solo.primary = 1;
    screen_layout_compute(&solo, &result);
    screen_reflow_set_target(&reflow, &result, ScreenReflowStyle::fade, 5000);
    check(screen_reflow_primary_size(&reflow, result.primary, 0) && screen_reflow_primary_size(&reflow, result.primary, 1),
          "PRIMARY's peek: both views the primary's size while they cross fade");
}

int main()
{
    test_integer_grids();
    test_integer_primary();
    test_primary_size();
    test_review_fixes();
    test_auto();
    test_modes();
    test_consoles();
    test_gap_and_excluded();
    test_hit();
    test_reflow();
    return test_result("screen layout");
}

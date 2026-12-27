#pragma once
// Where each of a game's views goes on piccolo's screen, and how the views move
// when that changes (feature-viewports, Andrés 2026-12-09/13).
//
// A "view" is one picture piccolo lays out on its own: one screen of a DS
// core that sent RETRO_ENVIRONMENT_SET_VIDEO_VIEWS, or one console of the link
// cable. Both use this one module (uniformity): the layout modes are the
// SCREEN MANAGER's tiles, AUTO is the grid that makes every view biggest, and
// the reflow is the ~350 ms eased move between two layouts.
//
// Consoles with several screens each (two linked DS; Andrés, 2026-12-27: "la C";
// mockup: multi-console-screens): their views come one console after another,
// `group_size` each, and a console's screens stay together. SIDE BY SIDE and
// TOP / BOTTOM say how each console's own screens go, as with one console, and
// the consoles go the other way (Andrés, 2026-12-27: TOP / BOTTOM turned into
// side by side when a second DS came in). The other modes lay out the consoles;
// inside each, its screens go whichever way makes them bigger. PRIMARY is a
// whole console.
//
// Pure math, no window and no clock: the caller passes the area and the time.
// Mockup: docs/mockups/ds-viewports (piccolo-agents).

#include <cstdint>

constexpr uint32_t SCREEN_LAYOUT_MAX_VIEWS = 16;
constexpr uint32_t SCREEN_REFLOW_MS = 350;

// The SCREEN MANAGER's tiles, in its order.
enum class ScreenLayoutMode
{
    automatic,           // AUTO: the grid where each view is biggest
    side_by_side,        // one row
    stacked,             // one column (TOP / BOTTOM for a DS)
    primary_secondary,   // the primary large, the others small beside it
    primary,             // the primary alone
};

// SCREENS, in SCREEN MANAGER while consoles with several screens are linked:
// which of each console's show.
enum class ScreensShown
{
    both,
    top,
    bottom,
};

// VIDEO SCALING on the views (Andrés, 2026-12-16): `fill` makes each view as
// big as its place allows; the integer ones give the primary a whole multiple
// of its lines (base_height), as the single picture: the largest that fits
// its place (UNDER, at least 1×) or the smallest that reaches it (OVER, going
// past it as the single picture goes past the window), centred. The views of
// its size (the grids) get that size too; PRIMARY / SECONDARY's small ones
// don't: they fill their place, keeping their aspect.
enum class ScreenLayoutScaling
{
    fill,
    integer_under,
    integer_over,
};

struct ScreenRect
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

struct ScreenLayoutInput
{
    ScreenRect area = {};                          // where the views may go, in window pixels
    uint32_t view_count = 0;                       // 1..SCREEN_LAYOUT_MAX_VIEWS
    float aspect[SCREEN_LAYOUT_MAX_VIEWS] = {};    // each view's display aspect (width / height), > 0
    bool excluded[SCREEN_LAYOUT_MAX_VIEWS] = {};   // not drawn here (hidden information, a remote seat)
    uint32_t group_size = 1;                       // views per console: view i is of console i / group_size
    ScreenLayoutMode mode = ScreenLayoutMode::automatic;
    uint32_t primary = 0;                          // the large view of primary_secondary and primary (its console's, with groups)
    float gap = 0.0f;                              // SCREEN GAP, pixels between neighbouring views
    ScreenLayoutScaling scaling = ScreenLayoutScaling::fill;
    float base_height[SCREEN_LAYOUT_MAX_VIEWS] = {};   // each view's lines in the core's pixels (0: unknown, no integer)
};

struct ScreenLayoutResult
{
    uint32_t view_count = 0;
    ScreenRect rect[SCREEN_LAYOUT_MAX_VIEWS] = {};
    bool shown[SCREEN_LAYOUT_MAX_VIEWS] = {};      // false: excluded, or not the primary in PRIMARY
    uint32_t columns = 0;                          // the grid the grid modes used (0 otherwise)
    uint32_t rows = 0;
    uint32_t primary = 0;                          // the primary actually used (an excluded one moves on)
};

// Lays the views out. Views keep their order (a DS's TOP before BOTTOM, console 1 before 2).
void screen_layout_compute(const ScreenLayoutInput* input, ScreenLayoutResult* result);

// The same with SCREEN GAP given as a share of a view's height (0: none):
// laid out without a gap, then twice more with the gap that layout's primary
// asks for (close enough: the gap is small next to a view). PRIMARY has no
// gap. The game's views and SCREEN MANAGER's minis both lay out this way.
void screen_layout_compute_gap_share(const ScreenLayoutInput* input, float gap_share, ScreenLayoutResult* result);

// The view under a point, or -1. A later view wins where two overlap.
int32_t screen_layout_hit(const ScreenRect* rects, const float* alpha, uint32_t view_count, float x, float y);

// How a view that wasn't shown comes in (and one that goes, goes).
enum class ScreenReflowStyle
{
    slide,   // layout changes: views slide and resize; one that comes or goes grows from / shrinks to an edge
    fade,    // the PRIMARY peek: the views swap in place with a cross fade
};

struct ScreenReflowView
{
    ScreenRect from = {};
    ScreenRect to = {};
    float from_alpha = 0.0f;
    float to_alpha = 0.0f;
};

struct ScreenReflow
{
    uint32_t view_count = 0;
    ScreenReflowView view[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint64_t start_ms = 0;
    uint32_t duration_ms = SCREEN_REFLOW_MS;   // 0: cut (reduced motion, no animations)
    bool started = false;                      // false until the first target: that one is a cut
};

// The rects and alphas to draw now. A view with alpha 0 is not drawn.
struct ScreenReflowFrame
{
    uint32_t view_count = 0;
    ScreenRect rect[SCREEN_LAYOUT_MAX_VIEWS] = {};
    float alpha[SCREEN_LAYOUT_MAX_VIEWS] = {};
    bool moving = false;                       // still animating: keep redrawing
};

// Starts moving from wherever the views are at now_ms to the new layout.
// Calling it again with the same layout changes nothing (no restart).
void screen_reflow_set_target(ScreenReflow* reflow, const ScreenLayoutResult* target, ScreenReflowStyle style, uint64_t now_ms);
void screen_reflow_frame(const ScreenReflow* reflow, uint64_t now_ms, ScreenReflowFrame* frame);
// Every view straight at its target: the window changed size (a resize, FULLSCREEN), nothing to watch move.
void screen_reflow_cut(ScreenReflow* reflow);
// Whether `view` settles at the primary's size (a grid's views, the primary
// itself) rather than smaller (PRIMARY / SECONDARY's others): those run the
// shader chain, the smaller ones are drawn plain. Settles = the reflow's
// target, or for one going away the size it leaves from.
bool screen_reflow_primary_size(const ScreenReflow* reflow, uint32_t primary, uint32_t view);

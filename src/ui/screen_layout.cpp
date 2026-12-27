#include "screen_layout.h"

#include <cmath>

// The share of the long side the primary takes in PRIMARY / SECONDARY, and how
// big a secondary may get next to it (a third of the primary: "one large, the
// others small", the mockup's 960 + 320 on a 1280 × 720 screen).
static constexpr float PRIMARY_SHARE = 0.75f;
static constexpr float SECONDARY_MAX = 1.0f / 3.0f;
// AUTO keeps the first grid (fewest columns) unless another one is clearly bigger.
static constexpr float AUTO_BETTER_BY = 0.5f;

static ScreenRect fit(float x, float y, float width, float height, float aspect)
{
    // The biggest rect of that aspect inside the cell, centred.
    ScreenRect rect = {};
    if (width <= 0.0f || height <= 0.0f || aspect <= 0.0f)
    {
        rect.x = x;
        rect.y = y;
        return rect;
    }
    rect.width = std::fmin(width, height * aspect);
    rect.height = rect.width / aspect;
    rect.x = x + (width - rect.width) * 0.5f;
    rect.y = y + (height - rect.height) * 0.5f;
    return rect;
}

// Integer scaling for the primary: a whole factor of its lines. Factors from
// divisions (720 / 144 = 4.9999) get this much slack to count as exact.
static constexpr float INTEGER_SLACK = 0.001f;

static bool integer_scaling(const ScreenLayoutInput* input, uint32_t primary)
{
    return input->scaling != ScreenLayoutScaling::fill && input->base_height[primary] > 0.0f;
}

// `height` (the view's size filling its place) at a whole multiple of `base`:
// the largest that fits (UNDER, at least 1×) or the smallest that reaches it (OVER).
static float integer_height(float height, float base, ScreenLayoutScaling scaling)
{
    if (scaling == ScreenLayoutScaling::fill || base <= 0.0f || height <= 0.0f)
    {
        return height;
    }
    float factor = height / base;
    float below = std::floor(factor + INTEGER_SLACK);
    float whole = below;
    if (scaling == ScreenLayoutScaling::integer_over && factor - below > INTEGER_SLACK)
    {
        whole = below + 1.0f;
    }
    return std::fmax(whole, 1.0f) * base;
}

// A fitted rect at the primary's integer size, centred where it was, on whole pixels.
static void integer_rect(const ScreenLayoutInput* input, uint32_t primary, float aspect, ScreenRect* rect)
{
    float centre_x = rect->x + rect->width * 0.5f;
    float centre_y = rect->y + rect->height * 0.5f;
    rect->height = integer_height(rect->height, input->base_height[primary], input->scaling);
    rect->width = std::round(rect->height * aspect);
    rect->x = std::floor(centre_x - rect->width * 0.5f);
    rect->y = std::floor(centre_y - rect->height * 0.5f);
}

static bool same_aspect(const ScreenLayoutInput* input, const uint32_t* order, uint32_t count)
{
    for (uint32_t i = 1; i < count; i++)
    {
        if (std::fabs(input->aspect[order[i]] - input->aspect[order[0]]) > 0.001f)
        {
            return false;
        }
    }
    return true;
}

// The width each view gets in a cols × rows grid when they all share one aspect.
static float uniform_width(const ScreenRect* area, uint32_t cols, uint32_t rows, float aspect, float gap)
{
    float cell_width = (area->width - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols);
    float cell_height = (area->height - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows);
    return std::fmax(0.0f, std::fmin(cell_width, cell_height * aspect));
}

// The total picture area of a grid when the views' aspects differ (each one fitted in its cell).
static float mixed_area(const ScreenLayoutInput* input, const uint32_t* order, uint32_t count, uint32_t cols, uint32_t rows)
{
    const ScreenRect* area = &input->area;
    float gap = input->gap;
    float cell_width = (area->width - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols);
    float cell_height = (area->height - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows);
    float total = 0.0f;
    for (uint32_t i = 0; i < count; i++)
    {
        ScreenRect rect = fit(0.0f, 0.0f, cell_width, cell_height, input->aspect[order[i]]);
        total += rect.width * rect.height;
    }
    return total;
}

static void place_grid(const ScreenLayoutInput* input, const uint32_t* order, uint32_t count, uint32_t cols, uint32_t rows,
                       uint32_t primary, ScreenLayoutResult* result)
{
    const ScreenRect* area = &input->area;
    float gap = input->gap;
    bool integer = integer_scaling(input, primary);
    result->columns = cols;
    result->rows = rows;
    if (same_aspect(input, order, count))
    {
        // One block of equal views, centred: neighbours touch (or sit a gap apart) even
        // when the screen has room to spare, like a DS's two screens. A short last row is centred.
        // Integer scaling: every view at the primary's whole multiple, the block still centred
        // (OVER may take it past the area, as the single picture goes past the window).
        float aspect = input->aspect[order[0]];
        float width = uniform_width(area, cols, rows, aspect, gap);
        float height = width / aspect;
        if (integer)
        {
            height = integer_height(height, input->base_height[primary], input->scaling);
            width = std::round(height * aspect);
        }
        float block_height = static_cast<float>(rows) * height + static_cast<float>(rows - 1) * gap;
        float top = area->y + (area->height - block_height) * 0.5f;
        if (integer)
        {
            top = std::floor(top);
        }
        for (uint32_t i = 0; i < count; i++)
        {
            uint32_t row = i / cols;
            uint32_t column = i % cols;
            uint32_t in_row = count - row * cols < cols ? count - row * cols : cols;
            float row_width = static_cast<float>(in_row) * width + static_cast<float>(in_row - 1) * gap;
            float left = area->x + (area->width - row_width) * 0.5f;
            if (integer)
            {
                left = std::floor(left);
            }
            ScreenRect* rect = &result->rect[order[i]];
            rect->x = left + static_cast<float>(column) * (width + gap);
            rect->y = top + static_cast<float>(row) * (height + gap);
            rect->width = width;
            rect->height = height;
        }
        return;
    }
    // Different aspects: each view fitted in its own cell.
    float cell_width = (area->width - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols);
    float cell_height = (area->height - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows);
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t row = i / cols;
        uint32_t column = i % cols;
        uint32_t in_row = count - row * cols < cols ? count - row * cols : cols;
        float shift = (static_cast<float>(cols - in_row) * (cell_width + gap)) * 0.5f;
        result->rect[order[i]] = fit(area->x + shift + static_cast<float>(column) * (cell_width + gap),
                                     area->y + static_cast<float>(row) * (cell_height + gap), cell_width, cell_height,
                                     input->aspect[order[i]]);
    }
    if (!integer)
    {
        return;
    }
    // Integer scaling: the primary, and the views of its size (its aspect and
    // lines), at its whole multiple in their cells; the others fill theirs.
    float aspect = input->aspect[primary];
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t view = order[i];
        if (std::fabs(input->aspect[view] - aspect) <= 0.001f &&
            std::fabs(input->base_height[view] - input->base_height[primary]) < 0.5f)
        {
            integer_rect(input, primary, aspect, &result->rect[view]);
        }
    }
}

static void auto_grid(const ScreenLayoutInput* input, const uint32_t* order, uint32_t count, uint32_t* cols, uint32_t* rows)
{
    bool uniform = same_aspect(input, order, count);
    float best = -1.0f;
    for (uint32_t c = 1; c <= count; c++)
    {
        uint32_t r = (count + c - 1) / c;
        float score = 0.0f;
        if (uniform)
        {
            score = uniform_width(&input->area, c, r, input->aspect[order[0]], input->gap);
        }
        else
        {
            score = std::sqrt(mixed_area(input, order, count, c, r));
        }
        if (best < 0.0f || score > best + AUTO_BETTER_BY)
        {
            best = score;
            *cols = c;
            *rows = r;
        }
    }
}

static void place_primary_secondary(const ScreenLayoutInput* input, const uint32_t* order, uint32_t count, uint32_t primary,
                                    ScreenLayoutResult* result)
{
    const ScreenRect* area = &input->area;
    float gap = input->gap;
    float aspect = input->aspect[primary];
    uint32_t others = count - 1;
    bool landscape = area->width >= area->height;
    ScreenRect big = {};
    float strip = 0.0f;
    if (landscape)
    {
        // The primary on the left at full height, the others in a strip on its right.
        big.width = std::fmin((area->width - gap) * PRIMARY_SHARE, area->height * aspect);
        big.height = big.width / aspect;
        strip = std::fmin(area->width - big.width - gap, big.width * SECONDARY_MAX);
    }
    else
    {
        // Upright: the primary on top, the others in a strip under it.
        big.height = std::fmin((area->height - gap) * PRIMARY_SHARE, area->width / aspect);
        big.width = big.height * aspect;
        strip = std::fmin(area->height - big.height - gap, big.height * SECONDARY_MAX);
    }
    bool integer = integer_scaling(input, primary);
    if (integer)
    {
        // The primary at a whole multiple; the strip keeps its place (the
        // small views fill it, no integer), within what's left of the area.
        big.height = integer_height(big.height, input->base_height[primary], input->scaling);
        big.width = std::round(big.height * aspect);
        float left = landscape ? area->width - big.width - gap : area->height - big.height - gap;
        strip = std::fmin(strip, left);
    }
    strip = std::fmax(strip, 0.0f);

    // The secondaries, each fitted in its share of the strip, SCREEN GAP between them too.
    float between = gap * static_cast<float>(others - 1);
    ScreenRect small[SCREEN_LAYOUT_MAX_VIEWS] = {};
    float used = 0.0f;   // how much of the strip's depth the secondaries really use
    uint32_t k = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t view = order[i];
        if (view == primary)
        {
            continue;
        }
        if (landscape)
        {
            float cell = std::fmax(area->height - between, 0.0f) / static_cast<float>(others);
            small[view] = fit(0.0f, area->y + static_cast<float>(k) * (cell + gap), strip, cell, input->aspect[view]);
            used = std::fmax(used, small[view].width);
        }
        else
        {
            float cell = std::fmax(area->width - between, 0.0f) / static_cast<float>(others);
            small[view] = fit(area->x + static_cast<float>(k) * (cell + gap), 0.0f, cell, strip, input->aspect[view]);
            used = std::fmax(used, small[view].height);
        }
        k++;
    }

    // The primary and the strip as one group, centred.
    if (landscape)
    {
        float total = big.width + gap + used;
        float left = area->x + (area->width - total) * 0.5f;
        big.y = area->y + (area->height - big.height) * 0.5f;
        if (integer)
        {
            left = std::floor(left);
            big.y = std::floor(big.y);
        }
        big.x = left;
        for (uint32_t i = 0; i < count; i++)
        {
            uint32_t view = order[i];
            if (view != primary)
            {
                small[view].x = left + big.width + gap + (used - small[view].width) * 0.5f;
                result->rect[view] = small[view];
            }
        }
    }
    else
    {
        float total = big.height + gap + used;
        float top = area->y + (area->height - total) * 0.5f;
        big.x = area->x + (area->width - big.width) * 0.5f;
        if (integer)
        {
            top = std::floor(top);
            big.x = std::floor(big.x);
        }
        big.y = top;
        for (uint32_t i = 0; i < count; i++)
        {
            uint32_t view = order[i];
            if (view != primary)
            {
                small[view].y = top + big.height + gap + (used - small[view].height) * 0.5f;
                result->rect[view] = small[view];
            }
        }
    }
    result->rect[primary] = big;
}

static bool view_shown(const ScreenLayoutInput* input, uint32_t view)
{
    return view < input->view_count && view < SCREEN_LAYOUT_MAX_VIEWS && !input->excluded[view] && input->aspect[view] > 0.0f;
}

// An excluded (or missing) primary moves on: to its console's next view, else
// to the first view shown.
static uint32_t shown_primary(const ScreenLayoutInput* input)
{
    if (view_shown(input, input->primary))
    {
        return input->primary;
    }
    uint32_t size = input->group_size > 0 ? input->group_size : 1;
    uint32_t start = input->primary / size * size;
    for (uint32_t i = 0; i < size; i++)
    {
        if (view_shown(input, start + i))
        {
            return start + i;
        }
    }
    for (uint32_t i = 0; i < input->view_count; i++)
    {
        if (view_shown(input, i))
        {
            return i;
        }
    }
    return 0;
}

// Every view on its own.
static void compute_views(const ScreenLayoutInput* input, ScreenLayoutResult* result)
{
    *result = {};
    uint32_t count = input->view_count < SCREEN_LAYOUT_MAX_VIEWS ? input->view_count : SCREEN_LAYOUT_MAX_VIEWS;
    result->view_count = count;

    // The views that go on this screen, in their order.
    uint32_t order[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t shown = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        if (view_shown(input, i))
        {
            order[shown] = i;
            shown++;
        }
    }
    if (shown == 0 || input->area.width <= 0.0f || input->area.height <= 0.0f)
    {
        return;
    }

    uint32_t primary = shown_primary(input);
    result->primary = primary;

    if (input->mode == ScreenLayoutMode::primary || shown == 1)
    {
        result->rect[primary] = fit(input->area.x, input->area.y, input->area.width, input->area.height, input->aspect[primary]);
        if (integer_scaling(input, primary))
        {
            integer_rect(input, primary, input->aspect[primary], &result->rect[primary]);
        }
        result->shown[primary] = true;
        return;
    }
    for (uint32_t i = 0; i < shown; i++)
    {
        result->shown[order[i]] = true;
    }
    if (input->mode == ScreenLayoutMode::primary_secondary)
    {
        place_primary_secondary(input, order, shown, primary, result);
        return;
    }
    uint32_t cols = 1;
    uint32_t rows = 1;
    if (input->mode == ScreenLayoutMode::side_by_side)
    {
        cols = shown;
    }
    else if (input->mode == ScreenLayoutMode::stacked)
    {
        rows = shown;
    }
    else
    {
        auto_grid(input, order, shown, &cols, &rows);
    }
    place_grid(input, order, shown, cols, rows, primary, result);
}

// --- Consoles with several screens --------------------------------------------

// A console's screens that show, in their order.
struct ConsoleBlock
{
    uint32_t view[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t count = 0;
};

// A console's screens, one over the other or side by side, as one view for the
// modes: its aspect, and the lines integer scaling multiplies (a whole multiple
// of them is one of the first screen's). `height`: the block's as last placed,
// which says how much of it SCREEN GAP takes (0: not known yet, no gap).
static void block_outline(const ScreenLayoutInput* input, const ConsoleBlock* block, bool stacked, float height, float* aspect,
                          float* lines)
{
    uint32_t first = block->view[0];
    float gaps = height > 0.0f ? input->gap * static_cast<float>(block->count - 1) / height : 0.0f;   // a share of the height
    float sum = 0.0f;
    for (uint32_t i = 0; i < block->count; i++)
    {
        float one = input->aspect[block->view[i]];
        sum += stacked ? 1.0f / one : one;
    }
    if (!stacked)
    {
        *aspect = sum + gaps;
        *lines = input->base_height[first];
        return;
    }
    *aspect = std::fmax(1.0f - gaps, 0.1f) / sum;
    *lines = input->base_height[first] * input->aspect[first] / *aspect;
}

// The screens in the block's place, centred.
static void place_block(const ScreenLayoutInput* input, const ConsoleBlock* block, bool stacked, const ScreenRect* place,
                        ScreenLayoutResult* result)
{
    float gaps = input->gap * static_cast<float>(block->count - 1);
    float sum = 0.0f;
    for (uint32_t i = 0; i < block->count; i++)
    {
        float one = input->aspect[block->view[i]];
        sum += stacked ? 1.0f / one : one;
    }
    // They share one side: the width when stacked, the height side by side.
    float shared = stacked ? std::fmin(place->width, std::fmax(place->height - gaps, 0.0f) / sum)
                           : std::fmin(place->height, std::fmax(place->width - gaps, 0.0f) / sum);
    float length = shared * sum + gaps;
    float at = stacked ? place->y + (place->height - length) * 0.5f : place->x + (place->width - length) * 0.5f;
    bool whole = input->scaling != ScreenLayoutScaling::fill;   // whole pixels, as integer_rect's
    for (uint32_t i = 0; i < block->count; i++)
    {
        float aspect = input->aspect[block->view[i]];
        ScreenRect rect = {};
        rect.width = stacked ? shared : shared * aspect;
        rect.height = stacked ? shared / aspect : shared;
        rect.x = stacked ? place->x + (place->width - rect.width) * 0.5f : at;
        rect.y = stacked ? at : place->y + (place->height - rect.height) * 0.5f;
        at += (stacked ? rect.height : rect.width) + input->gap;
        if (whole)
        {
            rect.width = std::round(rect.width);
            rect.height = std::round(rect.height);
            rect.x = std::round(rect.x);
            rect.y = std::round(rect.y);
        }
        result->rect[block->view[i]] = rect;
        result->shown[block->view[i]] = true;
    }
}

// The modes over the consoles, each one a block of its screens. SIDE BY SIDE
// and TOP / BOTTOM are the way inside, and the consoles go the other way. AUTO,
// PRIMARY and PRIMARY / SECONDARY try both ways inside and keep the bigger one.
static void compute_consoles(const ScreenLayoutInput* input, const ConsoleBlock* blocks, uint32_t consoles, ScreenLayoutResult* result)
{
    uint32_t primary = shown_primary(input);
    float best = -1.0f;
    for (uint32_t way = 0; way < 2; way++)
    {
        bool stacked = way == 0;
        if ((input->mode == ScreenLayoutMode::side_by_side && stacked) || (input->mode == ScreenLayoutMode::stacked && !stacked))
        {
            continue;
        }
        ScreenLayoutInput outer = *input;
        if (input->mode == ScreenLayoutMode::side_by_side)
        {
            outer.mode = ScreenLayoutMode::stacked;
        }
        else if (input->mode == ScreenLayoutMode::stacked)
        {
            outer.mode = ScreenLayoutMode::side_by_side;
        }
        outer.group_size = 1;
        outer.view_count = consoles;
        outer.primary = primary / input->group_size;
        ScreenLayoutResult placed = {};
        // With a gap, the blocks' shape follows their size: placed, then twice more.
        for (uint32_t pass = 0; pass < (input->gap > 0.0f ? 3u : 1u); pass++)
        {
            for (uint32_t c = 0; c < consoles; c++)
            {
                outer.excluded[c] = blocks[c].count == 0;
                outer.aspect[c] = 1.0f;
                if (blocks[c].count > 0)
                {
                    block_outline(input, &blocks[c], stacked, placed.rect[c].height, &outer.aspect[c], &outer.base_height[c]);
                }
            }
            compute_views(&outer, &placed);
        }
        ScreenLayoutResult made = {};
        made.view_count = input->view_count < SCREEN_LAYOUT_MAX_VIEWS ? input->view_count : SCREEN_LAYOUT_MAX_VIEWS;
        made.primary = primary;
        made.columns = placed.columns;
        made.rows = placed.rows;
        for (uint32_t c = 0; c < consoles; c++)
        {
            if (placed.shown[c])
            {
                place_block(input, &blocks[c], stacked, &placed.rect[c], &made);
            }
        }
        if (made.rect[primary].width > best + AUTO_BETTER_BY)
        {
            best = made.rect[primary].width;
            *result = made;
        }
    }
}

// Two or more consoles with several screens showing.
static bool lays_out_consoles(const ScreenLayoutInput* input, ConsoleBlock* blocks, uint32_t* consoles)
{
    uint32_t size = input->group_size;
    if (size < 2)
    {
        return false;
    }
    uint32_t count = input->view_count < SCREEN_LAYOUT_MAX_VIEWS ? input->view_count : SCREEN_LAYOUT_MAX_VIEWS;
    *consoles = (count + size - 1) / size;
    uint32_t shown = 0;
    bool several = false;
    for (uint32_t c = 0; c < *consoles; c++)
    {
        for (uint32_t s = 0; s < size; s++)
        {
            if (view_shown(input, c * size + s))
            {
                blocks[c].view[blocks[c].count] = c * size + s;
                blocks[c].count++;
            }
        }
        shown += blocks[c].count > 0 ? 1u : 0u;
        several = several || blocks[c].count > 1;
    }
    return shown > 1 && several;
}

void screen_layout_compute(const ScreenLayoutInput* input, ScreenLayoutResult* result)
{
    ConsoleBlock blocks[SCREEN_LAYOUT_MAX_VIEWS] = {};
    uint32_t consoles = 0;
    if (input->area.width > 0.0f && input->area.height > 0.0f && lays_out_consoles(input, blocks, &consoles))
    {
        *result = {};
        compute_consoles(input, blocks, consoles, result);
        return;
    }
    compute_views(input, result);   // one console left with its screens: as a lone DS
}

void screen_layout_compute_gap_share(const ScreenLayoutInput* input, float gap_share, ScreenLayoutResult* result)
{
    ScreenLayoutInput gapped = *input;
    gapped.gap = 0.0f;
    screen_layout_compute(&gapped, result);
    if (gap_share <= 0.0f || (input->mode == ScreenLayoutMode::primary && input->group_size < 2))
    {
        return;
    }
    for (uint32_t pass = 0; pass < 2; pass++)
    {
        gapped.gap = std::floor(result->rect[result->primary].height * gap_share);
        screen_layout_compute(&gapped, result);
    }
}

int32_t screen_layout_hit(const ScreenRect* rects, const float* alpha, uint32_t view_count, float x, float y)
{
    for (uint32_t i = view_count; i > 0; i--)
    {
        const ScreenRect* rect = &rects[i - 1];
        if (alpha[i - 1] > 0.0f && x >= rect->x && y >= rect->y && x < rect->x + rect->width && y < rect->y + rect->height)
        {
            return static_cast<int32_t>(i - 1);
        }
    }
    return -1;
}

// ---------------------------------------------------------------- the reflow

static float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

static bool same_rect(const ScreenRect* a, const ScreenRect* b)
{
    return std::fabs(a->x - b->x) < 0.5f && std::fabs(a->y - b->y) < 0.5f && std::fabs(a->width - b->width) < 0.5f
        && std::fabs(a->height - b->height) < 0.5f;
}

// A rect with no width at the right edge of another: where a view slides out to, and in from.
static ScreenRect edge_of(const ScreenRect* rect)
{
    ScreenRect edge = *rect;
    edge.x = rect->x + rect->width;
    edge.width = 0.0f;
    return edge;
}

void screen_reflow_set_target(ScreenReflow* reflow, const ScreenLayoutResult* target, ScreenReflowStyle style, uint64_t now_ms)
{
    // The views' rects and alphas when the target arrives: where they are now.
    ScreenReflowFrame now = {};
    screen_reflow_frame(reflow, now_ms, &now);

    ScreenReflowView next[SCREEN_LAYOUT_MAX_VIEWS] = {};
    bool changed = !reflow->started || target->view_count != reflow->view_count;
    const ScreenRect* primary_rect = &target->rect[target->primary];
    for (uint32_t i = 0; i < target->view_count; i++)
    {
        ScreenReflowView* view = &next[i];
        bool was_there = i < now.view_count && now.alpha[i] > 0.0f;
        view->to_alpha = target->shown[i] ? 1.0f : 0.0f;
        if (target->shown[i])
        {
            view->to = target->rect[i];
        }
        else if (style == ScreenReflowStyle::fade)
        {
            view->to = *primary_rect;   // fades out where it is replaced
        }
        else
        {
            view->to = edge_of(was_there ? &now.rect[i] : primary_rect);
        }
        if (!target->shown[i] && i < reflow->view_count && reflow->view[i].to_alpha <= 0.0f)
        {
            view->to = reflow->view[i].to;   // already hidden: stays where it went
        }

        if (was_there)
        {
            view->from = now.rect[i];
            view->from_alpha = now.alpha[i];
        }
        else if (style == ScreenReflowStyle::fade)
        {
            view->from = view->to;
            view->from_alpha = 0.0f;
        }
        else
        {
            view->from = edge_of(primary_rect);
            view->from_alpha = 0.0f;
        }

        if (i < reflow->view_count)
        {
            const ScreenReflowView* old = &reflow->view[i];
            if (!same_rect(&old->to, &view->to) || std::fabs(old->to_alpha - view->to_alpha) > 0.001f)
            {
                changed = true;
            }
        }
    }
    if (!changed)
    {
        return;
    }
    if (!reflow->started)
    {
        // The first layout is a cut: nothing was on screen to move from.
        for (uint32_t i = 0; i < target->view_count; i++)
        {
            next[i].from = next[i].to;
            next[i].from_alpha = next[i].to_alpha;
        }
    }
    reflow->view_count = target->view_count;
    for (uint32_t i = 0; i < target->view_count; i++)
    {
        reflow->view[i] = next[i];
    }
    reflow->start_ms = now_ms;
    reflow->started = true;
}

void screen_reflow_cut(ScreenReflow* reflow)
{
    for (uint32_t i = 0; i < reflow->view_count; i++)
    {
        reflow->view[i].from = reflow->view[i].to;
        reflow->view[i].from_alpha = reflow->view[i].to_alpha;
    }
}

// Where a view settles: the reflow's target, or the size one going away leaves from.
static const ScreenRect* settled_rect(const ScreenReflowView* view)
{
    if (view->to.width >= 1.0f && view->to.height >= 1.0f)
    {
        return &view->to;
    }
    return &view->from;
}

bool screen_reflow_primary_size(const ScreenReflow* reflow, uint32_t primary, uint32_t view)
{
    if (primary >= reflow->view_count || view >= reflow->view_count)
    {
        return true;
    }
    const ScreenRect* big = settled_rect(&reflow->view[primary]);
    const ScreenRect* rect = settled_rect(&reflow->view[view]);
    if (big->width < 1.0f || big->height < 1.0f)
    {
        return true;   // nothing to compare with
    }
    // A pixel of slack: the grids' equal views may round apart.
    return rect->width >= big->width - 1.0f && rect->height >= big->height - 1.0f;
}

void screen_reflow_frame(const ScreenReflow* reflow, uint64_t now_ms, ScreenReflowFrame* frame)
{
    *frame = {};
    frame->view_count = reflow->view_count;
    float t = 1.0f;
    if (reflow->duration_ms > 0 && now_ms < reflow->start_ms + reflow->duration_ms)
    {
        t = now_ms <= reflow->start_ms ? 0.0f : static_cast<float>(now_ms - reflow->start_ms) / static_cast<float>(reflow->duration_ms);
        // Moving only if some view goes somewhere (a cut doesn't).
        for (uint32_t i = 0; i < reflow->view_count; i++)
        {
            const ScreenReflowView* view = &reflow->view[i];
            if (!same_rect(&view->from, &view->to) || std::fabs(view->from_alpha - view->to_alpha) > 0.001f)
            {
                frame->moving = true;
            }
        }
    }
    // Ease out (cubic): fast at first, settling at the end.
    float inverse = 1.0f - t;
    float eased = 1.0f - inverse * inverse * inverse;
    for (uint32_t i = 0; i < reflow->view_count; i++)
    {
        const ScreenReflowView* view = &reflow->view[i];
        frame->rect[i].x = lerp(view->from.x, view->to.x, eased);
        frame->rect[i].y = lerp(view->from.y, view->to.y, eased);
        frame->rect[i].width = lerp(view->from.width, view->to.width, eased);
        frame->rect[i].height = lerp(view->from.height, view->to.height, eased);
        frame->alpha[i] = lerp(view->from_alpha, view->to_alpha, eased);
        if (frame->rect[i].width < 0.5f || frame->rect[i].height < 0.5f)
        {
            frame->alpha[i] = 0.0f;
        }
    }
}

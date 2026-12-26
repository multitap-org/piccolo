#include "pad_squares.h"

#include <cmath>

#include "onscreen_pad.h"
#include "pad_shape.h"
#include "retro_ui.h"
#include "touch_ui.h"

constexpr float HELD_FILL_LEAST = 0.5f; // held, it shows at least this solid, as the pad's parts do

void pad_squares_place(PadSquares* squares, const OnscreenPad* pad, bool playing, bool phone, bool in_use, float width, float height)
{
    bool editing = pad->editor.active && !pad->button_window.open;
    squares->shown = editing || (playing && in_use);
    if (!squares->shown)
    {
        squares->held = PadSquare::none;
        return;
    }
    float block = static_cast<float>(touch_ui_scale_for(width, height));
    HudSquaresRoom room;
    room.width = std::floor(width / block);
    room.height = std::floor(height / block);
    room.count = PAD_SQUARE_COUNT;
    room.pad_below = pad->placement.below && (phone || pad->below);
    room.picture_height = pad->placement.picture_height;
    room.frame = &pad->placement.frame;
    room.layout = &pad->layouts.layouts[static_cast<int32_t>(pad->layout)];
    room.extras = &pad->extras;
    squares->whole = hud_squares_rect(&squares->place, &room);
    squares->screen_width = room.width;
    squares->block = block;
    StatsHudRect row = hud_squares_shown(&squares->place, &squares->whole, room.width);
    squares->row = StatsHudRect{row.x * block, row.y * block, row.width * block, row.height * block};
}

// In the row's order, the arrow at either end.
static const PadSquare ORDER[PAD_SQUARE_COUNT] = {PadSquare::gamepad, PadSquare::rotate, PadSquare::statistics, PadSquare::menu};

static StatsHudRect in_window(const PadSquares* squares, StatsHudRect rect)
{
    float block = squares->block;
    return StatsHudRect{rect.x * block, rect.y * block, rect.width * block, rect.height * block};
}

static StatsHudRect square_rect(const PadSquares* squares, uint32_t index)
{
    return in_window(squares, hud_squares_square(&squares->whole, squares->screen_width, index));
}

static StatsHudRect arrow_rect(const PadSquares* squares)
{
    return in_window(squares, hud_squares_arrow(&squares->whole, squares->screen_width));
}

static bool inside(const StatsHudRect* rect, float x, float y)
{
    return x >= rect->x && x < rect->x + rect->width && y >= rect->y && y < rect->y + rect->height;
}

static PadSquare square_at(const PadSquares* squares, float x, float y)
{
    if (!squares->shown)
    {
        return PadSquare::none;
    }
    StatsHudRect arrow = arrow_rect(squares);
    if (inside(&arrow, x, y))
    {
        return PadSquare::arrow;
    }
    for (uint32_t i = 0; !squares->place.folded && i < PAD_SQUARE_COUNT; i++)
    {
        StatsHudRect rect = square_rect(squares, i);
        if (inside(&rect, x, y))
        {
            return ORDER[i];
        }
    }
    return PadSquare::none;
}

PadSquare pad_squares_update(PadSquares* squares, OnscreenPad* pad)
{
    // TouchFinger::owner, compared by address: one for each square, so a finger can't press another's.
    static const char* const OWNERS[] = {"", "touch controls square", "rotate square", "statistics square", "menu square",
                                         "squares' arrow"};
    PadSquare pressed = PadSquare::none;
    squares->held = PadSquare::none;
    for (int32_t i = 0; i < pad->fingers.count; i++)
    {
        TouchFinger* finger = &pad->fingers.fingers[i];
        PadSquare on = square_at(squares, finger->x, finger->y);
        if (on == PadSquare::none)
        {
            continue;
        }
        const char* owner = OWNERS[static_cast<uint32_t>(on)];
        if (finger->began && finger->owner == nullptr)
        {
            finger->owner = owner;
            squares->touch_pressed = squares->touch_shown;
        }
        if (finger->owner == owner)
        {
            squares->held = finger->lifted ? squares->held : on;
            pressed = finger->lifted ? on : pressed;
        }
    }
    return pressed;
}

// --- Drawing ----------------------------------------------------------------

// The face; returns the icon's color, dimmed when what it shows or hides is hidden.
static uint32_t draw_face(const PadSquares* squares, const StatsHudRect* rect, const StatsHudSquaresLook* look, PadSquare square, bool on)
{
    const RetroUiPalette* palette = retro_ui_palette();
    const PadButtonsLook* buttons = &look->buttons;
    bool held = squares->held == square;
    PadCorners corners = {buttons->rounding, look->smooth};
    float fill = held ? std::fmax(buttons->fill, HELD_FILL_LEAST) : buttons->fill;
    PadShape shape = pad_shape(rect->x, rect->y, rect->width, rect->height, squares->block, corners, PadSide::none);
    pad_shape_fill(&shape, retro_ui_color_with_alpha(held ? palette->pad_center_held : palette->pad_center, fill));
    if (buttons->border > 0.0f)
    {
        pad_shape_outline(&shape, retro_ui_color_with_alpha(palette->pad_border, buttons->border));
    }
    float opacity = held ? 1.0f : buttons->labels;
    return retro_ui_color_with_alpha(palette->pad_center_text, on ? opacity : opacity * STATS_HUD_ICON_OFF);
}

void pad_squares_draw(const PadSquares* squares, const StatsHudSquaresLook* look, RetroUiFont* pixel_font)
{
    if (!squares->shown)
    {
        return;
    }
    retro_ui_begin_layer("##pad_squares", pixel_font, static_cast<int32_t>(squares->block), false);
    for (uint32_t i = 0; !squares->place.folded && i < PAD_SQUARE_COUNT; i++)
    {
        StatsHudRect rect = square_rect(squares, i);
        if (ORDER[i] == PadSquare::statistics)
        {
            // All four: there is no connection to show here (Andrés, 2026-12-26: piccoletto's bars).
            stats_hud_bars_draw(&rect, STATS_HUD_BARS, draw_face(squares, &rect, look, ORDER[i], squares->statistics_shown));
            continue;
        }
        UiIcon icon = ORDER[i] == PadSquare::gamepad ? UiIcon::gamepad : ORDER[i] == PadSquare::rotate ? UiIcon::rotate : UiIcon::menu;
        bool on = ORDER[i] != PadSquare::gamepad || squares->touch_shown;
        stats_hud_icon_draw(&rect, icon, draw_face(squares, &rect, look, ORDER[i], on));
    }
    // It points where the others go: to the edge while they show, back from it when they don't.
    StatsHudRect arrow = arrow_rect(squares);
    bool left = hud_squares_left(&squares->whole, squares->screen_width) != squares->place.folded;
    stats_hud_arrow_draw(&arrow, left, draw_face(squares, &arrow, look, PadSquare::arrow, true));
    retro_ui_end_layer();
}

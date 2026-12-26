#include "pad_squares.h"

#include <cmath>

#include "onscreen_pad.h"
#include "pad_shape.h"
#include "retro_ui.h"
#include "touch_ui.h"

constexpr float HELD_FILL_LEAST = 0.5f; // held, it shows at least this solid, as the pad's parts do

constexpr float STEP = STATS_HUD_SQUARE + STATS_HUD_SQUARE_GAP;
constexpr float ROW_WIDTH = static_cast<float>(PAD_SQUARE_COUNT) * STEP - STATS_HUD_SQUARE_GAP;

void pad_squares_place(PadSquares* squares, const OnscreenPad* pad, bool playing, bool phone, float width, float height)
{
    bool editing = pad->editor.active && !pad->button_window.open;
    squares->shown = editing || (playing && (phone || pad->touch_screen || pad->shown));
    if (!squares->shown)
    {
        squares->held = PadSquare::none;
        return;
    }
    float block = static_cast<float>(touch_ui_scale_for(width, height));
    HudSquaresRoom room;
    room.width = std::floor(width / block);
    room.height = std::floor(height / block);
    room.row_width = ROW_WIDTH;
    room.pad_below = pad->placement.below && (phone || pad->below);
    room.picture_height = pad->placement.picture_height;
    room.frame = &pad->placement.frame;
    room.layout = &pad->layouts.layouts[static_cast<int32_t>(pad->layout)];
    room.extras = &pad->extras;
    StatsHudRect row = hud_squares_rect(&squares->place, &room);
    squares->block = block;
    squares->row = StatsHudRect{row.x * block, row.y * block, row.width * block, row.height * block};
}

static StatsHudRect square_rect(const PadSquares* squares, uint32_t index)
{
    StatsHudRect rect = squares->row;
    rect.x += static_cast<float>(index) * STEP * squares->block;
    rect.width = STATS_HUD_SQUARE * squares->block;
    return rect;
}

static PadSquare square_at(const PadSquares* squares, float x, float y)
{
    static const PadSquare ORDER[PAD_SQUARE_COUNT] = {PadSquare::gamepad, PadSquare::rotate, PadSquare::statistics, PadSquare::menu};
    for (uint32_t i = 0; squares->shown && i < PAD_SQUARE_COUNT; i++)
    {
        StatsHudRect rect = square_rect(squares, i);
        if (x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height)
        {
            return ORDER[i];
        }
    }
    return PadSquare::none;
}

PadSquare pad_squares_update(PadSquares* squares, OnscreenPad* pad)
{
    // TouchFinger::owner, compared by address: one for each square, so a finger can't press another's.
    static const char* const OWNERS[] = {"", "touch controls square", "rotate square", "statistics square", "menu square"};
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
static uint32_t draw_face(const PadSquares* squares, const StatsHudRect* rect, const PadLook* look, bool on, bool held)
{
    const RetroUiPalette* palette = retro_ui_palette();
    PadCorners corners = {squares->place.rounding, look->smooth};
    float fill = held ? std::fmax(look->fill, HELD_FILL_LEAST) : look->fill;
    PadShape shape = pad_shape(rect->x, rect->y, rect->width, rect->height, squares->block, corners, PadSide::none);
    pad_shape_fill(&shape, retro_ui_color_with_alpha(held ? palette->pad_center_held : palette->pad_center, fill));
    if (look->border > 0.0f)
    {
        pad_shape_outline(&shape, retro_ui_color_with_alpha(palette->pad_border, look->border));
    }
    float opacity = held ? 1.0f : look->labels;
    return retro_ui_color_with_alpha(palette->pad_center_text, on ? opacity : opacity * STATS_HUD_ICON_OFF);
}

void pad_squares_draw(const PadSquares* squares, const PadLook* look, RetroUiFont* pixel_font)
{
    if (!squares->shown)
    {
        return;
    }
    float block = squares->block;
    retro_ui_begin_layer("##pad_squares", pixel_font, static_cast<int32_t>(block), false);
    StatsHudRect rect = square_rect(squares, 0);
    stats_hud_icon_draw(&rect, block, UiIcon::gamepad, draw_face(squares, &rect, look, squares->touch_shown, squares->held == PadSquare::gamepad));
    rect = square_rect(squares, 1);
    stats_hud_icon_draw(&rect, block, UiIcon::rotate, draw_face(squares, &rect, look, true, squares->held == PadSquare::rotate));
    rect = square_rect(squares, 2);
    // All four: there is no connection to show here (Andrés, 2026-12-26: piccoletto's bars).
    stats_hud_bars_draw(&rect, block, STATS_HUD_BARS, draw_face(squares, &rect, look, squares->statistics_shown, squares->held == PadSquare::statistics));
    rect = square_rect(squares, 3);
    stats_hud_icon_draw(&rect, block, UiIcon::menu, draw_face(squares, &rect, look, true, squares->held == PadSquare::menu));
    retro_ui_end_layer();
}

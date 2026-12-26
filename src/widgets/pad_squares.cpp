#include "pad_squares.h"

#include <cmath>

#include "onscreen_pad.h"
#include "pixel_font_imgui.h"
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

// The face; returns the glyph's color.
static uint32_t draw_face(const StatsHudRect* rect, const PadLook* look, bool lit, bool held, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    float fill = held ? std::fmax(look->fill, HELD_FILL_LEAST) : look->fill;
    retro_ui_layer_rect(rect->x, rect->y, rect->width, rect->height,
                        retro_ui_color_with_alpha(held || lit ? palette->pad_center_held : palette->pad_center, fill));
    if (look->border > 0.0f)
    {
        retro_ui_layer_outline(rect->x, rect->y, rect->width, rect->height, block,
                               retro_ui_color_with_alpha(palette->pad_border, look->border));
    }
    return retro_ui_color_with_alpha(palette->pad_center_text, held ? 1.0f : look->labels);
}

static void draw_gamepad(const StatsHudRect* rect, uint32_t color, float block)
{
    float left = rect->x + std::floor((STATS_HUD_SQUARE - static_cast<float>(STATS_HUD_PAD_ICON_WIDTH)) * 0.5f) * block;
    float top = rect->y + std::floor((STATS_HUD_SQUARE - static_cast<float>(STATS_HUD_PAD_ICON_HEIGHT)) * 0.5f) * block;
    for (uint32_t y = 0; y < STATS_HUD_PAD_ICON_HEIGHT; y++)
    {
        for (uint32_t x = 0; x < STATS_HUD_PAD_ICON_WIDTH; x++)
        {
            if (STATS_HUD_PAD_ICON[y][x] == '#')
            {
                retro_ui_layer_rect(left + static_cast<float>(x) * block, top + static_cast<float>(y) * block, block, block, color);
            }
        }
    }
}

// piccoletto's four bars (Andrés, 2026-12-26), always all of them: no connection to show here.
static void draw_statistics(const StatsHudRect* rect, uint32_t color, float block)
{
    float left = rect->x + std::floor((STATS_HUD_SQUARE - STATS_HUD_BARS_WIDTH) * 0.5f) * block;
    float bottom = rect->y + std::floor((STATS_HUD_SQUARE + STATS_HUD_BARS_HEIGHT) * 0.5f) * block;
    for (uint32_t i = 0; i < STATS_HUD_BARS; i++)
    {
        float at = static_cast<float>(i);
        float height = (STATS_HUD_BAR_LOWEST + STATS_HUD_BAR_STEP * at) * block;
        retro_ui_layer_rect(left + at * (STATS_HUD_BAR_WIDTH + STATS_HUD_BAR_GAP) * block, bottom - height, STATS_HUD_BAR_WIDTH * block, height, color);
    }
}

// One of the pixel font's symbols.
static void draw_symbol(const StatsHudRect* rect, const char* symbol, uint32_t color, float block)
{
    retro_ui_layer_text(rect->x + std::floor((rect->width - retro_ui_layer_text_width(symbol)) * 0.5f),
                        rect->y + std::floor((rect->height - 9.0f * block) * 0.5f), symbol, color);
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
    draw_gamepad(&rect, draw_face(&rect, look, squares->touch_shown, squares->held == PadSquare::gamepad, block), block);
    rect = square_rect(squares, 1);
    draw_symbol(&rect, PIXEL_FONT_UTF8_ROTATE, draw_face(&rect, look, false, squares->held == PadSquare::rotate, block), block);
    rect = square_rect(squares, 2);
    draw_statistics(&rect, draw_face(&rect, look, squares->statistics_shown, squares->held == PadSquare::statistics, block), block);
    rect = square_rect(squares, 3);
    draw_symbol(&rect, PIXEL_FONT_UTF8_MENU, draw_face(&rect, look, false, squares->held == PadSquare::menu, block), block);
    retro_ui_end_layer();
}

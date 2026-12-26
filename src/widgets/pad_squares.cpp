#include "pad_squares.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "onscreen_pad.h"
#include "pixel_font_imgui.h"
#include "retro_ui.h"
#include "settings_file.h"
#include "touch_ui.h"

constexpr uint32_t PROBES = 5;             // points a side of a square looked at for a pad button under it
constexpr float    HELD_FILL_LEAST = 0.5f; // held, it shows at least this solid, as the pad's parts do
constexpr float    PAD_GAP = 4.0f;         // retro pixels between the picture and the pad when the squares are elsewhere

constexpr float STEP = STATS_HUD_SQUARE + STATS_HUD_SQUARE_GAP;
constexpr float ROW_WIDTH = static_cast<float>(PAD_SQUARE_COUNT) * STEP - STATS_HUD_SQUARE_GAP;

static size_t side_of(float width, float height)
{
    return width > height ? 1 : 0;
}

float pad_squares_gap(const PadSquares* squares)
{
    return squares->moved[0] ? PAD_GAP : STATS_HUD_SQUARE + 2.0f * STATS_HUD_SQUARE_MARGIN;
}

// Whether a button of the pad, shown or not, is under the row (retro pixels).
static bool on_pad_button(const OnscreenPad* pad, float x, float y, float screen_width, float screen_height)
{
    const PadLayout* layout = &pad->layouts.layouts[static_cast<int32_t>(pad->layout)];
    uint32_t columns = PROBES * PAD_SQUARE_COUNT;
    for (uint32_t row = 0; row < PROBES; row++)
    {
        for (uint32_t column = 0; column < columns; column++)
        {
            float at_x = x + ROW_WIDTH * static_cast<float>(column) / static_cast<float>(columns - 1);
            float at_y = y + STATS_HUD_SQUARE * static_cast<float>(row) / static_cast<float>(PROBES - 1);
            if (pad_layout_part_at(&pad->placement.frame, layout, at_x, at_y) ||
                pad_extras_at(&pad->extras, at_x, at_y, screen_width, screen_height) >= 0)
            {
                return true;
            }
        }
    }
    return false;
}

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
    float screen_width = std::floor(width / block);
    float screen_height = std::floor(height / block);
    size_t side = side_of(width, height);
    float x = screen_width - STATS_HUD_SQUARE_MARGIN - ROW_WIDTH;
    float y = STATS_HUD_SQUARE_MARGIN;
    if (squares->moved[side])
    {
        x = std::floor(squares->x[side] * (screen_width - ROW_WIDTH));
        y = std::floor(squares->y[side] * (screen_height - STATS_HUD_SQUARE));
    }
    else if (pad->placement.below && (phone || pad->below))
    {
        y += pad->placement.picture_height;
    }
    else
    {
        // Sideways the bottom: the pads have R2 and R1 at the top, and nothing
        // under the face buttons (Andrés, 2026-12-26).
        y = side == 1 ? screen_height - STATS_HUD_SQUARE - STATS_HUD_SQUARE_MARGIN : y;
        float corner = x;
        while (x >= 0.0f && on_pad_button(pad, x, y, screen_width, screen_height))
        {
            x -= STEP;
        }
        x = x < 0.0f ? corner : x;   // the pad covers the whole row: the corner, where they are looked for
    }
    squares->block = block;
    squares->row = StatsHudRect{x * block, y * block, ROW_WIDTH * block, STATS_HUD_SQUARE * block};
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

static float share(float value, float room)
{
    float at = room > 0.0f ? value / room : 0.0f;
    return at < 0.0f ? 0.0f : (at > 1.0f ? 1.0f : at);
}

void pad_squares_move(PadSquares* squares, float dx, float dy, float width, float height)
{
    size_t side = side_of(width, height);
    // (From where they are: the share itself keeps what whole pixels would lose.)
    float room_x = width - squares->row.width;
    float room_y = height - squares->row.height;
    float x = squares->moved[side] ? squares->x[side] * room_x : squares->row.x;
    float y = squares->moved[side] ? squares->y[side] * room_y : squares->row.y;
    squares->moved[side] = true;
    squares->x[side] = share(x + dx, room_x);
    squares->y[side] = share(y + dy, room_y);
}

void pad_squares_reset(PadSquares* squares, float width, float height)
{
    squares->moved[side_of(width, height)] = false;
}

static const char* const SECTION = "squares";
static const char* const KEYS[2][2] = {{"upright_x", "upright_y"}, {"sideways_x", "sideways_y"}};

static bool read_share(const SettingsFile* file, const char* key, float* out)
{
    const char* text = settings_file_get(file, SECTION, key);
    if (text == nullptr)
    {
        return false;
    }
    char* end = nullptr;
    float value = std::strtof(text, &end);
    *out = share(value, 1.0f);
    return end != text;
}

void pad_squares_load(PadSquares* squares, const SettingsFile* file)
{
    for (size_t side = 0; side < 2; side++)
    {
        squares->moved[side] = read_share(file, KEYS[side][0], &squares->x[side]) && read_share(file, KEYS[side][1], &squares->y[side]);
    }
}

void pad_squares_save(const PadSquares* squares, SettingsFile* file)
{
    for (size_t side = 0; side < 2; side++)
    {
        char x[16] = "auto";
        char y[16] = "auto";
        if (squares->moved[side])
        {
            std::snprintf(x, sizeof(x), "%.4f", static_cast<double>(squares->x[side]));
            std::snprintf(y, sizeof(y), "%.4f", static_cast<double>(squares->y[side]));
        }
        settings_file_set(file, SECTION, KEYS[side][0], x);
        settings_file_set(file, SECTION, KEYS[side][1], y);
    }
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

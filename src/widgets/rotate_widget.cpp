#include "rotate_widget.h"

#include "pad_squares.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_ROTATE
#include "retro_ui.h"
#include "stats_hud.h"
#include "touch_header.h"
#include "touch_ui.h"

// --- State ------------------------------------------------------------------

void rotate_widget_device_turned(RotateWidget* widget, bool upright, bool window_upright, bool playing,
                                 uint64_t now_ms)
{
    bool turned = !widget->device_known || widget->device_upright != upright;
    widget->device_known = true;
    widget->device_upright = upright;
    if (turned && playing && upright != window_upright)
    {
        hud_chip_show(&widget->chip, now_ms, ROTATE_WIDGET_SHOWN_MS);
    }
}

void rotate_widget_update(RotateWidget* widget, bool window_upright, bool playing, uint64_t now_ms)
{
    if (!hud_chip_update(&widget->chip, now_ms))
    {
        return;   // not shown, or its time is up
    }
    bool matches = widget->device_known && widget->device_upright == window_upright;
    if (matches || !playing)
    {
        hud_chip_hide(&widget->chip);
    }
}

void rotate_widget_hide(RotateWidget* widget)
{
    hud_chip_hide(&widget->chip);
}

// --- Drawing ----------------------------------------------------------------

bool rotate_widget_draw(HudChip* chip, RetroUiFont* pixel_font, int32_t scale, uint64_t now_ms)
{
    if (!hud_chip_update(chip, now_ms))
    {
        return false;   // no overlay at all while it's hidden
    }
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = scale;
    ui.palette = *retro_ui_palette();
    touch_ui_begin_overlay(&ui, "##rotate_widget");
    // Where HOME's ROTATE is (the header's right icon), left of the game's squares (pad_squares.h).
    constexpr float SQUARES = static_cast<float>(PAD_SQUARE_COUNT + 1) * (STATS_HUD_SQUARE + STATS_HUD_SQUARE_GAP);
    float x = touch_ui_width(&ui) - TOUCH_HEADER_MARGIN - HUD_CHIP_SIZE - SQUARES;
    float y = touch_header_y(&ui);
    bool tapped = hud_chip_draw(chip, &ui, "##rotate_chip", PIXEL_FONT_UTF8_ROTATE, x, y, now_ms);
    touch_ui_end_screen();
    return tapped;
}

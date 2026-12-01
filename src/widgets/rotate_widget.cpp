#include "rotate_widget.h"

#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_ROTATE
#include "retro_ui.h"
#include "touch_header.h"
#include "touch_ui.h"
#include "ui_toolkit.h"

constexpr float CHIP_LIP = 2.0f;   // retro pixels: the chip's darker bottom edge, gone while pressed

// --- State ------------------------------------------------------------------

void rotate_widget_device_turned(RotateWidget* widget, bool upright, bool window_upright, bool playing,
                                 uint64_t now_ms)
{
    bool turned = !widget->device_known || widget->device_upright != upright;
    widget->device_known = true;
    widget->device_upright = upright;
    if (turned && playing && upright != window_upright)
    {
        widget->shown = true;
        widget->since_ms = now_ms;
    }
}

void rotate_widget_update(RotateWidget* widget, bool window_upright, bool playing, uint64_t now_ms)
{
    if (!widget->shown)
    {
        return;
    }
    bool expired = now_ms < widget->since_ms || now_ms - widget->since_ms >= ROTATE_WIDGET_SHOWN_MS;
    bool matches = widget->device_known && widget->device_upright == window_upright;
    if (expired || matches || !playing)
    {
        widget->shown = false;
    }
}

void rotate_widget_hide(RotateWidget* widget)
{
    widget->shown = false;
}

void rotate_widget_state(RotateWidgetState* state, const RotateWidget* widget, uint64_t now_ms)
{
    *state = {};
    state->shown = widget->shown;
    if (!widget->shown || now_ms < widget->since_ms)
    {
        return;
    }
    uint64_t age = now_ms - widget->since_ms;
    uint64_t fade_from = ROTATE_WIDGET_SHOWN_MS - ROTATE_WIDGET_FADE_MS;
    if (age > fade_from)
    {
        float left = 1.0f - static_cast<float>(age - fade_from) / static_cast<float>(ROTATE_WIDGET_FADE_MS);
        state->alpha = left < 0.0f ? 0.0f : left;
    }
}

// --- Drawing ----------------------------------------------------------------

bool rotate_widget_draw(const RotateWidgetState* state, RetroUiFont* pixel_font, const char* id)
{
    if (!state->shown)
    {
        return false;
    }
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = touch_ui_scale_for(screen_width, screen_height);
    ui.palette = *retro_ui_palette();
    touch_ui_begin_overlay(&ui, id);
    // Where HOME's ROTATE is (the header's right icon), a tap-sized square in
    // the HUD state chips' colors: highlight face, darker lip, the glyph.
    float size = TOUCH_HEADER_ICON;
    float x = touch_ui_width(&ui) - TOUCH_HEADER_MARGIN - size;
    float y = touch_header_y(&ui);
    bool held = false;
    bool tapped = touch_ui_area(&ui, "##rotate_chip", x, y, size, size, &held, TouchNav::reachable);
    uint32_t face = retro_ui_color_with_alpha(ui.palette.highlight, state->alpha);
    uint32_t lip = retro_ui_color_with_alpha(retro_ui_color_darker(ui.palette.highlight), state->alpha);
    uint32_t ink = retro_ui_color_with_alpha(ui.palette.text_highlight, state->alpha);
    float top = held ? y + CHIP_LIP : y;
    touch_ui_rect(&ui, x, top, size, size - CHIP_LIP, face);
    if (!held)
    {
        touch_ui_rect(&ui, x, y + size - CHIP_LIP, size, CHIP_LIP, lip);
    }
    float glyph = touch_ui_text_width(&ui, PIXEL_FONT_UTF8_ROTATE, TouchText::big);
    touch_ui_text(&ui, x + (size - glyph) * 0.5f, touch_ui_centered_text_y(&ui, top, size - CHIP_LIP, TouchText::big),
                  PIXEL_FONT_UTF8_ROTATE, ink, TouchText::big);
    touch_ui_end_screen();
    return tapped;
}

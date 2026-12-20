#include "menu_button.h"

#include <cmath>

#include "pixel_font_imgui.h"
#include "retro_ui.h"
#include "stats_hud.h"
#include "touch_ui.h"

constexpr uint32_t PROBES = 5;             // points a side looked at for a pad button under it
constexpr float    HELD_FILL_LEAST = 0.5f; // held, it shows at least this solid, as the pad's parts do

static bool on_pad_button(OnscreenPad* pad, float x, float y, float size)
{
    for (uint32_t row = 0; row < PROBES; row++)
    {
        for (uint32_t column = 0; column < PROBES; column++)
        {
            float across = size * static_cast<float>(column) / static_cast<float>(PROBES - 1);
            float down = size * static_cast<float>(row) / static_cast<float>(PROBES - 1);
            if (onscreen_pad_has(pad, x + across, y + down))
            {
                return true;
            }
        }
    }
    return false;
}

void menu_button_place(MenuButton* button, OnscreenPad* pad, bool playing, float width, float height)
{
    button->shown = playing && !pad->editor.active && (pad->touch_screen || pad->shown);
    if (!button->shown)
    {
        button->held = false;
        return;
    }
    float block = static_cast<float>(touch_ui_scale_for(width, height));
    float corner = width - (STATS_HUD_SQUARE_MARGIN + STATS_HUD_SQUARE) * block;
    float step = (STATS_HUD_SQUARE + STATS_HUD_SQUARE_GAP) * block;
    button->size = STATS_HUD_SQUARE * block;
    button->y = STATS_HUD_SQUARE_MARGIN * block;
    button->x = corner;
    while (button->x >= 0.0f && on_pad_button(pad, button->x, button->y, button->size))
    {
        button->x -= step;
    }
    if (button->x < 0.0f)
    {
        button->x = corner;   // the pad covers the whole top: the corner, where it's looked for
    }
}

bool menu_button_has(const MenuButton* button, float x, float y)
{
    return button->shown && x >= button->x && x < button->x + button->size && y >= button->y && y < button->y + button->size;
}

bool menu_button_update(MenuButton* button, OnscreenPad* pad)
{
    static const char* const OWNER = "menu button";
    bool pressed = false;
    button->held = false;
    for (int32_t i = 0; i < pad->fingers.count; i++)
    {
        TouchFinger* finger = &pad->fingers.fingers[i];
        bool on_it = menu_button_has(button, finger->x, finger->y);
        if (on_it && finger->began && finger->owner == nullptr)
        {
            finger->owner = OWNER;
        }
        if (finger->owner == OWNER && on_it)
        {
            button->held = button->held || !finger->lifted;
            pressed = pressed || finger->lifted;
        }
    }
    return pressed;
}

void menu_button_draw(const MenuButton* button, const PadLook* look, RetroUiFont* pixel_font)
{
    if (!button->shown)
    {
        return;
    }
    const RetroUiPalette* palette = retro_ui_palette();
    float block = button->size / STATS_HUD_SQUARE;
    float fill = button->held ? std::fmax(look->fill, HELD_FILL_LEAST) : look->fill;
    retro_ui_begin_layer("##menu_button", pixel_font, static_cast<int32_t>(block), false);
    retro_ui_layer_rect(button->x, button->y, button->size, button->size,
                        retro_ui_color_with_alpha(button->held ? palette->pad_center_held : palette->pad_center, fill));
    if (look->border > 0.0f)
    {
        retro_ui_layer_outline(button->x, button->y, button->size, button->size, block,
                               retro_ui_color_with_alpha(palette->pad_border, look->border));
    }
    float text_width = retro_ui_layer_text_width(PIXEL_FONT_UTF8_MENU);
    retro_ui_layer_text(button->x + std::floor((button->size - text_width) * 0.5f),
                        button->y + std::floor((button->size - 9.0f * block) * 0.5f), PIXEL_FONT_UTF8_MENU,
                        retro_ui_color_with_alpha(palette->pad_center_text, button->held ? 1.0f : look->labels));
    retro_ui_end_layer();
}

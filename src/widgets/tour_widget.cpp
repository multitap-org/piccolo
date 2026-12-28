#include "tour_widget.h"

#include <cmath>
#include <cstdio>

#include "bottom_sheet.h"   // the buttons
#include "key_text.h"
#include "piccolo_text.h"

// Retro pixels (the mockup's).
constexpr uint32_t DARK = 0xBD080C16u;   // over everything but the target
constexpr float    PADDING = 7.0f;
constexpr float    TITLE_HEIGHT = 15.0f;
constexpr float    BUTTON_GAP = 4.0f;
constexpr float    BUTTON_TOUCH = 24.0f;   // a finger's
constexpr float    NOD = 4.0f;             // the arrow's, away from the target
constexpr uint64_t NOD_MS = 500;

static constexpr KeyTextChip TEXT_CHIP;

// ---------------------------------------------------------------------------
// The arrow

// Pointing up, its rows from the tip: {across, along, how wide, how long}.
static const float ARROW_PARTS[5][4] = {
    {6.0f, 0.0f, 4.0f, 2.0f}, {4.0f, 2.0f, 8.0f, 2.0f}, {2.0f, 4.0f, 12.0f, 2.0f}, {0.0f, 6.0f, 16.0f, 3.0f}, {5.0f, 9.0f, 6.0f, 15.0f},
};

static void draw_arrow_parts(const TourPlace* place, float offset, float block, uint32_t color)
{
    const TourBox* box = &place->arrow_box;
    for (uint32_t i = 0; i < 5; i++)
    {
        const float* part = ARROW_PARTS[i];
        float x = box->x + part[0];
        float y = box->y + part[1];
        float width = part[2];
        float height = part[3];
        if (place->arrow == TourArrow::down)
        {
            y = box->y + TOUR_ARROW_LENGTH - part[1] - part[3];
        }
        else if (place->arrow == TourArrow::left)
        {
            x = box->x + part[1];
            y = box->y + part[0];
            width = part[3];
            height = part[2];
        }
        retro_ui_layer_rect((x + offset) * block, (y + offset) * block, width * block, height * block, color);
    }
}

static void draw_arrow(const TourPlace* target, uint64_t now_ms, float block)
{
    TourPlace place = *target;
    float away = (now_ms / NOD_MS) % 2 == 0 ? 0.0f : NOD;
    place.arrow_box.x += place.arrow == TourArrow::left ? away : 0.0f;
    place.arrow_box.y += place.arrow == TourArrow::up ? away : (place.arrow == TourArrow::down ? -away : 0.0f);
    draw_arrow_parts(&place, 1.0f, block, retro_ui_palette()->panel_dark | 0xFF000000u);   // its shadow
    draw_arrow_parts(&place, 0.0f, block, retro_ui_palette()->lit);
}

// ---------------------------------------------------------------------------
// The dark and the card

// Four bands around the target, with an outline.
static void draw_dark(const RetroUiSpot* spot, float width, float height, float block)
{
    if (!spot->found)
    {
        retro_ui_layer_rect(0.0f, 0.0f, width, height, DARK);
        return;
    }
    float bottom = spot->y + spot->height;
    float right = spot->x + spot->width;
    retro_ui_layer_rect(0.0f, 0.0f, width, spot->y, DARK);
    retro_ui_layer_rect(0.0f, bottom, width, height - bottom, DARK);
    retro_ui_layer_rect(0.0f, spot->y, spot->x, spot->height, DARK);
    retro_ui_layer_rect(right, spot->y, width - right, spot->height, DARK);
    // (Inside the target where that is at the screen's edge.)
    float left_line = std::fmax(spot->x - block, 0.0f);
    float top_line = std::fmax(spot->y - block, 0.0f);
    retro_ui_layer_outline(left_line, top_line, std::fmin(right + block, width) - left_line, std::fmin(bottom + block, height) - top_line,
                           block, retro_ui_palette()->lit);
}

static bool over_button(const BottomSheetButton* button, const UiPointer* pointer)
{
    return pointer->there && pointer->x >= button->x && pointer->x < button->x + button->width && pointer->y >= button->y &&
           pointer->y < button->y + button->height;
}

// Its right end at `right`, or its left one at `left` (`right` below 0).
static bool draw_button(const char* label, float left, float right, float y, float height, bool primary, const UiPointer* pointer,
                        float block, float* edge)
{
    BottomSheetButton button;
    button.label = label;
    button.primary = primary;
    button.width = bottom_sheet_button_width(&button, block);
    button.height = height;
    button.x = right < 0.0f ? left : right - button.width;
    button.y = y;
    button.focused = primary || over_button(&button, pointer);
    bottom_sheet_draw_button(&button, block);
    *edge = button.x;
    return pointer->pressed && over_button(&button, pointer);
}

static TourPress draw_card(const TourWidgetState* state, const TourBox* card, float text_height, const UiPointer* pointer, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    float x = card->x * block;
    float y = card->y * block;
    float width = card->width * block;
    retro_ui_layer_outline(x - block, y - block, width + 2.0f * block, (card->height + 2.0f) * block, block, palette->panel_light);
    retro_ui_layer_rect(x, y, width, card->height * block, palette->panel_face | 0xFF000000u);
    retro_ui_layer_rect(x, y, width, (TITLE_HEIGHT - 1.0f) * block, palette->title_top | 0xFF000000u);
    retro_ui_layer_rect(x, y + (TITLE_HEIGHT - 1.0f) * block, width, block, palette->panel_dark | 0xFF000000u);
    uint32_t on_title = retro_ui_color_on(palette->title_top);
    retro_ui_layer_text(x + PADDING * block, y + 3.0f * block, state->title, on_title);
    char count[32] = {};
    std::snprintf(count, sizeof(count), "%u / %u", state->at + 1, state->count);
    retro_ui_layer_text(x + width - PADDING * block - retro_ui_layer_text_width(count), y + 3.0f * block, count, on_title);
    float text_y = y + (TITLE_HEIGHT + PADDING) * block;
    key_text_draw_lines(state->text, &TEXT_CHIP, x + PADDING * block, text_y, card->width - 2.0f * PADDING, block, palette->text);

    TourPress press = TourPress::none;
    float button_height = (state->touch ? BUTTON_TOUCH : BOTTOM_SHEET_BUTTON) * block;
    float button_y = text_y + (text_height + PADDING) * block;
    float edge = 0.0f;
    bool last = state->at + 1 == state->count;
    if (draw_button(piccolo_text(state->strings, Str::guide_skip), x + PADDING * block, -1.0f, button_y, button_height, false, pointer, block, &edge))
    {
        press = TourPress::skip;
    }
    if (draw_button(piccolo_text(state->strings, last ? Str::tour_done : Str::guide_next), 0.0f, x + width - PADDING * block, button_y,
                    button_height, true, pointer, block, &edge))
    {
        press = TourPress::next;
    }
    if (state->at > 0 &&
        draw_button(piccolo_text(state->strings, Str::guide_back), 0.0f, edge - BUTTON_GAP * block, button_y, button_height, false, pointer,
                    block, &edge))
    {
        press = TourPress::back;
    }
    return press;
}

TourPress tour_widget_draw(const TourWidgetState* state, const RetroUiSpot* spot, const UiPointer* pointer,
                           RetroUiFont* pixel_font, int32_t scale, float screen_width, float screen_height)
{
    float block = static_cast<float>(scale);
    retro_ui_begin_layer("##tour", pixel_font, scale, true);
    draw_dark(spot, screen_width, screen_height, block);
    float width = screen_width / block;
    float height = screen_height / block;
    float text_height = key_text_height(state->text, &TEXT_CHIP, tour_card_width(width) - 2.0f * PADDING);
    float card_height = TITLE_HEIGHT + PADDING + text_height + PADDING + (state->touch ? BUTTON_TOUCH : BOTTOM_SHEET_BUTTON) + PADDING;
    TourBox box = {spot->x / block, spot->y / block, spot->width / block, spot->height / block};
    TourPlace place = tour_place(width, height, spot->found ? &box : nullptr, state->target == TourTarget::menu_item, card_height);
    if (place.arrow != TourArrow::none)
    {
        draw_arrow(&place, state->now_ms, block);
    }
    TourPress press = draw_card(state, &place.card, text_height, pointer, block);
    retro_ui_end_layer();
    return press;
}

// SAVE FILE's sheet (save_file_window.h).

#include "save_file_window.h"

#include <cmath>

#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// Retro pixels (SAVE SLOTS').
constexpr float LINE         = 7.0f;    // a line of the pixel font
constexpr float LINE_GAP     = 3.0f;
constexpr float LINES        = 3.0f * LINE + 2.0f * LINE_GAP;   // a card's three
constexpr float BUTTON_GAP   = 3.0f;
constexpr float TEXT_GAP     = 6.0f;    // a row's text from its buttons
constexpr float TOUCH_BUTTON = 20.0f;   // a button's height for a finger
constexpr float HELP_ROOM    = 16.0f;   // the help line's row, inside the sheet
constexpr float LIST_ROWS    = 3.0f;    // a list asks for this many rows' room (the rest scrolls)

constexpr float HOLD_SECONDS = static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f;

// How the cards are laid out this frame (window pixels).
struct CardLayout
{
    bool  rows = false;
    bool  under = false;          // rows: the buttons under the lines
    float block = 1.0f;
    float button_height = 0.0f;
    float button_width = 0.0f;    // rows, beside the lines: every row's the same
    float row_height = 0.0f;
};

static BottomSheetButton sheet_button(const SaveFileButton* button)
{
    BottomSheetButton drawn;
    drawn.label = button->label.c_str();
    drawn.usable = button->usable;
    drawn.hold = button->hold;
    return drawn;
}

static float name_width(const SaveFileCard* card, float block)
{
    float width = retro_ui_layer_text_width(card->name.c_str());
    return card->badge.empty() ? width : width + TEXT_GAP * block + retro_ui_layer_text_width(card->badge.c_str());
}

// Rows: one button width for all, and whether they fit beside the lines.
static void measure_rows(const SaveFileWindowState* state, CardLayout* layout, float width)
{
    float block = layout->block;
    float text = 0.0f;
    uint32_t most = 0;
    for (size_t c = 0; c < state->cards.size(); c++)
    {
        const SaveFileCard* card = &state->cards[c];
        float name = name_width(card, block);
        float from = retro_ui_layer_text_width(card->from.c_str());
        text = name > text ? name : text;
        text = from > text ? from : text;
        most = card->button_count > most ? card->button_count : most;
        for (uint32_t b = 0; b < card->button_count; b++)
        {
            BottomSheetButton button = sheet_button(&card->buttons[b]);
            float needed = bottom_sheet_button_width(&button, block);
            layout->button_width = needed > layout->button_width ? needed : layout->button_width;
        }
    }
    float buttons = static_cast<float>(most) * (layout->button_width + BUTTON_GAP * block);
    layout->under = 2.0f * BOTTOM_SHEET_CARD_PADDING * block + text + TEXT_GAP * block + buttons > width;
    layout->row_height = (2.0f * BOTTOM_SHEET_CARD_PADDING + LINES) * block;
    if (layout->under)
    {
        layout->row_height += BUTTON_GAP * block + layout->button_height;
    }
}

static void draw_lines(const SaveFileCard* card, float x, float y, float width, float block, bool picked)
{
    const RetroUiPalette* palette = retro_ui_palette();
    float step = (LINE + LINE_GAP) * block;
    retro_ui_layer_clip(x, y - block, width, LINES * block + 2.0f * block);   // (a long name never reaches the buttons)
    retro_ui_layer_text(x, y, card->name.c_str(), picked ? palette->text_highlight : palette->text);
    if (!card->badge.empty())
    {
        float right = x + width - retro_ui_layer_text_width(card->badge.c_str());
        float after = x + retro_ui_layer_text_width(card->name.c_str()) + TEXT_GAP * block;
        retro_ui_layer_text(right > after ? right : after, y, card->badge.c_str(), retro_ui_ring_on(palette->panel_face));
    }
    retro_ui_layer_text(x, y + step, card->when.c_str(), picked ? palette->text_highlight : palette->text);
    retro_ui_layer_text(x, y + 2.0f * step, card->from.c_str(), palette->text_disabled);
    retro_ui_layer_unclip();
}

// One button: its input and its look. Focused or pressed, `action` says so.
static void draw_button(const SaveFileButton* button, uint32_t card, uint32_t index, float x, float y, float width, float height,
                        float block, bool focus_now, SaveFileWindowAction* action)
{
    BottomSheetButton drawn = sheet_button(button);
    drawn.x = x;
    drawn.y = y;
    drawn.width = width;
    drawn.height = height;
    BottomSheetCardInput input;
    retro_ui_push_index(index);
    bottom_sheet_card("##button", x, y, width, height, focus_now, &input);
    bool done = input.pressed && !button->hold;
    if (button->hold && button->usable)
    {
        drawn.held = retro_ui_item_hold(HOLD_SECONDS, &done);
    }
    retro_ui_item_help(button->label.c_str(), button->help.c_str());
    retro_ui_pop_id();
    drawn.focused = input.focused && retro_ui_help_bar_on();
    bottom_sheet_draw_button(&drawn, block);
    bool press = done && button->usable;
    if (press || (input.focused && !action->pressed))
    {
        action->focused = true;
        action->card = card;
        action->button = index;
        action->pressed = press;
    }
}

static void draw_card(const SaveFileWindowState* state, const CardLayout* layout, uint32_t index, float x, float y, float width,
                      float height, bool opening, SaveFileWindowAction* action)
{
    const SaveFileCard* card = &state->cards[index];
    float block = layout->block;
    float padding = BOTTOM_SHEET_CARD_PADDING * block;
    float inner = width - 2.0f * padding;
    float gap = BUTTON_GAP * block;
    bool picked = index == state->picked;
    bottom_sheet_draw_card(x, y, width, height, picked, block);
    float count = static_cast<float>(card->button_count);
    bool beside = layout->rows && !layout->under;
    float buttons = beside ? count * (layout->button_width + gap) : 0.0f;
    draw_lines(card, x + padding, y + padding, inner - buttons, block, picked);

    retro_ui_push_index(index);
    float button_y = y + padding + LINES * block + gap;
    for (uint32_t b = 0; b < card->button_count; b++)
    {
        float at = static_cast<float>(b);
        float button_x = x + padding;
        float button_width = inner;
        float top = button_y + at * (layout->button_height + gap);
        if (beside)
        {
            button_width = layout->button_width;
            button_x = x + width - padding - (count - at) * button_width - (count - 1.0f - at) * gap;
            top = y + std::floor((height - layout->button_height) * 0.5f);
        }
        else if (layout->rows)
        {
            button_width = std::floor((inner - (count - 1.0f) * gap) / count);
            button_x = x + padding + at * (button_width + gap);
            top = button_y;
        }
        draw_button(&card->buttons[b], index, b, button_x, top, button_width, layout->button_height, block,
                    opening && picked && b == 0, action);
    }
    retro_ui_pop_id();
}

// BACK, at the right under the list.
static void draw_back(const SaveFileWindowState* state, const CardLayout* layout, const BottomSheetPlace* place, SaveFileWindowAction* action)
{
    SaveFileButton back;
    back.label = state->back;
    BottomSheetButton drawn = sheet_button(&back);
    float width = bottom_sheet_button_width(&drawn, layout->block);
    width = width < layout->button_width ? layout->button_width : width;
    float y = place->content_y + place->content_height - layout->button_height;
    SaveFileWindowAction pressed;
    draw_button(&back, 0, 0, place->margin + place->inner_width - width, y, width, layout->button_height, layout->block, false, &pressed);
    action->back = pressed.pressed;
}

// The rows, scrolling when they don't fit, and BACK under them.
static void draw_rows(const SaveFileWindowState* state, const CardLayout* layout, const BottomSheetPlace* place, bool opening,
                      SaveFileWindowAction* action)
{
    float room = place->content_height;
    if (!state->back.empty())
    {
        // First: with the focus, and after the list, ImGui would keep it there
        // when a row asks for it.
        draw_back(state, layout, place, action);
        room -= layout->button_height + place->gap;
    }
    float step = layout->row_height + place->gap;
    float contents = static_cast<float>(state->cards.size()) * step - place->gap;
    float width = 0.0f;
    float first = bottom_sheet_begin_list("##list", place->margin, place->content_y, place->inner_width, room, &width);
    for (uint32_t c = 0; c < state->cards.size(); c++)
    {
        draw_card(state, layout, c, place->margin, first + static_cast<float>(c) * step, width, layout->row_height, opening, action);
    }
    bottom_sheet_end_list(contents);
}

static void draw_columns(const SaveFileWindowState* state, const CardLayout* layout, const BottomSheetPlace* place, bool opening,
                         SaveFileWindowAction* action)
{
    float count = static_cast<float>(state->cards.size());
    float width = std::floor((place->inner_width - (count - 1.0f) * place->gap) / count);
    for (uint32_t c = 0; c < state->cards.size(); c++)
    {
        draw_card(state, layout, c, place->margin + static_cast<float>(c) * (width + place->gap), place->content_y, width,
                  place->content_height, opening, action);
    }
}

void save_file_window_draw(const SaveFileWindowState* state, BottomSheet* sheet, RetroUiFont* pixel_font, int32_t scale, bool opening,
                           SaveFileWindowAction* action)
{
    *action = {};
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    CardLayout layout;
    layout.rows = state->list || screen_height > screen_width;
    layout.block = static_cast<float>(scale > 0 ? scale : 1);
    float button = state->touch ? TOUCH_BUTTON : BOTTOM_SHEET_BUTTON;
    layout.button_height = button * layout.block;

    uint32_t most = 0;   // buttons on one card
    for (size_t c = 0; c < state->cards.size(); c++)
    {
        most = state->cards[c].button_count > most ? state->cards[c].button_count : most;
    }
    float card = 2.0f * BOTTOM_SHEET_CARD_PADDING + LINES;
    float content = card + static_cast<float>(most) * (button + BUTTON_GAP);
    if (layout.rows)
    {
        // (As tall as with the buttons under the lines: known only once the font is up.)
        float rows = state->list ? LIST_ROWS : static_cast<float>(state->cards.size());
        content = rows * (card + (state->list ? 0.0f : button + BUTTON_GAP) + BOTTOM_SHEET_GAP);
        content += state->back.empty() ? 0.0f : button + BOTTOM_SHEET_GAP;
    }
    content += retro_ui_help_bar_on() ? HELP_ROOM : 0.0f;
    float needed = 2.0f * BOTTOM_SHEET_MARGIN + BOTTOM_SHEET_HEADER + BOTTOM_SHEET_GAP + content;
    bool first = sheet->last_ms == 0;   // (the window takes the focus once: again, it would take it from the list)
    BottomSheetPlace place;
    bottom_sheet_place(sheet, needed, retro_ui_guide_height(), scale, state->now_ms, &place);
    bottom_sheet_begin_window("##save_file", &place, pixel_font, scale, first);
    bottom_sheet_draw_backdrop(&place);
    bottom_sheet_draw_title(&place, place.inner_width, state->title.c_str(), nullptr);
    if (layout.rows)
    {
        measure_rows(state, &layout, place.inner_width);
        draw_rows(state, &layout, &place, opening, action);
    }
    else if (!state->cards.empty())
    {
        draw_columns(state, &layout, &place, opening, action);
    }
    action->close = bottom_sheet_tapped_over(sheet);
    bottom_sheet_end_window();
}

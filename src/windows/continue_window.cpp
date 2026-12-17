#include "continue_window.h"

#include <cstdio>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"

// In retro pixels.
constexpr float WORDS_GAP = 8.0f;        // between the picture and the words
constexpr float WORDS_WIDTH = 190.0f;    // the words' column
constexpr size_t LABEL_MAX = 160;

// ---------------------------------------------------------------------------
// Drawing

// The card's picture: black, the picture at its aspect in the middle,
// sharp bilinear (the frontend scaled it up by a whole number).
static void draw_picture(const ContinueViewCard* card, float block)
{
    float box_width = CONTINUE_WINDOW_PICTURE_WIDTH * block;
    float box_height = CONTINUE_WINDOW_PICTURE_HEIGHT * block;
    retro_ui_canvas(box_width, box_height);
    retro_ui_canvas_rect(0.0f, 0.0f, box_width, box_height, 0xFF000000u);
    if (card->texture == 0)
    {
        return;
    }
    float width = 0.0f;
    float height = 0.0f;
    continue_view_picture_size(card->aspect_width, card->aspect_height, box_width, box_height, &width, &height);
    float x = static_cast<float>(static_cast<int32_t>((box_width - width) * 0.5f));
    float y = static_cast<float>(static_cast<int32_t>((box_height - height) * 0.5f));
    retro_ui_canvas_image_smooth(card->texture, x, y, width, height, card->u_max, card->v_max, 0xFFFFFFFFu);
}

// The words beside the picture, and the card's buttons under them.
static void draw_words(const ContinueWindow* window, const ContinueWindowState* state, float block,
                       ContinueWindowAction* action)
{
    const ContinueViewCard* card = state->card;
    const RetroUiPalette* palette = retro_ui_palette();
    float column = WORDS_WIDTH * block;
    retro_ui_text_colored(palette->text_highlight, card->game);
    char line[LABEL_MAX] = {};
    if (card->core[0] != '\0' && card->when[0] != '\0')
    {
        std::snprintf(line, sizeof(line), "%s · %s", card->core, card->when);
    }
    else
    {
        std::snprintf(line, sizeof(line), "%s%s", card->core, card->when);
    }
    retro_ui_text_fit(line, column);
    if (card->reason[0] != '\0')
    {
        retro_ui_spacing();
        retro_ui_dim_text_wrapped_at(card->reason, 0.0f);
    }
    retro_ui_spacing();
    // The first button, held when the card says so (RESUME over a newer save): its ring before it.
    char first[LABEL_MAX] = {};
    if (card->first_hold_seconds > 0.0f)
    {
        retro_ui_hold_label(card->first_label, window->hold, first, sizeof(first));
    }
    else
    {
        std::snprintf(first, sizeof(first), "%s", card->first_label);
    }
    if (window->focus_first)
    {
        retro_ui_focus_next();   // the game just chosen: RESUME (or START) at once
    }
    bool pressed = retro_ui_id_button("continue_first", first);
    if (card->first_hold_seconds > 0.0f)
    {
        bool done = false;
        action->hold = retro_ui_item_hold(card->first_hold_seconds, &done);
        if (done)
        {
            action->pressed = card->first;
        }
    }
    else if (pressed)
    {
        action->pressed = card->first;
    }
    if (card->second_label[0] != '\0')
    {
        retro_ui_same_line();
        if (retro_ui_id_button("continue_second", card->second_label))
        {
            action->pressed = card->second;
        }
    }
}

// RECENT with its page arrows, then the page's tiles.
static void draw_shelf(const ContinueWindowState* state, float block, ContinueWindowAction* action)
{
    const ContinueViewShelf* shelf = &state->card->shelf;
    if (shelf->tile_count == 0)
    {
        return;
    }
    retro_ui_spacing();
    retro_ui_separator_text(shelf->header);
    if (shelf->page_count > 1)
    {
        retro_ui_begin_disabled(shelf->page == 0);
        if (retro_ui_id_button("continue_page_left", "\xE2\x97\x80"))   // U+25C0
        {
            action->page_delta = -1;
        }
        retro_ui_end_disabled();
        retro_ui_same_line();
        retro_ui_text_format("%u/%u", shelf->page + 1, shelf->page_count);
        retro_ui_same_line();
        retro_ui_begin_disabled(shelf->page + 1 >= shelf->page_count);
        if (retro_ui_id_button("continue_page_right", "\xE2\x96\xB6"))   // U+25B6
        {
            action->page_delta = 1;
        }
        retro_ui_end_disabled();
    }
    float tile_width = CONTINUE_WINDOW_TILE_WIDTH * block;
    float picture_height = CONTINUE_WINDOW_TILE_HEIGHT * block;
    for (uint32_t i = 0; i < shelf->tile_count; i++)
    {
        const ContinueViewTile* tile = &shelf->tiles[i];
        if (i > 0)
        {
            retro_ui_same_line();
        }
        RetroUiTile shown = {};
        shown.width = tile_width;
        shown.height = picture_height + retro_ui_line_height();
        shown.picture_height = picture_height;
        shown.texture = tile->texture;
        continue_view_picture_size(tile->aspect_width, tile->aspect_height, tile_width, picture_height,
                                   &shown.image_width, &shown.image_height);
        shown.u_max = tile->u_max;
        shown.v_max = tile->v_max;
        shown.empty = tile->core;
        // A click or A moves it to the card (and the shelf around): the focus
        // only browses, or the tile under it would be chosen again each frame.
        shown.pick_on_focus = false;
        char id[24] = {};
        std::snprintf(id, sizeof(id), "continue_tile%u", i);
        char label[LABEL_MAX] = {};
        retro_ui_shown_text(tile->game, label, sizeof(label));
        if (retro_ui_tile(id, label, &shown))
        {
            action->tile_chosen = static_cast<int32_t>(i);
        }
        retro_ui_item_help(tile->game, tile->line);
    }
}

void continue_window_draw(const ContinueWindow* window, const ContinueWindowState* state, RetroUiFont* pixel_font,
                          int32_t scale, ContinueWindowAction* action)
{
    *action = {};
    action->hold = window->hold;
    if (!window->open || state->card == nullptr)
    {
        return;
    }
    float block = static_cast<float>(scale);
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow shown = {};
    shown.id = "continue";
    shown.title = piccolo_text(state->strings, Str::continue_window_title);
    shown.centered_on_open = true;
    shown.focus_on_open = true;
    bool closed = false;
    if (retro_ui_window_begin(&shown, scale, &closed))
    {
        action->closed = closed;
        retro_ui_begin_group();
        draw_picture(state->card, block);
        retro_ui_end_group();
        retro_ui_same_line();
        retro_ui_space(WORDS_GAP * block - retro_ui_item_spacing(), 1.0f);
        retro_ui_same_line();
        retro_ui_begin_group();
        draw_words(window, state, block, action);
        retro_ui_end_group();
        draw_shelf(state, block, action);
        retro_ui_spacing();
        RetroUiEndButton cancel = {};
        cancel.id = "continue_cancel";
        cancel.label = piccolo_text(state->strings, Str::continue_window_cancel);
        if (retro_ui_end_buttons(&cancel, 1, false) == 0)
        {
            action->closed = true;
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

// ---------------------------------------------------------------------------
// Apply

void continue_window_open(ContinueWindow* window)
{
    window->open = true;
    window->hold = 0.0f;
}

void continue_window_close(ContinueWindow* window)
{
    window->open = false;
    window->hold = 0.0f;
}

void continue_window_apply(ContinueWindow* window, const ContinueWindowAction* action)
{
    window->hold = action->hold;
    window->focus_first = action->tile_chosen >= 0;
    if (action->closed)
    {
        continue_window_close(window);
    }
}

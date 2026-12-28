// SAVE SLOTS' sheet (slots_window.h).

#include "slots_window.h"

#include <cmath>
#include <cstdio>

#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "piccolo_text.h"
#include "quick_menu.h"   // an unreadable slot's colors
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// Retro pixels (SCREEN MANAGER's).
constexpr float LINE        = 7.0f;    // a line of the pixel font
constexpr float MIN_PICTURE = 36.0f;   // a card's picture, at least (the sheet grows for it)
constexpr float ROW         = 28.0f;   // upright: a card's height (a row), at most: nine have to fit
constexpr float MIN_ROW     = 18.0f;
constexpr float ROW_PADDING = 3.0f;
constexpr float ROW_TEXT    = 6.0f;    // ...its name from its picture
constexpr float BUTTON_GAP  = 3.0f;    // SAVE from LOAD (PORT MANAGER's chips)
constexpr float TOUCH_BUTTON = 20.0f;  // a button's height for a finger
constexpr float HELP_ROOM   = 16.0f;   // the help line's row, inside the sheet

constexpr float BIG_PADDING = 3.0f;    // the big picture's frame

constexpr float HOLD_SECONDS = static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f;

// The slot's picture in a black box, at its own shape; EMPTY or ERROR without one.
static void draw_picture(const SlotsWindowState* state, const SlotsWindowCard* card, float x, float y, float width, float height,
                         bool words)
{
    const RetroUiPalette* palette = retro_ui_palette();
    if (width <= 0.0f || height <= 0.0f)
    {
        return;
    }
    uint32_t face = card->used ? 0xFF000000u : card->unreadable ? QUICK_MENU_UNREADABLE_FACE : palette->field_face;
    retro_ui_layer_rect(x, y, width, height, face);
    if (card->used && card->picture != 0)
    {
        float aspect = static_cast<float>(card->picture_width) / static_cast<float>(card->picture_height);
        float picture_width = width;
        float picture_height = width / aspect;
        if (picture_height > height)
        {
            picture_height = height;
            picture_width = height * aspect;
        }
        picture_width = std::floor(picture_width);
        picture_height = std::floor(picture_height);
        retro_ui_layer_image(card->picture, x + std::floor((width - picture_width) * 0.5f),
                             y + std::floor((height - picture_height) * 0.5f), picture_width, picture_height, card->u_max, card->v_max,
                             0xFFFFFFFFu);
        return;
    }
    if (!card->used && words)
    {
        const char* why = piccolo_text(state->strings, card->unreadable ? Str::quick_menu_unreadable : Str::quick_menu_empty);
        bottom_sheet_text_centered(x, y + std::floor((height - retro_ui_font_size()) * 0.5f), width, why,
                                   card->unreadable ? QUICK_MENU_UNREADABLE_TEXT : palette->text_disabled);
    }
}

// The line under the picture (centered in (x, width)), or under a row's name
// (from `x`): LATEST or when the slot was saved, all alike (Andrés, 2026-12-26).
static void draw_when(const SlotsWindowState* state, const SlotsWindowCard* card, float x, float y, float width, bool row)
{
    const RetroUiPalette* palette = retro_ui_palette();
    const char* text = card->when;
    uint32_t color = palette->text_disabled;
    if (card->latest)
    {
        text = piccolo_text(state->strings, Str::quick_menu_latest);
    }
    else if (row && !card->used)
    {
        text = piccolo_text(state->strings, card->unreadable ? Str::quick_menu_unreadable : Str::quick_menu_empty);
        color = card->unreadable ? QUICK_MENU_UNREADABLE_TEXT : palette->text_disabled;
    }
    float text_width = retro_ui_layer_text_width(text);
    float left = row || text_width > width ? x : x + std::floor((width - text_width) * 0.5f);   // (too narrow: the card cuts it)
    retro_ui_layer_text(left, y, text, color);
}

// A card's help: what the two keys do there.
static void card_help(const SlotsWindowState* state, const SlotsWindowCard* card, char* out, size_t out_size)
{
    if (card->unreadable)
    {
        std::snprintf(out, out_size, "%s", piccolo_text(state->strings, Str::quick_menu_load_unreadable));
    }
    else if (state->save_key[0] == '\0' || state->load_key[0] == '\0')
    {
        std::snprintf(out, out_size, "%s", piccolo_text(state->strings, Str::slots_help));
    }
    else if (card->used)
    {
        std::snprintf(out, out_size, piccolo_text(state->strings, Str::slots_help_used), state->save_key, state->load_key);
    }
    else
    {
        std::snprintf(out, out_size, piccolo_text(state->strings, Str::slots_help_empty), state->save_key);
    }
}

// Where a card's buttons go, one beside the other (a row) or stacked.
struct CardButtons
{
    float save_x = 0.0f;
    float save_y = 0.0f;
    float load_x = 0.0f;
    float load_y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

static BottomSheetButton save_button(const SlotsWindowState* state, const SlotsWindowCard* card)
{
    BottomSheetButton button;
    button.label = piccolo_text(state->strings, Str::quick_menu_save);
    button.hold = card->used;   // over a save there: held, as QUICK MENU's
    return button;
}

static BottomSheetButton load_button(const SlotsWindowState* state, const SlotsWindowCard* card)
{
    BottomSheetButton button;
    button.label = piccolo_text(state->strings, Str::quick_menu_load);
    button.usable = card->used && !state->no_load;
    return button;
}

// A row: the picture, the name over when it was saved, the buttons at the right end.
static void draw_row(const SlotsWindowState* state, const SlotsWindowCard* card, float x, float y, float width, float height,
                     float block, uint32_t text_color, CardButtons* buttons)
{
    float padding = ROW_PADDING * block;
    float inner = height - 2.0f * padding;
    float picture_width = std::floor(inner * 3.0f / 2.0f);
    draw_picture(state, card, x + padding, y + padding, picture_width, inner, false);
    float text_x = x + padding + picture_width + ROW_TEXT * block;
    float line = LINE * block;
    float text_y = y + std::floor((height - 2.0f * line - 2.0f * block) * 0.5f);
    retro_ui_layer_text(text_x, text_y, card->name, text_color);
    draw_when(state, card, text_x, text_y + line + 2.0f * block, 0.0f, true);

    // Both as wide as the wider one needs (its ring too, so they don't move
    // when the slot fills), no more than what the name leaves.
    SlotsWindowCard used;
    used.used = true;
    BottomSheetButton save = save_button(state, &used);
    BottomSheetButton load = load_button(state, &used);
    float save_width = bottom_sheet_button_width(&save, block);
    float load_width = bottom_sheet_button_width(&load, block);
    float gap = BUTTON_GAP * block;
    float right = x + width - padding;
    float room = std::floor((right - text_x - retro_ui_layer_text_width(card->name) - ROW_TEXT * block - gap) * 0.5f);
    buttons->width = save_width > load_width ? save_width : load_width;
    buttons->width = buttons->width > room ? room : buttons->width;
    buttons->height = inner;
    buttons->load_x = right - buttons->width;
    buttons->save_x = buttons->load_x - gap - buttons->width;
    buttons->save_y = y + padding;
    buttons->load_y = buttons->save_y;
}

static void draw_column(const SlotsWindowState* state, const SlotsWindowCard* card, float x, float y, float width, float height,
                        float block, float gap, uint32_t text_color, CardButtons* buttons)
{
    float padding = BOTTOM_SHEET_CARD_PADDING * block;
    float line = LINE * block;
    float inner = width - 2.0f * padding;
    buttons->width = inner;
    buttons->height = (state->touch ? TOUCH_BUTTON : BOTTOM_SHEET_BUTTON) * block;
    buttons->save_x = x + padding;
    buttons->load_x = x + padding;
    buttons->load_y = y + height - padding - buttons->height;
    buttons->save_y = buttons->load_y - BUTTON_GAP * block - buttons->height;

    bottom_sheet_text_centered(x + padding, y + padding, inner, card->name, text_color);
    float picture_y = y + padding + line + gap;
    float when_y = buttons->save_y - gap - line;
    draw_picture(state, card, x + padding, picture_y, inner, when_y - gap - picture_y, true);
    draw_when(state, card, x + padding, when_y, inner, false);
}

// SAVE and LOAD: their input and their look. What was pressed goes to `action`.
static void card_buttons(const SlotsWindowState* state, const SlotsWindowCard* card, const CardButtons* place, float block,
                         SlotsWindowAction* action, bool* focused, bool* pressed)
{
    const Localization* strings = state->strings;
    *focused = false;
    *pressed = false;
    BottomSheetCardInput input;
    BottomSheetButton save = save_button(state, card);
    save.x = place->save_x;
    save.y = place->save_y;
    save.width = place->width;
    save.height = place->height;
    bottom_sheet_card("##save", save.x, save.y, save.width, save.height, false, &input);
    bool done = input.pressed && !card->used;
    if (card->used)
    {
        save.held = retro_ui_item_hold(HOLD_SECONDS, &done);
    }
    Str save_help = card->used ? Str::slots_save_over_help : Str::slots_save_help;
    retro_ui_item_help(save.label, piccolo_text(strings, save_help));
    save.focused = input.focused && retro_ui_help_bar_on();
    if (input.focused || done)
    {
        action->on = card->used ? SlotsWindowFocus::save_over : SlotsWindowFocus::save;
        action->save = action->save || done;
        *focused = true;
        *pressed = done;
    }
    bottom_sheet_draw_button(&save, block);

    BottomSheetButton load = load_button(state, card);
    load.x = place->load_x;
    load.y = place->load_y;
    load.width = place->width;
    load.height = place->height;
    bottom_sheet_card("##load", load.x, load.y, load.width, load.height, false, &input);
    Str load_help = state->no_load     ? Str::second_no_rewind
                    : card->used       ? Str::quick_menu_load_help
                    : card->unreadable ? Str::quick_menu_load_unreadable
                                       : Str::quick_menu_load_empty;
    retro_ui_item_help(load.label, piccolo_text(strings, load_help));
    load.focused = input.focused && retro_ui_help_bar_on();
    if (input.focused || input.pressed)
    {
        action->on = card->used ? SlotsWindowFocus::load : SlotsWindowFocus::none;
        action->load = action->load || (input.pressed && card->used);
        *focused = true;
        *pressed = *pressed || input.pressed;
    }
    bottom_sheet_draw_button(&load, block);
}

// The picked slot's picture, big, in a card over the sheet that rises with it:
// centered on `center`, inside the sheet's margins. Its pixels a whole number
// of times (sharp), or less where not even one fits. An empty slot has none.
static void draw_big_picture(const SlotsWindowCard* card, const BottomSheet* sheet, const BottomSheetPlace* place, float center)
{
    float padding = BIG_PADDING * place->block;
    float settled_top = place->top - (1.0f - sheet->rise) * place->height;
    float room_width = std::floor(place->inner_width * 0.5f) - 2.0f * padding;
    float room_height = settled_top - place->margin - place->gap - 2.0f * padding;
    if (card->picture == 0 || room_height < MIN_PICTURE * place->block)
    {
        return;
    }
    float width = static_cast<float>(card->picture_width);
    float height = static_cast<float>(card->picture_height);
    float fit = room_width / width < room_height / height ? room_width / width : room_height / height;
    fit = fit >= 1.0f ? std::floor(fit) : fit;
    width = std::floor(width * fit);
    height = std::floor(height * fit);
    float card_width = width + 2.0f * padding;
    float card_height = height + 2.0f * padding;
    float x = std::floor(center - card_width * 0.5f);
    float right = place->margin + place->inner_width - card_width;
    x = x > right ? right : x;
    x = x < place->margin ? place->margin : x;
    float y = place->top - place->gap - card_height;
    retro_ui_layer_clip_screen();
    bottom_sheet_draw_card(x, y, card_width, card_height, true, place->block);
    retro_ui_layer_image(card->picture, x + padding, y + padding, width, height, card->u_max, card->v_max, 0xFFFFFFFFu);
    retro_ui_layer_unclip();
}

void slots_window_draw(const SlotsWindowState* state, BottomSheet* sheet, RetroUiFont* pixel_font, int32_t scale, bool opening,
                       SlotsWindowAction* action)
{
    *action = {};
    if (opening)
    {
        bottom_sheet_open(sheet);
    }
    const RetroUiPalette* palette = retro_ui_palette();
    float block = static_cast<float>(scale > 0 ? scale : 1);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    bool rows = screen_height > screen_width;   // upright (a phone held so), as SCREEN MANAGER's
    constexpr float COUNT = static_cast<float>(SLOTS_WINDOW_COUNT);
    float content = rows ? COUNT * ROW + (COUNT - 1.0f) * BOTTOM_SHEET_GAP
                         : 2.0f * BOTTOM_SHEET_CARD_PADDING + 2.0f * LINE + 3.0f * BOTTOM_SHEET_GAP + MIN_PICTURE +
                               2.0f * (state->touch ? TOUCH_BUTTON : BOTTOM_SHEET_BUTTON) + BUTTON_GAP;
    content += retro_ui_help_bar_on() ? HELP_ROOM : 0.0f;
    float needed = 2.0f * BOTTOM_SHEET_MARGIN + BOTTOM_SHEET_HEADER + BOTTOM_SHEET_GAP + content;
    BottomSheetPlace place;
    bottom_sheet_place(sheet, needed, retro_ui_guide_height(), scale, state->now_ms, &place);
    float gap = place.gap;
    float width = rows ? place.inner_width : std::floor((place.inner_width - (COUNT - 1.0f) * gap) / COUNT);
    bottom_sheet_begin_window("##slots", &place, pixel_font, scale, opening);
    bottom_sheet_draw_backdrop(&place);
    bottom_sheet_draw_title(&place, place.inner_width, piccolo_text(state->strings, Str::slots_title), nullptr);
    float picked_x = place.margin + (rows ? 0.0f : static_cast<float>(state->picked) * (width + gap));
    draw_big_picture(&state->cards[state->picked], sheet, &place, picked_x + width * 0.5f);

    float height = place.content_height;
    if (rows)
    {
        // The sheet has a tallest: the nine rows share what there is.
        height = std::floor((place.content_height - (COUNT - 1.0f) * gap) / COUNT);
        height = height > ROW * block ? ROW * block : height;
        height = height < MIN_ROW * block ? MIN_ROW * block : height;
    }
    retro_ui_layer_clip(place.margin, place.content_y, place.inner_width, place.content_height);
    bool pressed = false;   // a press this frame names the card, over the one with the focus
    for (uint32_t c = 0; c < SLOTS_WINDOW_COUNT; c++)
    {
        const SlotsWindowCard* card = &state->cards[c];
        float at = static_cast<float>(c);
        float x = rows ? place.margin : place.margin + at * (width + gap);
        float y = rows ? place.content_y + at * (height + gap) : place.content_y;
        bool picked = c == state->picked;
        bottom_sheet_draw_card(x, y, width, height, picked, block);
        uint32_t text_color = picked ? palette->text_highlight : palette->text;
        CardButtons buttons;
        retro_ui_layer_clip(x, y, width, height);   // (a narrow card cuts its own text, never the next one's)
        if (rows)
        {
            draw_row(state, card, x, y, width, height, block, text_color, &buttons);
        }
        else
        {
            draw_column(state, card, x, y, width, height, block, gap, text_color, &buttons);
        }
        retro_ui_layer_unclip();
        retro_ui_push_index(c);
        // The card itself: all but its buttons.
        float card_width = rows ? buttons.save_x - x : width;
        float card_height = rows ? height : buttons.save_y - y;
        BottomSheetCardInput input;
        bottom_sheet_card("##card", x, y, card_width, card_height, opening && picked, &input);
        char help[256] = {};
        card_help(state, card, help, sizeof(help));
        retro_ui_item_help(card->name, help);
        SlotsWindowAction here;
        bool button_focused = false;
        bool button_pressed = false;
        card_buttons(state, card, &buttons, block, &here, &button_focused, &button_pressed);
        retro_ui_pop_id();
        here.close = input.pressed;
        here.card = c;
        here.focused = true;
        bool press = input.pressed || button_pressed;
        if (press || (!pressed && (input.focused || button_focused)))
        {
            *action = here;
            pressed = press;
        }
    }
    action->close = action->close || bottom_sheet_tapped_over(sheet);
    retro_ui_layer_unclip();
    bottom_sheet_end_window();
}

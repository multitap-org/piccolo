#include "screen_manager_window.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// Retro pixels.
constexpr float LINE        = 7.0f;    // a line of the pixel font
constexpr float LINE_GAP    = 2.0f;    // between a label's two lines
constexpr float MIN_PICTURE = 36.0f;   // a card's mini, at least (the sheet grows for it)
constexpr float ROW         = 28.0f;   // upright: a card's height (a row)
constexpr float ROW_TEXT    = 6.0f;    // ...its label from its mini

// The layout `mode` of this game's views, drawn small in (x, y, width,
// height): the window as a dark box, each view a block with its letter.
// Nothing around them (Andrés, 2026-12-16: too many borders).
static void draw_mini(const ScreenManagerWindowState* state, ScreenLayoutMode mode, float x, float y, float room_width,
                      float room_height, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    if (room_width <= 0.0f || room_height <= 0.0f)
    {
        return;
    }
    float width = room_width;
    float height = width / state->screen_aspect;
    if (height > room_height)
    {
        height = room_height;
        width = height * state->screen_aspect;
    }
    width = std::floor(width);
    height = std::floor(height);
    float left = std::floor(x + (room_width - width) * 0.5f);
    float top = std::floor(y + (room_height - height) * 0.5f);
    retro_ui_layer_rect(left, top, width, height, retro_ui_color_set_alpha(palette->panel_dark, RETRO_UI_LIT_ALPHA));

    ScreenLayoutInput input = {};
    input.area.width = width;
    input.area.height = height;
    input.view_count = state->view_count;
    for (uint32_t i = 0; i < state->view_count; i++)
    {
        input.aspect[i] = state->aspect[i];
        input.excluded[i] = state->excluded[i];
    }
    input.mode = mode;
    input.primary = state->primary;
    ScreenLayoutResult result = {};
    screen_layout_compute_gap_share(&input, state->gap_share, &result);
    for (uint32_t i = 0; i < result.view_count; i++)
    {
        if (!result.shown[i])
        {
            continue;
        }
        const ScreenRect* rect = &result.rect[i];
        float a_x = std::floor(left + rect->x + block);
        float a_y = std::floor(top + rect->y + block);
        float b_x = std::floor(left + rect->x + rect->width - block);
        float b_y = std::floor(top + rect->y + rect->height - block);
        if (b_x <= a_x || b_y <= a_y)
        {
            continue;
        }
        retro_ui_layer_rect(a_x, a_y, b_x - a_x, b_y - a_y, i == result.primary ? palette->highlight : palette->field_face);
        char name[12] = {};   // room for any uint32_t, so -Wformat-truncation stays quiet
        if (state->ds && state->view_count == 2)
        {
            std::snprintf(name, sizeof(name), "%s", i == 0 ? "T" : "B");
        }
        else
        {
            std::snprintf(name, sizeof(name), "%u", i + 1);
        }
        float name_width = retro_ui_layer_text_width(name);
        if (name_width < b_x - a_x && LINE * block < b_y - a_y)
        {
            uint32_t color = i == result.primary ? retro_ui_color_on(palette->highlight) : retro_ui_color_on(palette->field_face);
            retro_ui_layer_text(std::floor((a_x + b_x - name_width) * 0.5f), std::floor((a_y + b_y - LINE * block) * 0.5f), name, color);
        }
    }
}

// Each card's help.
static Str card_help_text(ScreenLayoutMode mode)
{
    switch (mode)
    {
        case ScreenLayoutMode::side_by_side:
            return Str::screen_manager_help_side_by_side;
        case ScreenLayoutMode::stacked:
            return Str::screen_manager_help_stacked;
        case ScreenLayoutMode::primary_secondary:
            return Str::screen_manager_help_primary_secondary;
        case ScreenLayoutMode::primary:
            return Str::screen_manager_help_primary;
        case ScreenLayoutMode::automatic:
            break;
    }
    return Str::screen_manager_help_auto;
}

// Its help: PRIMARY / SECONDARY and PRIMARY add QUICK SWITCH's keys (and PRIMARY the mouse).
static void card_help(const ScreenManagerWindowState* state, ScreenLayoutMode mode, char* out, size_t out_size)
{
    const char* help = piccolo_text(state->strings, card_help_text(mode));
    const char* mouse = piccolo_text(state->strings, Str::screen_manager_mouse);
    bool keys = state->switch_keys[0] != '\0';
    if (mode == ScreenLayoutMode::primary_secondary && keys)
    {
        std::snprintf(out, out_size, "%s %s: %s", help, state->switch_keys, piccolo_text(state->strings, Str::screen_manager_switch));
    }
    else if (mode == ScreenLayoutMode::primary && keys)
    {
        std::snprintf(out, out_size, "%s %s: %s \xC2\xB7 %s", help, state->switch_keys,
                      piccolo_text(state->strings, Str::screen_manager_switch), mouse);
    }
    else if (mode == ScreenLayoutMode::primary)
    {
        std::snprintf(out, out_size, "%s %s", help, mouse);
    }
    else
    {
        std::snprintf(out, out_size, "%s", help);
    }
}

// A label wider than `width`: cut in two lines at the space nearest its
// middle (SIDE BY SIDE, PRIMARY / SECONDARY on a narrow card). False: one line.
static bool split_label(const char* label, float width, char* first, char* second, size_t size)
{
    if (retro_ui_layer_text_width(label) <= width)
    {
        return false;
    }
    size_t length = std::strlen(label);
    size_t best = 0;
    for (size_t i = 1; i + 1 < length; i++)
    {
        size_t distance = i > length / 2 ? i - length / 2 : length / 2 - i;
        size_t best_distance = best > length / 2 ? best - length / 2 : length / 2 - best;
        if (label[i] == ' ' && (best == 0 || distance < best_distance))
        {
            best = i;
        }
    }
    if (best == 0 || best >= size || length - best >= size)
    {
        return false;
    }
    std::memcpy(first, label, best);
    first[best] = '\0';
    std::snprintf(second, size, "%s", label + best + 1);
    return true;
}

// `text` centered in (x, width), cut at the card's edges.
static void draw_centered(float x, float y, float width, const char* text, uint32_t color)
{
    float text_width = retro_ui_layer_text_width(text);
    float at = text_width < width ? std::floor(x + (width - text_width) * 0.5f) : x;
    retro_ui_layer_text(at, y, text, color);
}

void screen_manager_window_draw(const ScreenManagerWindowState* state, BottomSheet* sheet, RetroUiFont* pixel_font,
                                int32_t scale, bool opening, ScreenManagerWindowAction* action)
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
    // Upright (a phone held so): a row per layout, as PORT MANAGER's ports there.
    bool rows = screen_height > screen_width;
    uint32_t layouts = state->layouts ? piccolo_settings_screen_layout_count() : 0;
    uint32_t cards = layouts + (state->headless ? 1u : 0u);
    if (cards == 0)
    {
        return;
    }
    float pad = BOTTOM_SHEET_CARD_PADDING;
    float content = rows ? static_cast<float>(cards) * ROW + static_cast<float>(cards - 1) * BOTTOM_SHEET_GAP
                         : 2.0f * pad + 2.0f * LINE + LINE_GAP + BOTTOM_SHEET_GAP + MIN_PICTURE;
    float needed = 2.0f * BOTTOM_SHEET_MARGIN + BOTTOM_SHEET_HEADER + BOTTOM_SHEET_GAP + content;
    BottomSheetPlace place;
    bottom_sheet_place(sheet, needed, retro_ui_guide_height(), scale, state->now_ms, &place);
    // (Both up, DEBUG's and the real one: two windows, not one.)
    bottom_sheet_begin_window(state->preview ? "##screen_manager_preview" : "##screen_manager", &place, pixel_font, scale, opening);
    bottom_sheet_draw_backdrop(&place);
    bottom_sheet_draw_title(&place, place.inner_width, piccolo_text(state->strings, Str::screen_manager_title), nullptr);

    float gap = place.gap;
    float padding = pad * block;
    float line = LINE * block;
    float card_width = rows ? place.inner_width
                            : std::floor((place.inner_width - static_cast<float>(cards - 1) * gap) / static_cast<float>(cards));
    float card_height = rows ? ROW * block : place.content_height;
    // Columns: the labels' lines, the same on every card so the minis line up.
    bool two_lines = false;
    for (uint32_t c = 0; c < cards && !rows; c++)
    {
        const char* label = c < layouts ? piccolo_text(state->strings, piccolo_settings_screen_layout_label(piccolo_settings_screen_layout_at(c)))
                                        : piccolo_text(state->strings, Str::screen_manager_headless);
        char first[64] = {};
        char second[64] = {};
        two_lines = two_lines || split_label(label, card_width - 2.0f * padding, first, second, sizeof(first));
    }
    float label_height = two_lines ? 2.0f * line + LINE_GAP * block : line;
    retro_ui_layer_clip(place.margin, place.content_y, place.inner_width, place.content_height);
    for (uint32_t c = 0; c < cards; c++)
    {
        bool headless = c >= layouts;   // the last card: HEADLESS
        ScreenLayoutMode mode = headless ? state->mode : piccolo_settings_screen_layout_at(c);
        // HEADLESS's mini: the screen with nothing on it.
        ScreenManagerWindowState empty = *state;
        empty.view_count = 0;
        const ScreenManagerWindowState* mini = headless ? &empty : state;
        float x = rows ? place.margin : place.margin + static_cast<float>(c) * (card_width + gap);
        float y = rows ? place.content_y + static_cast<float>(c) * (card_height + gap) : place.content_y;
        bool picked = !headless && state->layouts && mode == state->mode;
        bottom_sheet_draw_card(x, y, card_width, card_height, picked, block);
        const char* label = headless ? piccolo_text(state->strings, Str::screen_manager_headless)
                                     : piccolo_text(state->strings, piccolo_settings_screen_layout_label(mode));
        uint32_t text_color = picked ? palette->text_highlight : palette->text;
        retro_ui_layer_clip(x, y, card_width, card_height);   // (a narrow card cuts its own text, never the next one's)
        if (rows)
        {
            // The mini at the left, 16:9 of the row's height; the label after it.
            float mini_height = card_height - 2.0f * padding;
            float mini_width = std::floor(mini_height * 16.0f / 9.0f);
            draw_mini(mini, mode, x + padding, y + padding, mini_width, mini_height, block);
            retro_ui_layer_text(x + padding + mini_width + ROW_TEXT * block, y + std::floor((card_height - line) * 0.5f), label,
                                text_color);
        }
        else
        {
            float inner = card_width - 2.0f * padding;
            char first[64] = {};
            char second[64] = {};
            float label_y = y + padding;
            if (split_label(label, inner, first, second, sizeof(first)))
            {
                draw_centered(x + padding, label_y, inner, first, text_color);
                draw_centered(x + padding, label_y + line + LINE_GAP * block, inner, second, text_color);
            }
            else
            {
                draw_centered(x + padding, label_y + (two_lines ? std::floor((line + LINE_GAP * block) * 0.5f) : 0.0f), inner, label,
                              text_color);
            }
            float mini_y = label_y + label_height + gap;
            draw_mini(mini, mode, x + padding, mini_y, inner, y + card_height - padding - mini_y, block);
        }
        retro_ui_layer_unclip();
        // The focus (the keys, a pad) and the clicks: reaching a card applies its
        // layout; ACCEPT, a click or a tap on it keeps it and closes.
        retro_ui_push_index(c);
        BottomSheetCardInput input;
        bottom_sheet_card("##card", x, y, card_width, card_height, opening && (picked || (headless && layouts == 0)), &input);
        // Its help, as every widget's (Andrés, 2026-12-16: "por uniformidad"): the
        // mouse's tooltip; a pad's or the keys' help line, above the button guide.
        char help[256] = {};
        if (headless)
        {
            std::snprintf(help, sizeof(help), "%s", piccolo_text(state->strings, Str::screen_manager_help_headless));
        }
        else
        {
            card_help(state, mode, help, sizeof(help));
        }
        retro_ui_item_help(label, help);
        retro_ui_pop_id();
        if (headless)
        {
            action->headless = action->headless || input.pressed;   // reaching it does nothing
            action->close = action->close || input.pressed;
            continue;
        }
        if (input.focused || input.pressed)
        {
            action->focused = true;
            action->mode = mode;
        }
        action->close = action->close || input.pressed;
    }
    retro_ui_layer_unclip();
    bottom_sheet_end_window();
}

void screen_labels_draw(const ScreenLabelsView* labels, RetroUiFont* pixel_font, int32_t scale)
{
    bool captions = false;
    for (uint32_t i = 0; i < labels->count; i++)
    {
        captions = captions || labels->caption_alpha[i] > 0.0f;
    }
    if (labels->count == 0 || (labels->alpha <= 0.0f && labels->touch_alpha <= 0.0f && !captions))
    {
        return;
    }
    const RetroUiPalette* palette = retro_ui_palette();
    float block = static_cast<float>(scale > 0 ? scale : 1);
    float line = 7.0f * block;
    float pad = 2.0f * block;
    retro_ui_begin_layer("##screen_labels", pixel_font, scale, false);
    for (uint32_t i = 0; i < labels->count; i++)
    {
        const ScreenRect* rect = &labels->rect[i];
        float shown = labels->view_alpha[i];
        if (shown <= 0.0f || rect->width < 8.0f * block || rect->height < 8.0f * block)
        {
            continue;
        }
        // TOUCH: the whole touch screen dimmed, the word in its middle.
        if (static_cast<int32_t>(i) == labels->touch && labels->touch_alpha > 0.0f && labels->touch_text[0] != '\0')
        {
            float alpha = labels->touch_alpha * shown;
            retro_ui_layer_rect(rect->x, rect->y, rect->width, rect->height, retro_ui_color_with_alpha(0x80000000u, alpha));
            float width = retro_ui_layer_text_width(labels->touch_text);
            retro_ui_layer_text(std::floor(rect->x + (rect->width - width) * 0.5f), std::floor(rect->y + (rect->height - line) * 0.5f),
                                labels->touch_text, retro_ui_color_with_alpha(palette->text_highlight, alpha));
        }
        // The name, a chip at its top left.
        if (labels->alpha > 0.0f && labels->name[i][0] != '\0')
        {
            float alpha = labels->alpha * shown;
            float width = retro_ui_layer_text_width(labels->name[i]) + 2.0f * pad;
            float x = rect->x + 3.0f * block;
            float y = rect->y + 3.0f * block;
            retro_ui_layer_face(x, y, width, line + 2.0f * pad, retro_ui_color_with_alpha(palette->panel_face, alpha));
            retro_ui_layer_text(x + pad, y + pad, labels->name[i], retro_ui_color_with_alpha(palette->text, alpha));
        }
        // CONNECTING, centered on the tracking bar (it leaves with the bar, below the view).
        float caption_y = rect->y + labels->caption_y[i] * rect->height - 0.5f * line;
        if (labels->caption_alpha[i] > 0.0f && labels->caption[0] != '\0' && caption_y + line <= rect->y + rect->height)
        {
            float alpha = labels->caption_alpha[i] * shown;
            float width = retro_ui_layer_text_width(labels->caption);
            retro_ui_layer_text(std::floor(rect->x + (rect->width - width) * 0.5f), std::floor(caption_y), labels->caption,
                                retro_ui_color_with_alpha(palette->text_highlight, alpha));
        }
    }
    retro_ui_end_layer();
}

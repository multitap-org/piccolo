// The button guide's line (button_guide_bar.h).

#include "button_guide_bar.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "piccolo_text.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"   // the hold ring
#include "retro_ui.h"
#include "side_panel.h"   // SIDE_PANEL_GUIDE: the line's height everywhere

// Retro pixels.
constexpr float CHIP_HEIGHT = 11.0f;
constexpr float CHIP_PADDING = 3.0f;
constexpr float CHIP_LIP = 1.0f;
constexpr float KEY_GAP = 2.0f;     // between two keys of one item, and before its word
constexpr float ITEM_GAP = 7.0f;    // between items
constexpr float SIDE_GAP = 5.0f;    // inside the line's ends
constexpr float GLYPH_WIDTH = 9.0f;
constexpr uint32_t LINE_ALPHA = 0xD8000000u;

// The mouse, 9 x 11 retro pixels: '#' its outline, 'l' / 'w' / 'r' its left
// button, wheel and right button (lit when the glyph is theirs).
static const char* const MOUSE_SHAPE[] = {
    "..#####..",
    ".#ll#rr#.",
    "#llwwwrr#",
    "#llwwwrr#",
    "#llwwwrr#",
    "#########",
    "#.......#",
    "#.......#",
    "#.......#",
    ".#.....#.",
    "..#####..",
};
constexpr int32_t MOUSE_ROWS = static_cast<int32_t>(sizeof(MOUSE_SHAPE) / sizeof(MOUSE_SHAPE[0]));

static const char* word_text(const Localization* strings, ButtonGuideWord word)
{
    switch (word)
    {
    case ButtonGuideWord::ok:         return piccolo_text(strings, Str::guide_ok);
    case ButtonGuideWord::pick:       return piccolo_text(strings, Str::guide_pick);
    case ButtonGuideWord::open:       return piccolo_text(strings, Str::guide_open);
    case ButtonGuideWord::back:       return piccolo_text(strings, Str::guide_back);
    case ButtonGuideWord::close:      return piccolo_text(strings, Str::guide_close);
    case ButtonGuideWord::close_list: return piccolo_text(strings, Str::guide_close_list);
    case ButtonGuideWord::game:       return piccolo_text(strings, Str::guide_game);
    case ButtonGuideWord::tabs:       return piccolo_text(strings, Str::guide_tabs);
    case ButtonGuideWord::select:     return piccolo_text(strings, Str::guide_select);
    case ButtonGuideWord::scroll:     return piccolo_text(strings, Str::guide_scroll);
    case ButtonGuideWord::original:   return piccolo_text(strings, Str::guide_original);
    case ButtonGuideWord::no_shader:  return piccolo_text(strings, Str::guide_no_shader);
    case ButtonGuideWord::reset:      return piccolo_text(strings, Str::guide_reset);
    case ButtonGuideWord::reset_every_scope: return piccolo_text(strings, Str::guide_reset_every_scope);
    case ButtonGuideWord::defaults:   return piccolo_text(strings, Str::guide_defaults);
    case ButtonGuideWord::share:      return piccolo_text(strings, Str::guide_share);
    case ButtonGuideWord::copy:       return piccolo_text(strings, Str::guide_copy);
    case ButtonGuideWord::mark:       return piccolo_text(strings, Str::guide_mark);
    case ButtonGuideWord::menu:       return piccolo_text(strings, Str::guide_menu);
    case ButtonGuideWord::actions:    return piccolo_text(strings, Str::guide_actions);
    case ButtonGuideWord::filter:     return piccolo_text(strings, Str::guide_filter);
    case ButtonGuideWord::remap:      return piccolo_text(strings, Str::guide_remap);
    case ButtonGuideWord::restart:    return piccolo_text(strings, Str::guide_restart);
    case ButtonGuideWord::reset_all:  return piccolo_text(strings, Str::guide_reset_all);
    case ButtonGuideWord::start_now:  return piccolo_text(strings, Str::guide_start_now);
    case ButtonGuideWord::skip:       return piccolo_text(strings, Str::guide_skip);
    case ButtonGuideWord::restore:    return piccolo_text(strings, Str::guide_restore);
    case ButtonGuideWord::move_port:  return piccolo_text(strings, Str::guide_move_port);
    case ButtonGuideWord::quick_switch: return piccolo_text(strings, Str::input_action_hotkey_quick_switch_next);
    case ButtonGuideWord::link:       return piccolo_text(strings, Str::guide_link);
    case ButtonGuideWord::cycle_linked_port: return piccolo_text(strings, Str::guide_cycle_linked_port);
    case ButtonGuideWord::split: return piccolo_text(strings, Str::guide_split);
    case ButtonGuideWord::gui:   return piccolo_text(strings, Str::guide_gui);
    case ButtonGuideWord::grab:  return piccolo_text(strings, Str::guide_grab);
    case ButtonGuideWord::drop:  return piccolo_text(strings, Str::guide_drop);
    case ButtonGuideWord::start_console: return piccolo_text(strings, Str::ports_start);
    case ButtonGuideWord::stop_console:  return piccolo_text(strings, Str::ports_stop);
    }
    return "";
}

static float text_width(const char* text, float block)
{
    return retro_ui_layer_text_width(text) / block;
}

// The key's ink (its measured width less the last letter's 1-pixel gap) plus
// the padding on each side: centred exactly (a letter is 5 wide, the chip odd).
static float chip_width(const char* key, float block)
{
    return text_width(key, block) - 1.0f + 2.0f * CHIP_PADDING;
}

// How far this item's own button is held (0: not): REMAP's and LINK's their
// own holds, the others BACK's (never a compare: it acts while held).
static float item_held(const ButtonGuideBarState* state, const ButtonGuideItem* item)
{
    if (item->hold && (item->word == ButtonGuideWord::link || item->word == ButtonGuideWord::split))
    {
        return state->link_held;
    }
    if (item->hold && item->word == ButtonGuideWord::gui)
    {
        return state->gui_held;
    }
    if (!item->hold || item->word == ButtonGuideWord::original || item->word == ButtonGuideWord::defaults ||
        item->word == ButtonGuideWord::reset || item->word == ButtonGuideWord::reset_every_scope)
    {
        return 0.0f;
    }
    return item->word == ButtonGuideWord::remap ? state->remap_held : state->held;
}

// A held item's last key chip holds its ring, right after the key (Andrés,
// 2026-12-16: "el ring puede ir dentro del chip"): "[B o] CLOSE". An item with
// no key chip has it after its word.
static const char* key_text(const ButtonGuideItem* item, uint32_t k, float held, char* out, size_t out_size)
{
    if (!item->hold || k + 1 != item->key_count)
    {
        return item->keys[k];
    }
    char ring[4] = {};
    pixel_font_imgui_hold_ring(held, ring);
    std::snprintf(out, out_size, "%s%s", item->keys[k], ring);
    return out;
}

static float item_width(const ButtonGuideBarState* state, const ButtonGuideItem* item, float block)
{
    float width = 0.0f;
    if (item->glyph != ButtonGuideGlyph::none)
    {
        width += GLYPH_WIDTH + KEY_GAP;
    }
    for (uint32_t k = 0; k < item->key_count; k++)
    {
        char key[48] = {};
        width += chip_width(key_text(item, k, 0.0f, key, sizeof(key)), block) + KEY_GAP;
    }
    width += text_width(word_text(state->strings, item->word), block);
    if (item->hold && item->key_count == 0)
    {
        width += KEY_GAP + text_width(PIXEL_FONT_UTF8_HOLD_RING, block);   // no chip: after the word
    }
    return width;
}

static float line_width(const ButtonGuideBarState* state, const ButtonGuideItem* items, uint32_t count, float block)
{
    float width = 2.0f * SIDE_GAP;
    if (state->retropad && count > 0)
    {
        width += ITEM_GAP + text_width(piccolo_text(state->strings, Str::guide_retropad), block);
    }
    for (uint32_t i = 0; i < count; i++)
    {
        width += item_width(state, &items[i], block) + (i > 0 ? ITEM_GAP : 0.0f);
    }
    return width;
}

static void remove_item(ButtonGuideItem* items, uint32_t* count, uint32_t index)
{
    for (uint32_t i = index; i + 1 < *count; i++)
    {
        items[i] = items[i + 1];
    }
    (*count)--;
}

// What doesn't fit goes: the extra items, then from the end.
static void fit(const ButtonGuideBarState* state, ButtonGuideItem* items, uint32_t* count, float room, float block)
{
    while (*count > 0 && line_width(state, items, *count, block) > room)
    {
        uint32_t index = *count - 1;
        for (uint32_t i = 0; i < *count; i++)
        {
            index = items[i].extra ? i : index;
        }
        remove_item(items, count, index);
    }
}

static void draw_mouse(ButtonGuideGlyph glyph, float x, float y, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    char lit = glyph == ButtonGuideGlyph::mouse_left ? 'l' : glyph == ButtonGuideGlyph::mouse_wheel ? 'w' : 'r';
    for (int32_t row = 0; row < MOUSE_ROWS; row++)
    {
        for (int32_t column = 0; MOUSE_SHAPE[row][column] != '\0'; column++)
        {
            char part = MOUSE_SHAPE[row][column];
            if (part == '.')
            {
                continue;
            }
            uint32_t color = part == '#' ? palette->text : palette->panel_dark;
            if (part == lit)
            {
                color = palette->check;
            }
            retro_ui_layer_rect((x + static_cast<float>(column)) * block, (y + static_cast<float>(row)) * block, block, block,
                                color);
        }
    }
}

// A key's chip; a face button in the theme's color for it (r2a074).
static void draw_chip(const char* key, ButtonGuideFace face, bool lit, float x, float y, float width, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    uint32_t color = face == ButtonGuideFace::a   ? palette->face_a
                     : face == ButtonGuideFace::b ? palette->face_b
                     : face == ButtonGuideFace::x ? palette->face_x
                     : face == ButtonGuideFace::y ? palette->face_y
                                                  : palette->button_face;
    color = lit ? palette->highlight : color;
    uint32_t label = lit ? palette->text_highlight : (face == ButtonGuideFace::none ? palette->button_text : retro_ui_color_on(color));
    retro_ui_layer_lipped_face(x * block, y * block, width * block, CHIP_HEIGHT * block, CHIP_LIP * block, color,
                               retro_ui_color_darker(color));
    retro_ui_layer_text((x + CHIP_PADDING) * block, (y + 1.0f) * block, key, label);
}

static void draw_background(float x, float top, float width, float block)
{
    retro_ui_layer_rect(x * block, top * block, width * block, SIDE_PANEL_GUIDE * block,
                        (retro_ui_palette()->panel_dark & 0x00FFFFFFu) | LINE_ALPHA);
}

// PRESS ENTER OR START TO PLAY; the gamepad's alone where both don't fit.
// A line of text at the right, in the items' place.
static void draw_text(const char* text, float ring, float right, float screen_height, float block, bool background)
{
    // The ring: the pixel font's spinner frame for `ring` (REMAP ALL's step: SKIPPING IN 3).
    char glyph[4] = {};
    if (ring >= 0.0f)
    {
        float done = ring > 1.0f ? 1.0f : ring;
        uint32_t frame = static_cast<uint32_t>(done * static_cast<float>(PIXEL_FONT_SPINNER_FRAMES - 1) + 0.5f);
        glyph[0] = static_cast<char>(0xEE);
        glyph[1] = static_cast<char>(0x80);
        glyph[2] = static_cast<char>(0x80 + frame);
    }
    float ring_width = glyph[0] != '\0' ? text_width(glyph, block) + 4.0f : 0.0f;
    float top = std::floor(screen_height) - SIDE_PANEL_GUIDE;
    float width = ring_width + text_width(text, block) + 2.0f * SIDE_GAP;
    float x = std::floor(right - width);
    if (!background)
    {
        draw_background(x, top, width, block);
    }
    float text_y = top + std::floor((SIDE_PANEL_GUIDE - CHIP_HEIGHT) * 0.5f) + 1.0f;
    if (glyph[0] != '\0')
    {
        // The whole ring dim, the part done over it in the pad's held yellow (frame 0 alone is one pixel).
        char full[4] = {static_cast<char>(0xEE), static_cast<char>(0x80), static_cast<char>(0x80 + PIXEL_FONT_SPINNER_FRAMES - 1), 0};
        retro_ui_layer_text((x + SIDE_GAP) * block, text_y * block, full, 0x55FFDC50u);
        retro_ui_layer_text((x + SIDE_GAP) * block, text_y * block, glyph, 0xFFFFDC50u);
    }
    retro_ui_layer_text((x + SIDE_GAP + ring_width) * block, text_y * block, text, retro_ui_palette()->text_highlight);
}

static void draw_play(const ButtonGuideBarState* state, float left, float right, float screen_height, float block, bool background)
{
    char text[128] = {};
    bool keyboard = state->play_keyboard[0] != '\0';
    bool gamepad = state->play_gamepad[0] != '\0';
    bool fits = false;
    // RESUME: the keyboard's key is pressed, the gamepad's back held (as the line's GAME): "B o", its
    // hold ring after it, filling while held (no "HOLD" word; Andrés, 2026-12-16). Formats without
    // the ring's %s leave it out.
    char ring[4] = {};
    pixel_font_imgui_hold_ring(state->held, ring);
    Str both = state->resume ? Str::guide_resume_both : Str::guide_play_both;
    if (keyboard && gamepad)
    {
        std::snprintf(text, sizeof(text), piccolo_text(state->strings, both), state->play_keyboard, state->play_gamepad, ring);
        fits = text_width(text, block) + 2.0f * SIDE_GAP <= right - left;
    }
    if (!fits && state->resume)
    {
        std::snprintf(text, sizeof(text), piccolo_text(state->strings, gamepad ? Str::guide_resume_hold : Str::guide_resume),
                      gamepad ? state->play_gamepad : state->play_keyboard, ring);
    }
    else if (!fits)
    {
        std::snprintf(text, sizeof(text), piccolo_text(state->strings, Str::guide_play), gamepad ? state->play_gamepad : state->play_keyboard);
    }
    draw_text(text, -1.0f, right, screen_height, block, background);
}

// One line of items, right aligned at `right`, its top at `top` (retro pixels).
static void draw_items(const ButtonGuideBarState* state, const ButtonGuideItem* items, uint32_t count, float right, float top,
                       float block, bool background, bool retropad)
{
    const RetroUiPalette* palette = retro_ui_palette();
    float width = line_width(state, items, count, block);
    float x = std::floor(right - width);
    if (!background)
    {
        draw_background(x, top, width, block);
    }
    x += SIDE_GAP;
    float chip_y = top + std::floor((SIDE_PANEL_GUIDE - CHIP_HEIGHT) * 0.5f);
    float text_y = (chip_y + 1.0f) * block;
    for (uint32_t i = 0; i < count; i++)
    {
        const ButtonGuideItem* item = &items[i];
        float held = item_held(state, item);
        bool lit = held > 0.0f;
        x += i > 0 ? ITEM_GAP : 0.0f;
        if (item->glyph != ButtonGuideGlyph::none)
        {
            draw_mouse(item->glyph, x, chip_y, block);
            x += GLYPH_WIDTH + KEY_GAP;
        }
        for (uint32_t k = 0; k < item->key_count; k++)
        {
            char key[48] = {};
            const char* label = key_text(item, k, held, key, sizeof(key));   // (a held item's ring inside)
            float chip = chip_width(label, block);
            draw_chip(label, item->faces[k], lit, x, chip_y, chip, block);
            x += chip + KEY_GAP;
        }
        const char* word = word_text(state->strings, item->word);
        // White on a dark band, dark on a light one (r2a069): the band is panel_dark in every theme.
        uint32_t on_band = retro_ui_color_on(palette->panel_dark);
        retro_ui_layer_text(x * block, text_y, word, on_band);
        x += text_width(word, block);
        if (item->hold && item->key_count == 0)
        {
            // No key chip: after the action, the ring every held action has (Andrés, 2026-12-16:
            // no "(HOLD)" words); filling, lit, while held.
            char ring[4] = {};
            pixel_font_imgui_hold_ring(held, ring);
            x += KEY_GAP;
            retro_ui_layer_text(x * block, text_y, ring, lit ? palette->check : on_band);
            x += text_width(ring, block);
        }
    }
    if (retropad && state->retropad)
    {
        // Whose letters these are: a pad with no layout yet (Andrés, 2026-12-04).
        retro_ui_layer_text((x + ITEM_GAP) * block, text_y, piccolo_text(state->strings, Str::guide_retropad),
                            palette->text_disabled);
    }
}

// Upright (a phone held so), a line that doesn't fit takes two, with no
// short forms (Andrés, r2a046: a rule for the bar everywhere). Returns where
// the items split (count: one line).
static uint32_t split_items(const ButtonGuideBarState* state, const ButtonGuideItem* items, uint32_t count, float room,
                            float block)
{
    if (line_width(state, items, count, block) <= room)
    {
        return count;
    }
    for (uint32_t k = count - 1; k >= 1; k--)
    {
        if (line_width(state, items, k, block) <= room && line_width(state, items + k, count - k, block) <= room)
        {
            return k;
        }
    }
    return count;
}

// A note too wide for one line, upright: cut at the space nearest its middle.
static bool split_note(const char* note, char* first, char* second, size_t size)
{
    size_t length = std::strlen(note);
    size_t best = 0;
    for (size_t i = 1; i + 1 < length; i++)
    {
        bool nearer = best == 0 || (i > length / 2 ? i - length / 2 : length / 2 - i) < (best > length / 2 ? best - length / 2 : length / 2 - best);
        best = note[i] == ' ' && nearer ? i : best;
    }
    if (best == 0 || best >= size || length - best >= size)
    {
        return false;
    }
    std::memcpy(first, note, best);
    first[best] = '\0';
    std::snprintf(second, size, "%s", note + best + 1);
    return true;
}

void button_guide_bar_draw(const ButtonGuideBarState* state, RetroUiFont* pixel_font, int32_t scale, float left,
                           float right, float screen_height, bool row)
{
    bool strip = state->strip && !row;
    if (!state->shown && !strip)
    {
        retro_ui_set_guide_height(0.0f);
        return;
    }
    float block = static_cast<float>(scale);
    retro_ui_begin_layer("##button_guide", pixel_font, scale, true);
    bool upright = screen_height > right;
    ButtonGuideItem items[BUTTON_GUIDE_ITEMS_MAX];
    uint32_t count = 0;
    if (state->shown && !state->play)
    {
        count = button_guide_items(state->driver, &state->names, state->place, &state->facts, items);
    }
    // How many lines: two, upright, for items or a note that don't fit one.
    uint32_t split = count;
    char first[96] = {};
    char second[96] = {};
    bool note = count == 0 && state->shown && !state->play && state->note[0] != '\0';
    bool note_split = false;
    if (upright && note && text_width(state->note, block) + 2.0f * SIDE_GAP > right - left)
    {
        note_split = split_note(state->note, first, second, sizeof(first));
    }
    if (upright && count > 0)
    {
        split = split_items(state, items, count, right - left, block);
    }
    float lines = note_split || split < count ? 2.0f : 1.0f;
    retro_ui_set_guide_height(lines * SIDE_PANEL_GUIDE);
    if (strip)
    {
        // (Down to the last window pixel: the height isn't always a whole number of retro pixels.)
        float from = screen_height * block - lines * SIDE_PANEL_GUIDE * block;
        retro_ui_layer_rect(0.0f, from, right * block, lines * SIDE_PANEL_GUIDE * block, retro_ui_palette()->panel_dark | 0xFF000000u);
    }
    if (state->shown && state->play)
    {
        draw_play(state, left, right, screen_height, block, row || strip);
        retro_ui_end_layer();
        return;
    }
    if (note)
    {
        if (note_split)
        {
            draw_text(first, state->note_ring, right, screen_height - SIDE_PANEL_GUIDE, block, row || strip);
            draw_text(second, -1.0f, right, screen_height, block, row || strip);
        }
        else
        {
            draw_text(state->note, state->note_ring, right, screen_height, block, row || strip);
        }
        retro_ui_end_layer();
        return;
    }
    float top = std::floor(screen_height) - SIDE_PANEL_GUIDE;
    if (split < count)
    {
        draw_items(state, items, split, right, top - SIDE_PANEL_GUIDE, block, row || strip, false);
        draw_items(state, items + split, count - split, right, top, block, row || strip, true);
        retro_ui_end_layer();
        return;
    }
    fit(state, items, &count, right - left, block);
    if (count > 0)
    {
        draw_items(state, items, count, right, top, block, row || strip, true);
    }
    retro_ui_end_layer();
}

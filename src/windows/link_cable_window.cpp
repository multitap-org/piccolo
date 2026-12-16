#include "link_cable_window.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// Retro pixels.
constexpr float LINE      = 7.0f;    // a line of the pixel font
constexpr float GAP       = 5.0f;    // between the rows
constexpr float LABEL_GAP = 3.0f;    // a question to its row
constexpr float COUNT_H   = 26.0f;   // a count tile: its number and its consoles
constexpr float GAME_H    = 15.0f;   // a game tile
constexpr float COPY_H    = 11.0f;   // COPY's row
constexpr float NOTE_GAP  = 2.0f;    // ...its warning under it
constexpr float BUTTON_H  = 15.0f;   // START, CANCEL
constexpr float BUTTON_PAD = 12.0f;  // a button's label from its sides
constexpr float BOX       = 5.0f;    // a console on a count tile
constexpr float BOX_GAP   = 2.0f;
constexpr float CHECK     = 7.0f;    // COPY's check box

// The items, in the order the focus goes through them.
enum : int32_t
{
    ITEM_COUNT_2 = 0,   // 2, 3, 4
    ITEM_OWN = 3,
    ITEM_DIFFERENT = 4,
    ITEM_COPY = 5,
    ITEM_START = 6,
    ITEM_CANCEL = 7,
};

static int32_t row_of(int32_t item)
{
    if (item < ITEM_OWN)
    {
        return 0;
    }
    if (item <= ITEM_DIFFERENT)
    {
        return 1;
    }
    return item == ITEM_COPY ? 2 : 3;
}

void link_cable_join(const char* a, const char* b, char* out, size_t out_size)
{
    bool word = b[0] != '\0' && (std::isalnum(static_cast<unsigned char>(b[0])) != 0 || static_cast<unsigned char>(b[0]) >= 0x80);
    std::snprintf(out, out_size, "%s%s%s", a, word && a[0] != '\0' ? " " : "", b);
}

void link_cable_list(const LinkCableWindowState* state, uint32_t first, uint32_t last, char* out, size_t out_size)
{
    out[0] = '\0';
    size_t used = 0;
    for (uint32_t n = first; n <= last && n <= LINK_CABLE_CONSOLES; n++)
    {
        const char* joiner = "";
        if (n != first)
        {
            joiner = n == last ? " " : ", ";
        }
        char part[96] = {};
        if (n != first && n == last)
        {
            std::snprintf(part, sizeof(part), "%s%s %s", joiner, piccolo_text(state->strings, Str::link_cable_and), state->names[n]);
        }
        else
        {
            std::snprintf(part, sizeof(part), "%s%s", joiner, state->names[n]);
        }
        int written = std::snprintf(out + used, out_size - used, "%s", part);
        if (written < 0 || static_cast<size_t>(written) >= out_size - used)
        {
            return;
        }
        used += static_cast<size_t>(written);
    }
}

// What START does with these choices: "GBA 2 AND GBA 3 START WITH PICCOBOTS."
// (and the save's copy), or LOAD GAME for them; the consoles running keep on.
static void start_help(const LinkCableWindowState* state, uint32_t count, uint32_t game, bool copy, char* out, size_t out_size)
{
    const Localization* strings = state->strings;
    char list[160] = {};
    link_cable_list(state, state->running + 1, count, list, sizeof(list));
    bool many = count > state->running + 1;
    char text[384] = {};
    if (game == 0)
    {
        char subject[256] = {};
        link_cable_join(list, piccolo_text(strings, many ? Str::link_cable_starts_many : Str::link_cable_starts_one), subject,
                        sizeof(subject));
        std::snprintf(text, sizeof(text), "%s %s.", subject, state->game_name);
        if (copy && state->copy_offered)
        {
            char more[384] = {};
            std::snprintf(more, sizeof(more), "%s %s", text, piccolo_text(strings, Str::link_cable_start_copied));
            std::snprintf(text, sizeof(text), "%s", more);
        }
    }
    else
    {
        char load[256] = {};
        link_cable_join(piccolo_text(strings, Str::link_cable_load_for), list, load, sizeof(load));
        std::snprintf(text, sizeof(text), "%s.", load);
    }
    if (state->running >= 2)
    {
        char kept[160] = {};
        link_cable_list(state, 2, state->running, kept, sizeof(kept));
        char keeps[256] = {};
        link_cable_join(kept, piccolo_text(strings, state->running > 2 ? Str::link_cable_keeps_many : Str::link_cable_keeps_one),
                        keeps, sizeof(keeps));
        std::snprintf(out, out_size, "%s %s", text, keeps);
        return;
    }
    std::snprintf(out, out_size, "%s", text);
}

// COPY's warning: the consoles about to start that have a save of their own.
static bool own_save_note(const LinkCableWindowState* state, char* out, size_t out_size)
{
    out[0] = '\0';
    uint32_t first = 0;
    uint32_t last = 0;
    uint32_t found = 0;
    char list[160] = {};
    size_t used = 0;
    for (uint32_t n = state->running + 1; n <= state->count && n <= LINK_CABLE_CONSOLES; n++)
    {
        if (state->own_save[n])
        {
            first = first == 0 ? n : first;
            last = n;
            found++;
        }
    }
    if (found == 0)
    {
        return false;
    }
    // The ones with a save, joined as a list (they may not be next to each other).
    uint32_t written_count = 0;
    for (uint32_t n = first; n <= last; n++)
    {
        if (!state->own_save[n])
        {
            continue;
        }
        written_count++;
        const char* joiner = written_count == 1 ? "" : (written_count == found ? " " : ", ");
        char part[96] = {};
        if (written_count > 1 && written_count == found)
        {
            std::snprintf(part, sizeof(part), "%s%s %s", joiner, piccolo_text(state->strings, Str::link_cable_and), state->names[n]);
        }
        else
        {
            std::snprintf(part, sizeof(part), "%s%s", joiner, state->names[n]);
        }
        int written = std::snprintf(list + used, sizeof(list) - used, "%s", part);
        if (written < 0 || static_cast<size_t>(written) >= sizeof(list) - used)
        {
            break;
        }
        used += static_cast<size_t>(written);
    }
    link_cable_join(list, piccolo_text(state->strings, found > 1 ? Str::link_cable_own_save_many : Str::link_cable_own_save_one), out,
                    out_size);
    return true;
}

// `text` centered in (x, width), cut at its edges by the caller's clip.
static void draw_centered(float x, float y, float width, const char* text, uint32_t color)
{
    float text_width = retro_ui_layer_text_width(text);
    float at = text_width < width ? std::floor(x + (width - text_width) * 0.5f) : x;
    retro_ui_layer_text(at, y, text, color);
}

// A tile's face: picked lit, the focus outlined, greyed dim.
static void draw_tile(float x, float y, float width, float height, bool picked, bool focused, bool greyed, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    if (picked)
    {
        retro_ui_layer_face(x, y, width, height, retro_ui_color_set_alpha(palette->lit, RETRO_UI_LIT_ALPHA));
    }
    else
    {
        bottom_sheet_draw_card(x, y, width, height, false, block);
    }
    if (focused && !greyed)
    {
        retro_ui_layer_outline(x, y, width, height, block, palette->edge);
    }
}

static uint32_t tile_text(bool picked, bool greyed)
{
    const RetroUiPalette* palette = retro_ui_palette();
    if (greyed)
    {
        return palette->text_disabled;
    }
    return picked ? retro_ui_color_on(palette->lit) : palette->text;
}

// An item's input (its card) and its help.
static BottomSheetCardInput item(int32_t id, float x, float y, float width, float height, bool focus_now, const char* name,
                                 const char* help)
{
    retro_ui_push_index(static_cast<uint32_t>(id));
    BottomSheetCardInput input;
    bottom_sheet_card("##item", x, y, width, height, focus_now, &input);
    retro_ui_item_help(name, help);
    retro_ui_pop_id();
    return input;
}

void link_cable_window_draw(const LinkCableWindowState* state, LinkCableWindowMemory* memory, RetroUiFont* pixel_font,
                            int32_t scale, bool opening, LinkCableWindowAction* action)
{
    *action = {};
    action->count = state->count;
    action->game = state->game;
    action->copy = state->copy;
    if (opening)
    {
        bottom_sheet_open(&memory->sheet);
        memory->focused = -1;
        memory->refocus = ITEM_COUNT_2 + static_cast<int32_t>(state->count) - 2;
    }
    const Localization* strings = state->strings;
    const RetroUiPalette* palette = retro_ui_palette();
    float block = static_cast<float>(scale > 0 ? scale : 1);
    bool copy_row = state->copy_offered && state->game == 0;
    // The same height whatever is picked (COPY's rows kept): it doesn't jump.
    float content = LINE + GAP + LINE + LABEL_GAP + COUNT_H + GAP + LINE + LABEL_GAP + GAME_H + GAP + COPY_H + NOTE_GAP + LINE + GAP +
                    BUTTON_H;
    // The help line takes its row from the content (bottom_sheet_begin_window):
    // the sheet grows by it, as tall as it was last frame, so START stays in.
    float needed = 2.0f * BOTTOM_SHEET_MARGIN + BOTTOM_SHEET_HEADER + BOTTOM_SHEET_GAP + content + memory->help_height / block;
    BottomSheetPlace place;
    bottom_sheet_place(&memory->sheet, needed, retro_ui_guide_height(), scale, state->now_ms, &place);
    float before_help = place.content_height;
    bottom_sheet_begin_window(state->preview ? "##link_cable_preview" : "##link_cable", &place, pixel_font, scale, opening);
    memory->help_height = before_help - place.content_height;
    bottom_sheet_draw_backdrop(&place);
    char title[128] = {};
    std::snprintf(title, sizeof(title), "%s \xC2\xB7 %s", piccolo_text(strings, Str::link_cable_title), state->long_name);
    bottom_sheet_draw_title(&place, place.inner_width, title, nullptr);

    float x = place.margin;
    float width = place.inner_width;
    float gap = GAP * block;
    float line = LINE * block;
    float y = place.content_y;
    int32_t focused = -1;
    retro_ui_layer_clip(place.margin, place.content_y, place.inner_width, place.content_height);

    // The lead.
    retro_ui_layer_text(x, y, state->lead, palette->text);
    y += line + gap;

    // HOW MANY PLAYERS WILL JOIN? 2, 3, 4; picked from past the ones running
    // up to the cable's most, the rest greyed.
    retro_ui_layer_text(x, y, piccolo_text(strings, Str::link_cable_count), retro_ui_section_color());
    y += line + LABEL_GAP * block;
    float tile_gap = BOTTOM_SHEET_GAP * block;
    float count_width = std::floor((width - 2.0f * tile_gap) / 3.0f);
    float count_height = COUNT_H * block;
    for (uint32_t n = 2; n <= LINK_CABLE_CONSOLES; n++)
    {
        int32_t id = ITEM_COUNT_2 + static_cast<int32_t>(n) - 2;
        float tile_x = x + static_cast<float>(n - 2) * (count_width + tile_gap);
        bool greyed = n <= state->running || n > state->most;
        bool picked = !greyed && n == state->count;
        bool is_focused = memory->focused == id;
        draw_tile(tile_x, y, count_width, count_height, picked, is_focused, greyed, block);
        char number[8] = {};
        std::snprintf(number, sizeof(number), "%u", n);
        draw_centered(tile_x, y + 4.0f * block, count_width, number, tile_text(picked, greyed));
        // Its consoles: the first is this one (lit).
        float boxes = static_cast<float>(n) * BOX + static_cast<float>(n - 1) * BOX_GAP;
        float box_x = std::floor(tile_x + (count_width - boxes * block) * 0.5f);
        float box_y = y + count_height - (BOX + 5.0f) * block;
        // (On the lit tile this one is a hollow box: lit on lit wouldn't show.)
        for (uint32_t b = 0; b < n; b++)
        {
            float box_left = box_x + static_cast<float>(b) * (BOX + BOX_GAP) * block;
            uint32_t color = greyed ? retro_ui_color_with_alpha(palette->text_disabled, 0.5f) : tile_text(picked, false);
            if (b == 0 && picked)
            {
                retro_ui_layer_outline(box_left, box_y, BOX * block, BOX * block, block, color);
                continue;
            }
            retro_ui_layer_rect(box_left, box_y, BOX * block, BOX * block, b == 0 && !greyed ? palette->lit : color);
        }
        if (greyed)
        {
            continue;   // (not an item: the focus skips it)
        }
        char help[512] = {};
        start_help(state, n, state->game, state->copy, help, sizeof(help));
        BottomSheetCardInput input = item(id, tile_x, y, count_width, count_height, memory->refocus == id, number, help);
        focused = input.focused ? id : focused;
        if (input.pressed)
        {
            action->count = n;
        }
    }
    y += count_height + gap;

    // WHICH GAME? The game's own, or LOAD A DIFFERENT GAME.
    retro_ui_layer_text(x, y, piccolo_text(strings, Str::link_cable_game), retro_ui_section_color());
    y += line + LABEL_GAP * block;
    float game_width = std::floor((width - tile_gap) / 2.0f);
    float game_height = GAME_H * block;
    for (uint32_t g = 0; g < 2; g++)
    {
        int32_t id = ITEM_OWN + static_cast<int32_t>(g);
        float tile_x = x + static_cast<float>(g) * (game_width + tile_gap);
        bool picked = g == state->game;
        draw_tile(tile_x, y, game_width, game_height, picked, memory->focused == id, false, block);
        const char* label = g == 0 ? state->game_name : piccolo_text(strings, Str::link_cable_different);
        retro_ui_layer_clip(tile_x + 2.0f * block, y, game_width - 4.0f * block, game_height);
        draw_centered(tile_x + 2.0f * block, y + std::floor((game_height - line) * 0.5f), game_width - 4.0f * block, label,
                      tile_text(picked, false));
        retro_ui_layer_unclip();
        char help[512] = {};
        start_help(state, state->count, g, state->copy, help, sizeof(help));
        BottomSheetCardInput input = item(id, tile_x, y, game_width, game_height, memory->refocus == id, label, help);
        focused = input.focused ? id : focused;
        if (input.pressed)
        {
            action->game = g;
        }
    }
    y += game_height + gap;

    // COPY GBA 1'S SAVE TO THE OTHERS, and who would lose a save of their own.
    float copy_height = COPY_H * block;
    if (copy_row)
    {
        char copy_label[192] = {};
        char before[96] = {};
        link_cable_join(piccolo_text(strings, Str::link_cable_copy_before), state->names[1], before, sizeof(before));
        link_cable_join(before, piccolo_text(strings, Str::link_cable_copy_after), copy_label, sizeof(copy_label));
        float check = CHECK * block;
        float label_width = retro_ui_layer_text_width(copy_label);
        float row_width = check + 4.0f * block + label_width + 4.0f * block;
        row_width = row_width < width ? row_width : width;
        bool is_focused = memory->focused == ITEM_COPY;
        if (is_focused)
        {
            retro_ui_layer_outline(x - 2.0f * block, y, row_width + 2.0f * block, copy_height, block, palette->edge);
        }
        float box_y = y + std::floor((copy_height - check) * 0.5f);
        retro_ui_layer_outline(x, box_y, check, check, block, palette->text);
        if (state->copy)
        {
            retro_ui_layer_rect(x + 2.0f * block, box_y + 2.0f * block, check - 4.0f * block, check - 4.0f * block, palette->check);
        }
        retro_ui_layer_text(x + check + 4.0f * block, y + std::floor((copy_height - line) * 0.5f), copy_label, palette->text);
        BottomSheetCardInput input = item(ITEM_COPY, x - 2.0f * block, y, row_width + 2.0f * block, copy_height,
                                          memory->refocus == ITEM_COPY, piccolo_text(strings, Str::link_cable_copy_name),
                                          piccolo_text(strings, Str::link_cable_copy_help));
        focused = input.focused ? ITEM_COPY : focused;
        if (input.pressed)
        {
            action->copy = !state->copy;
        }
        char note[256] = {};
        if (own_save_note(state, note, sizeof(note)))   // (ticked or not: the mockup warns before)
        {
            retro_ui_layer_text(x, y + copy_height + NOTE_GAP * block, note, retro_ui_section_color());
        }
    }
    y += copy_height + NOTE_GAP * block + line + gap;

    // START, CANCEL.
    float button_height = BUTTON_H * block;
    const char* labels[2] = {piccolo_text(strings, Str::link_cable_start), piccolo_text(strings, Str::link_cable_cancel)};
    char start_text[512] = {};
    start_help(state, state->count, state->game, state->copy, start_text, sizeof(start_text));
    const char* helps[2] = {start_text, piccolo_text(strings, state->asked ? Str::link_cable_cancel_help_asked : Str::link_cable_cancel_help)};
    float button_x = x;
    for (int32_t b = 0; b < 2; b++)
    {
        int32_t id = ITEM_START + b;
        float button_width = retro_ui_layer_text_width(labels[b]) + 2.0f * BUTTON_PAD * block;
        bool primary = b == 0;
        draw_tile(button_x, y, button_width, button_height, primary, memory->focused == id, false, block);
        draw_centered(button_x, y + std::floor((button_height - line) * 0.5f), button_width, labels[b], tile_text(primary, false));
        BottomSheetCardInput input = item(id, button_x, y, button_width, button_height, memory->refocus == id, labels[b], helps[b]);
        focused = input.focused ? id : focused;
        if (input.pressed)
        {
            action->start = b == 0;
            action->cancel = b == 1;
        }
        button_x += button_width + tile_gap;
    }
    retro_ui_layer_unclip();
    bottom_sheet_end_window();

    // LEFT / RIGHT in the count's or the game's row pick; the focus entering
    // either row from another goes to that row's pick.
    memory->refocus = -1;
    if (focused >= 0 && memory->focused >= 0 && focused != memory->focused)
    {
        int32_t row = row_of(focused);
        bool same_row = row == row_of(memory->focused);
        if (same_row && row == 0)
        {
            action->count = static_cast<uint32_t>(focused - ITEM_COUNT_2) + 2;
        }
        else if (same_row && row == 1)
        {
            action->game = static_cast<uint32_t>(focused - ITEM_OWN);
        }
        // (The picks as they stand now: a click on a tile of another row picks it too.)
        else if (row == 0 && focused != ITEM_COUNT_2 + static_cast<int32_t>(action->count) - 2)
        {
            memory->refocus = ITEM_COUNT_2 + static_cast<int32_t>(action->count) - 2;
        }
        else if (row == 1 && focused != ITEM_OWN + static_cast<int32_t>(action->game))
        {
            memory->refocus = ITEM_OWN + static_cast<int32_t>(action->game);
        }
    }
    memory->focused = focused >= 0 ? focused : memory->focused;
}

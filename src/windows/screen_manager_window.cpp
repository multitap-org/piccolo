#include "screen_manager_window.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"   // the minis are drawn on the tiles' pictures
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// Each tile's help.
static Str tile_help_text(ScreenLayoutMode mode)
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

// The layout `mode` of this game's views, drawn small in the tile's picture
// (min, max): the window as a dark box, each view a block with its letter.
static void draw_mini(const ScreenManagerWindowState* state, ScreenLayoutMode mode, ImVec2 min, ImVec2 max, float block)
{
    const RetroUiPalette* palette = retro_ui_palette();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float pad = 3.0f * block;
    float room_width = max.x - min.x - 2.0f * pad;
    float room_height = max.y - min.y - 2.0f * pad;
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
    float left = std::floor(min.x + (max.x - min.x - width) * 0.5f);
    float top = std::floor(min.y + (max.y - min.y - height) * 0.5f);
    draw->AddRect(ImVec2(left, top), ImVec2(left + width, top + height), retro_ui_color_imgui(palette->panel_light), 0.0f, 0,
                  block);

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
        ImVec2 a(left + rect->x + block, top + rect->y + block);
        ImVec2 b(left + rect->x + rect->width - block, top + rect->y + rect->height - block);
        if (b.x <= a.x || b.y <= a.y)
        {
            continue;
        }
        draw->AddRectFilled(a, b, retro_ui_color_imgui(i == result.primary ? palette->highlight : palette->field_face));
        char name[12] = {};   // room for any uint32_t, so -Wformat-truncation stays quiet
        if (state->ds && state->view_count == 2)
        {
            std::snprintf(name, sizeof(name), "%s", i == 0 ? "T" : "B");
        }
        else
        {
            std::snprintf(name, sizeof(name), "%u", i + 1);
        }
        ImVec2 size = ImGui::CalcTextSize(name);
        if (size.x < b.x - a.x && size.y < b.y - a.y)
        {
            ImVec2 at(std::floor((a.x + b.x - size.x) * 0.5f), std::floor((a.y + b.y - size.y) * 0.5f));
            draw->AddText(at, retro_ui_color_imgui(palette->text_highlight), name);
        }
    }
}

// Its help: PRIMARY / SECONDARY and PRIMARY add QUICK SWITCH's keys (and PRIMARY the mouse).
static void tile_help(const ScreenManagerWindowState* state, ScreenLayoutMode mode, char* out, size_t out_size)
{
    const char* help = piccolo_text(state->strings, tile_help_text(mode));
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

void screen_manager_window_draw(const ScreenManagerWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                                bool opening, ScreenManagerWindowAction* action)
{
    *action = {};
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    bool upright = screen_height > screen_width;
    // On a page (a phone): a strip along the bottom over the game (Andrés,
    // 2026-12-14), its tiles one row that a finger scrolls sideways.
    bool strip = retro_ui_page_mode();
    uint32_t tiles = piccolo_settings_screen_layout_count();
    uint32_t columns = upright && !strip ? 2 : tiles;
    uint32_t rows = (tiles + columns - 1) / columns;

    retro_ui_push_theme(pixel_font, scale);
    // Every tile as wide as the widest name; the picture a 16:9 box over it.
    float tile_width = 64.0f * block;
    for (uint32_t t = 0; t < tiles; t++)
    {
        const char* label = piccolo_text(state->strings, piccolo_settings_screen_layout_label(piccolo_settings_screen_layout_at(t)));
        float label_width = ImGui::CalcTextSize(label).x + 8.0f * block;
        tile_width = label_width > tile_width ? label_width : tile_width;
    }
    float gap = 4.0f * block;
    float margin = 8.0f * block;
    float most = (screen_width - 2.0f * margin - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns) - 8.0f * block;
    tile_width = std::floor(strip || tile_width < most ? tile_width : most);
    float picture_height = std::floor(tile_width * 9.0f / 16.0f);
    float tile_height = picture_height + retro_ui_line_height();

    float chrome_width = 0.0f;
    float chrome_height = 0.0f;
    retro_ui_window_chrome(&chrome_width, &chrome_height);
    float width = tile_width * static_cast<float>(columns) + gap * static_cast<float>(columns - 1) + chrome_width;
    float height = (tile_height + gap) * static_cast<float>(rows) + chrome_height;
    RetroUiWindow window = {};
    window.id = state->preview ? "screen_manager_preview" : "screen_manager";   // (both up: two windows, not one)
    window.title = piccolo_text(state->strings, Str::screen_manager_title);
    window.width = width;
    window.strip = true;
    // At the bottom, over the game: the views stay in sight as they move.
    window.x = std::floor((screen_width - width) * 0.5f);
    window.y = std::floor(screen_height - height - margin);
    window.focus_on_open = true;
    window.scrolls = false;
    bool closed = false;
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        bool row = strip && retro_ui_begin_finger_row("tiles", 0.0f, tile_height);
        for (uint32_t t = 0; t < tiles && (row || !strip); t++)
        {
            ScreenLayoutMode mode = piccolo_settings_screen_layout_at(t);
            if (t % columns != 0)
            {
                retro_ui_same_line();
            }
            RetroUiTile tile = {};
            tile.width = tile_width;
            tile.height = tile_height;
            tile.picture_height = picture_height;
            tile.chosen = mode == state->mode;
            tile.edge = block;
            tile.focus = opening && mode == state->mode;
            if (strip)
            {
                // A card over the game, as PORT MANAGER's.
                tile.face = retro_ui_color_set_alpha(retro_ui_palette()->button_face, RETRO_UI_CARD_ALPHA);
            }
            retro_ui_push_index(t);
            const char* label = piccolo_text(state->strings, piccolo_settings_screen_layout_label(mode));
            bool focused = retro_ui_tile("tile", label, &tile);
            // ACCEPT (ImGui's activation, from whatever the interface's ACCEPT is), or a
            // click or tap let go on it (a finger that scrolled the row lets it go before).
            bool accepted = (ImGui::IsItemActivated() && !ImGui::IsMouseClicked(0)) ||
                            (ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(0) && ImGui::IsItemHovered());
            ImVec2 min = ImGui::GetItemRectMin();
            ImVec2 max = ImGui::GetItemRectMin();
            max.x += tile_width;
            max.y += picture_height;
            draw_mini(state, mode, min, max, block);
            char help[256] = {};
            tile_help(state, mode, help, sizeof(help));
            retro_ui_item_help(label, help);
            retro_ui_pop_id();
            if (focused || accepted)
            {
                action->focused = true;
                action->mode = mode;
            }
            action->close = action->close || accepted;
        }
        if (strip)
        {
            retro_ui_end_finger_row();
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        action->close = true;
    }
}

void screen_labels_draw(const ScreenLabelsView* labels, RetroUiFont* pixel_font, int32_t scale)
{
    if (labels->count == 0 || (labels->alpha <= 0.0f && labels->touch_alpha <= 0.0f))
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
    }
    retro_ui_end_layer();
}

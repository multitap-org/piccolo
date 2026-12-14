#include "screen_manager_window.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"   // the minis are drawn on the tiles' pictures
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// SCREEN LAYOUT's values, in the setting's order (piccolo_settings.cpp).
static const ScreenLayoutMode TILES[SCREEN_MANAGER_TILES] = {
    ScreenLayoutMode::automatic, ScreenLayoutMode::side_by_side, ScreenLayoutMode::stacked,
    ScreenLayoutMode::primary_secondary, ScreenLayoutMode::primary,
};
static const Str TILE_HELP[SCREEN_MANAGER_TILES] = {
    Str::screen_manager_help_auto, Str::screen_manager_help_side_by_side, Str::screen_manager_help_stacked,
    Str::screen_manager_help_primary_secondary, Str::screen_manager_help_primary,
};

void screen_manager_window_state(ScreenManagerWindowState* state, const Localization* strings)
{
    state->strings = strings;
}

// 0xAARRGGBB (the palette's) as ImGui's 0xAABBGGRR.
static ImU32 imgui_color(uint32_t argb)
{
    return (argb & 0xFF00FF00u) | ((argb & 0x00FF0000u) >> 16) | ((argb & 0x000000FFu) << 16);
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
    draw->AddRect(ImVec2(left, top), ImVec2(left + width, top + height), imgui_color(palette->panel_light), 0.0f, 0, block);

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
    screen_layout_compute(&input, &result);
    if (state->gap_share > 0.0f && mode != ScreenLayoutMode::primary)
    {
        input.gap = std::floor(result.rect[result.primary].height * state->gap_share);
        screen_layout_compute(&input, &result);
    }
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
        draw->AddRectFilled(a, b, imgui_color(i == result.primary ? palette->highlight : palette->field_face));
        char name[4] = {};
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
            draw->AddText(at, imgui_color(palette->text_highlight), name);
        }
    }
}

// Its help: PRIMARY / SECONDARY and PRIMARY add QUICK SWITCH's keys (and PRIMARY the mouse).
static void tile_help(const ScreenManagerWindowState* state, uint32_t tile, char* out, size_t out_size)
{
    const char* help = piccolo_text(state->strings, TILE_HELP[tile]);
    if (TILES[tile] == ScreenLayoutMode::primary_secondary && state->switch_keys[0] != '\0')
    {
        std::snprintf(out, out_size, "%s %s: %s", help, state->switch_keys, piccolo_text(state->strings, Str::screen_manager_switch));
    }
    else if (TILES[tile] == ScreenLayoutMode::primary && state->switch_keys[0] != '\0')
    {
        std::snprintf(out, out_size, "%s %s \xC2\xB7 %s", help, state->switch_keys, piccolo_text(state->strings, Str::screen_manager_mouse));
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
    uint32_t columns = upright ? 2 : SCREEN_MANAGER_TILES;
    uint32_t rows = (SCREEN_MANAGER_TILES + columns - 1) / columns;

    retro_ui_push_theme(pixel_font, scale);
    // Every tile as wide as the widest name; the picture a 16:9 box over it.
    float tile_width = 64.0f * block;
    for (uint32_t t = 0; t < SCREEN_MANAGER_TILES; t++)
    {
        const char* label = piccolo_text(state->strings, piccolo_settings_screen_layout_label(TILES[t]));
        float label_width = ImGui::CalcTextSize(label).x + 8.0f * block;
        tile_width = label_width > tile_width ? label_width : tile_width;
    }
    float gap = 4.0f * block;
    float margin = 8.0f * block;
    float most = (screen_width - 2.0f * margin - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns) - 8.0f * block;
    tile_width = std::floor(tile_width < most ? tile_width : most);
    float picture_height = std::floor(tile_width * 9.0f / 16.0f);
    float tile_height = picture_height + retro_ui_line_height();

    float chrome_width = 0.0f;
    float chrome_height = 0.0f;
    retro_ui_window_chrome(&chrome_width, &chrome_height);
    float width = tile_width * static_cast<float>(columns) + gap * static_cast<float>(columns - 1) + chrome_width;
    float height = (tile_height + gap) * static_cast<float>(rows) + chrome_height;
    RetroUiWindow window = {};
    window.id = "screen_manager";
    window.title = piccolo_text(state->strings, Str::screen_manager_title);
    window.width = width;
    // At the bottom, over the game: the views stay in sight as they move.
    window.x = std::floor((screen_width - width) * 0.5f);
    window.y = std::floor(screen_height - height - margin);
    window.focus_on_open = true;
    window.scrolls = false;
    bool closed = false;
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        for (uint32_t t = 0; t < SCREEN_MANAGER_TILES; t++)
        {
            if (t % columns != 0)
            {
                retro_ui_same_line();
            }
            RetroUiTile tile = {};
            tile.width = tile_width;
            tile.height = tile_height;
            tile.picture_height = picture_height;
            tile.chosen = TILES[t] == state->mode;
            tile.edge = block;
            tile.focus = opening && TILES[t] == state->mode;
            retro_ui_push_index(t);
            const char* label = piccolo_text(state->strings, piccolo_settings_screen_layout_label(TILES[t]));
            bool focused = retro_ui_tile("tile", label, &tile);
            ImVec2 min = ImGui::GetItemRectMin();
            ImVec2 max = ImGui::GetItemRectMin();
            max.x += tile_width;
            max.y += picture_height;
            draw_mini(state, TILES[t], min, max, block);
            char help[256] = {};
            tile_help(state, t, help, sizeof(help));
            retro_ui_item_help(label, help);
            bool accepted = ImGui::IsItemClicked(ImGuiMouseButton_Left) ||
                            (ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                                                        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
                                                        ImGui::IsKeyPressed(ImGuiKey_Space, false) ||
                                                        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false)));
            retro_ui_pop_id();
            if (focused || ImGui::IsItemFocused())
            {
                action->focused = true;
                action->mode = TILES[t];
            }
            if (accepted)
            {
                action->focused = true;
                action->mode = TILES[t];
                action->close = true;
            }
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        action->close = true;
    }
}

// ARGB `argb` at `alpha` (0..1) of its own alpha.
static uint32_t faded(uint32_t argb, float alpha)
{
    float a = static_cast<float>(argb >> 24) * (alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha));
    return (static_cast<uint32_t>(a + 0.5f) << 24) | (argb & 0x00FFFFFFu);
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
            retro_ui_layer_rect(rect->x, rect->y, rect->width, rect->height, faded(0x80000000u, alpha));
            float width = retro_ui_layer_text_width(labels->touch_text);
            retro_ui_layer_text(std::floor(rect->x + (rect->width - width) * 0.5f), std::floor(rect->y + (rect->height - line) * 0.5f),
                                labels->touch_text, faded(palette->text_highlight, alpha));
        }
        // The name, a chip at its top left.
        if (labels->alpha > 0.0f && labels->name[i][0] != '\0')
        {
            float alpha = labels->alpha * shown;
            float width = retro_ui_layer_text_width(labels->name[i]) + 2.0f * pad;
            float x = rect->x + 3.0f * block;
            float y = rect->y + 3.0f * block;
            retro_ui_layer_face(x, y, width, line + 2.0f * pad, faded(palette->panel_face, alpha));
            retro_ui_layer_text(x + pad, y + pad, labels->name[i], faded(palette->text, alpha));
        }
    }
    retro_ui_end_layer();
}

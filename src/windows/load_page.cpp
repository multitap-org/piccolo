// The pages between LOAD and the game (load_page.h). Retro pixels.

#include "load_page.h"

#include <cmath>
#include <cstdio>

#include "piccolo_text.h"
#include "touch_header.h"
#include "touch_ui.h"

constexpr float MARGIN = 8.0f;
constexpr float GAP = 4.0f;
constexpr float BUTTON = TOUCH_ROW_TWO_LINES;
constexpr float METER = 8.0f;
constexpr float CONTENT_WIDTH_MAX = 320.0f;   // on a wide screen: a column in the middle

// What `shown` tells apart.
constexpr uint32_t SHOWN_CORE = 1;
constexpr uint32_t SHOWN_DEVICE_GAME = 2;
constexpr uint32_t SHOWN_AGAIN = 4;
constexpr uint32_t SHOWN_WITHOUT_SAVE = 8;
constexpr uint32_t SHOWN_ONLY_OK = 16;

// The screen, its header and the focus. True when ◀ was tapped.
static bool page_begin(LoadPage* page, uint32_t shown, TouchUi* ui, const char* id, const char* title, RetroUiFont* pixel_font,
                       int32_t scale)
{
    ui->font = pixel_font;
    ui->scale = scale;
    ui->palette = *retro_ui_palette();
    touch_ui_begin_overlay(ui, id);
    float width = touch_ui_width(ui);
    touch_ui_rect(ui, 0.0f, 0.0f, width + 1.0f, touch_ui_height(ui) + 1.0f, ui->palette.bar_face | 0xFF000000u);
    float bottom = touch_header_bottom(ui);
    if (!retro_ui_console())
    {
        touch_ui_rect(ui, 0.0f, 0.0f, width, bottom, ui->palette.panel_dark);
    }
    touch_ui_rect(ui, 0.0f, bottom - 1.0f, width, 1.0f, ui->palette.panel_light);
    bool back = touch_header_back(ui);
    touch_header_page_title(ui, title, true, 0, retro_ui_text_on(ui->palette.bar_face));
    if (page->shown != shown)
    {
        *page = LoadPage{};
        page->shown = shown;
        touch_ui_focus_next();   // what is drawn next: the first answer, or the first core
    }
    return back;
}

// The column everything is in.
static float content_width(const TouchUi* ui)
{
    float width = touch_ui_width(ui) - 2.0f * MARGIN;
    return width < CONTENT_WIDTH_MAX ? width : CONTENT_WIDTH_MAX;
}

static float content_x(const TouchUi* ui)
{
    return std::floor((touch_ui_width(ui) - content_width(ui)) * 0.5f);
}

// The answers, from the bottom of the screen up, drawn top to bottom. Returns where they start.
static float draw_answers(const TouchUi* ui, const DeviceGameWindowState* state, DeviceGameWindowAction* action)
{
    uint32_t count = 1 + (state->again ? 1u : 0u) + (state->without_save ? 1u : 0u);
    float x = content_x(ui);
    float width = content_width(ui);
    float top = touch_ui_height(ui) - MARGIN - static_cast<float>(count) * BUTTON - static_cast<float>(count - 1) * GAP;
    float y = top;
    if (state->again)
    {
        if (touch_ui_button(ui, "##again", x, y, width, BUTTON, piccolo_text(state->strings, Str::device_try_again),
                            TouchButton::primary, TouchText::normal))
        {
            action->answer = DeviceGameAnswered::again;
        }
        y += BUTTON + GAP;
    }
    if (state->without_save)
    {
        if (touch_ui_button(ui, "##without_save", x, y, width, BUTTON, piccolo_text(state->strings, Str::device_start_without),
                            TouchButton::normal, TouchText::normal))
        {
            action->answer = DeviceGameAnswered::without_save;
        }
        y += BUTTON + GAP;
    }
    if (touch_ui_button(ui, "##cancel", x, y, width, BUTTON,
                        piccolo_text(state->strings, state->only_ok ? Str::settings_error_ok : Str::share_cancel),
                        state->again ? TouchButton::normal : TouchButton::primary, TouchText::normal))
    {
        action->answer = DeviceGameAnswered::cancel;
    }
    return top;
}

// The texts and the meter: their height, and drawn when `draw`.
static float texts(const TouchUi* ui, const DeviceGameWindowState* state, float top, bool draw)
{
    const RetroUiPalette* palette = &ui->palette;
    float x = content_x(ui);
    float width = content_width(ui);
    float y = top;
    for (size_t i = 0; i < state->lines.size(); i++)
    {
        const char* line = state->lines[i].c_str();
        if (draw)
        {
            touch_ui_text_wrapped(ui, x, y, width, line, retro_ui_text_on(palette->bar_face), TouchText::normal);
        }
        y += touch_ui_text_wrapped_height(ui, width, line, TouchText::normal) + GAP;
    }
    if (state->bar)
    {
        if (draw)
        {
            touch_ui_rect(ui, x, y, width, METER, palette->field_face);
            touch_ui_rect(ui, x, y, std::floor(width * state->progress), METER, palette->highlight);
            touch_ui_text_fit(ui, x, y + METER + GAP, width, state->under.c_str(), palette->text_disabled, TouchText::normal);
        }
        y += METER + GAP + touch_ui_text_height(ui, TouchText::normal) + GAP;
    }
    return y - top;
}

// The missing files, in rows: a gamepad goes up to them from the answers, and the list follows it.
static void draw_files(LoadPage* page, const TouchUi* ui, const DeviceGameWindowState* state, float top, float room)
{
    float x = content_x(ui);
    float width = content_width(ui);
    TouchFocus focus;
    TouchUi list = *ui;
    list.focus = &focus;
    touch_ui_push_clip(ui, x, top, width, room);
    for (size_t i = 0; i < state->files.size(); i++)
    {
        char id[32];
        std::snprintf(id, sizeof(id), "##file%u", static_cast<unsigned>(i));
        TouchRow row;
        row.name = state->files[i].c_str();
        touch_ui_row(&list, id, x, top + static_cast<float>(i) * (TOUCH_ROW_ONE_LINE + GAP) - page->scroll, width, TOUCH_ROW_ONE_LINE, &row);
    }
    float height = static_cast<float>(state->files.size()) * (TOUCH_ROW_ONE_LINE + GAP) - GAP;
    touch_ui_keep_focus_in_view(&focus, top, room, &page->scroll);
    touch_ui_drag_scroll(ui, &page->drag, x, top, width, room, height, &page->scroll);
    touch_ui_pop_clip();
}

void load_page_device_game_draw(LoadPage* page, const DeviceGameWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                                DeviceGameWindowAction* action)
{
    *action = {};
    uint32_t shown = SHOWN_DEVICE_GAME | (state->again ? SHOWN_AGAIN : 0u) | (state->without_save ? SHOWN_WITHOUT_SAVE : 0u) |
                     (state->only_ok ? SHOWN_ONLY_OK : 0u);
    TouchUi ui;
    bool back = page_begin(page, shown, &ui, "##device_game_page", piccolo_text(state->strings, Str::picker_title), pixel_font, scale);
    float bottom = draw_answers(&ui, state, action) - MARGIN;
    if (back)
    {
        action->answer = DeviceGameAnswered::cancel;
    }
    // In the middle of what is left; over the files when it has them.
    float top = touch_header_bottom(&ui) + MARGIN;
    float height = texts(&ui, state, 0.0f, false);
    if (state->files.empty())
    {
        float spare = bottom - top - height;
        texts(&ui, state, spare > 0.0f ? top + std::floor(spare * 0.5f) : top, true);
    }
    else
    {
        texts(&ui, state, top, true);
        draw_files(page, &ui, state, top + height + GAP, bottom - top - height - GAP);
    }
    touch_ui_end_screen();
}

void load_page_core_draw(LoadPage* page, const LoadCoreWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                         LoadCoreWindowAction* action)
{
    *action = {};
    TouchUi ui;
    action->cancel = page_begin(page, SHOWN_CORE, &ui, "##load_core_page", piccolo_text(state->strings, Str::picker_core), pixel_font, scale);
    float x = content_x(&ui);
    float width = content_width(&ui);
    float top = touch_header_bottom(&ui) + MARGIN;
    char text[1024] = {};
    std::snprintf(text, sizeof(text), piccolo_text(state->strings, Str::load_core_several), state->file.c_str());
    touch_ui_text_wrapped(&ui, x, top, width, text, retro_ui_text_on(ui.palette.bar_face), TouchText::normal);
    top += touch_ui_text_wrapped_height(&ui, width, text, TouchText::normal) + MARGIN;
    float room = touch_ui_height(&ui) - MARGIN - top;

    TouchFocus focus;
    TouchUi list = ui;
    list.focus = &focus;
    touch_ui_push_clip(&ui, x, top, width, room);
    for (size_t i = 0; i < state->cores->size(); i++)
    {
        char id[32];
        std::snprintf(id, sizeof(id), "##core%u", static_cast<unsigned>(i));
        TouchRow row;
        row.name = (*state->cores)[i].name.c_str();
        row.detail = (*state->cores)[i].version.c_str();
        float y = top + static_cast<float>(i) * (TOUCH_ROW_TWO_LINES + GAP) - page->scroll;
        if (touch_ui_row(&list, id, x, y, width, TOUCH_ROW_TWO_LINES, &row) == TouchRowTap::row)
        {
            action->selected = static_cast<int32_t>(i);
            action->load = true;
        }
    }
    float height = static_cast<float>(state->cores->size()) * (TOUCH_ROW_TWO_LINES + GAP) - GAP;
    touch_ui_keep_focus_in_view(&focus, top, room, &page->scroll);
    touch_ui_drag_scroll(&ui, &page->drag, x, top, width, room, height, &page->scroll);
    touch_ui_pop_clip();
    touch_ui_end_screen();
}

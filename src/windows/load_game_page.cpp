// LOAD GAME on a page (load_game_page.h), in retroui's touch look. Retro pixels.

#include "load_game_page.h"

#include <cmath>
#include <cstdio>

#include <SDL3/SDL.h>   // SDL_GetTicks: the double tap

#include "piccolo_text.h"
#include "pixel_font_imgui.h"
#include "retro_ui_controls.h"   // RETRO_UI_MODAL_DARK_ALPHA
#include "touch_columns.h"
#include "touch_header.h"
#include "touch_list.h"
#include "touch_ui.h"

constexpr float    MARGIN = 8.0f;
constexpr float    GAP = 4.0f;
constexpr float    ROW = TOUCH_ROW_ONE_LINE;
constexpr float    SIDE_SHARE = 0.4f;        // sideways: the choices' column
constexpr float    BAR_PAD = 4.0f;           // inside the bar at the bottom
constexpr uint64_t DOUBLE_TAP_MS = 400;

static bool upright(const TouchUi* ui)
{
    return touch_ui_height(ui) > touch_ui_width(ui);
}

// The title's row, the only one with a background of its own (a phone's): its name, ◀ on a
// list opened from the files, X. Returns its height.
static float draw_header(const TouchUi* ui, const char* title, bool back, FilePickerAction* action)
{
    const RetroUiPalette* palette = &ui->palette;
    float bottom = touch_header_bottom(ui);
    float width = touch_ui_width(ui);
    if (!retro_ui_console())
    {
        touch_ui_rect(ui, 0.0f, 0.0f, width, bottom, palette->panel_dark);
    }
    touch_ui_rect(ui, 0.0f, bottom - 1.0f, width, 1.0f, palette->panel_light);
    float y = touch_header_y(ui);
    float x = TOUCH_HEADER_MARGIN + GAP;
    if (back)
    {
        if (touch_ui_button(ui, "##load_back", TOUCH_HEADER_MARGIN, y, TOUCH_HEADER_ICON, TOUCH_HEADER_ICON,
                            PIXEL_FONT_UTF8_ARROW_LEFT, TouchButton::plain, TouchText::normal))
        {
            action->press = FilePickerPress::page_back;
        }
        x = TOUCH_HEADER_MARGIN + TOUCH_HEADER_ICON + GAP;
    }
    float close_x = width - TOUCH_HEADER_MARGIN - TOUCH_HEADER_ICON;
    touch_ui_push_clip(ui, x, y, close_x - x, TOUCH_HEADER_ICON);
    touch_ui_text(ui, x, touch_ui_centered_text_y(ui, y, TOUCH_HEADER_ICON, TouchText::normal), title, palette->text_highlight,
                  TouchText::normal);
    touch_ui_pop_clip();
    if (touch_ui_button(ui, "##load_close", close_x, y, TOUCH_HEADER_ICON, TOUCH_HEADER_ICON, PIXEL_FONT_CLOSE, TouchButton::plain,
                        TouchText::normal))
    {
        action->closed = true;
    }
    return bottom;
}

// The bar at the bottom, edge to edge: where we are, or what the file is.
static float bar_height(const TouchUi* ui, const char* text)
{
    float room = touch_ui_width(ui) - 2.0f * MARGIN;
    return std::ceil(touch_ui_text_wrapped_height(ui, room, text, TouchText::smaller)) + 2.0f * BAR_PAD + 1.0f;
}

static void draw_bar(const TouchUi* ui, const char* text, float y, float height)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    touch_ui_rect(ui, 0.0f, y, width, height, palette->field_face);
    touch_ui_rect(ui, 0.0f, y, width, 1.0f, palette->panel_dark);
    touch_ui_text_wrapped(ui, MARGIN, y + 1.0f + BAR_PAD, width - 2.0f * MARGIN, text, palette->text, TouchText::smaller);
}

// A list being drawn: only the rows near the visible part are submitted (a
// folder can hold thousands; the gamepad's next row is always among them).
struct LoadList
{
    TouchUi    ui;
    TouchFocus focus;
    float      x = 0.0f;
    float      width = 0.0f;
    float      top = 0.0f;
    float      height = 0.0f;
    float      y = 0.0f;    // the next row's
};

static void list_begin(LoadList* list, const TouchUi* ui, const FilePicker* picker, float x, float top, float width, float height)
{
    list->ui = *ui;
    list->ui.focus = &list->focus;
    list->x = x;
    list->width = width;
    list->top = top;
    list->height = height;
    list->y = top - picker->page_scroll;
    touch_ui_push_clip(ui, x, top, width, height);
}

static bool list_row_near(const LoadList* list, float row_height)
{
    return list->y + row_height > list->top - list->height && list->y < list->top + 2.0f * list->height;
}

static void list_next(LoadList* list, float row_height)
{
    list->y += row_height + GAP;
}

static void list_end(LoadList* list, const TouchUi* ui, FilePicker* picker)
{
    float content = list->y - GAP + picker->page_scroll - list->top;
    touch_ui_keep_focus_in_view(&list->focus, list->top, list->height, &picker->page_scroll);
    touch_ui_drag_scroll(ui, &picker->page_drag, list->x, list->top, list->width, list->height, content, &picker->page_scroll);
    touch_ui_pop_clip();
    // Its scroll bar, when there's more than shown.
    float most = touch_scroll_max(list->height, content);
    if (most > 0.0f)
    {
        float part = list->height / content;
        float bar = std::floor(list->height * part);
        float at = std::floor((list->height - bar) * picker->page_scroll / most);
        touch_ui_rect(ui, list->x + list->width - 2.0f, list->top + at, 2.0f, bar, ui->palette.highlight);
    }
}

static TouchRowTap list_row(LoadList* list, const char* id, const TouchRow* row, float height)
{
    TouchRowTap tap = TouchRowTap::none;
    if (list_row_near(list, height))
    {
        tap = touch_ui_row(&list->ui, id, list->x, list->y, list->width - 4.0f, height, row);
    }
    list_next(list, height);
    return tap;
}

// The first row of a list that just opened takes the gamepad's focus.
static void focus_first(FilePicker* picker)
{
    if (picker->page_opened)
    {
        picker->page_opened = false;
        touch_ui_focus_next();
    }
}

static void draw_files(FilePicker* picker, const FilePickerState* state, LoadList* list, FilePickerAction* action)
{
    const Localization* strings = state->strings;
    if (state->standalone)
    {
        TouchRow row;
        row.name = piccolo_text(strings, Str::picker_standalone);
        row.opens = true;
        if (list_row(list, "##standalone", &row, ROW) == TouchRowTap::row)
        {
            action->press = FilePickerPress::standalone;
        }
    }
    TouchRow parent;
    parent.name = "..";
    if (list_row(list, "##parent", &parent, ROW) == TouchRowTap::row)
    {
        action->press = FilePickerPress::parent;
    }
    char id[32];
    for (size_t i = 0; i < picker->shown_folders.size(); i++)
    {
        uint32_t index = picker->shown_folders[i];
        std::snprintf(id, sizeof(id), "##folder%u", static_cast<unsigned>(index));
        TouchRow row;
        row.name = picker->folders[index].c_str();
        row.opens = true;
        if (list_row(list, id, &row, ROW) == TouchRowTap::row)
        {
            action->press = FilePickerPress::open_folder;
            action->index = static_cast<int32_t>(index);
        }
    }
    uint64_t now = SDL_GetTicks();
    for (size_t i = 0; i < picker->shown_files.size(); i++)
    {
        uint32_t index = picker->shown_files[i];
        bool picked = static_cast<int32_t>(index) == picker->selected_file;
        std::snprintf(id, sizeof(id), "##file%u", static_cast<unsigned>(index));
        TouchRow row;
        row.name = picker->files[index].c_str();
        row.selected = picked;
        row.action = piccolo_text(strings, Str::picker_load);
        row.second = state->selected_archive ? piccolo_text(strings, Str::picker_browse) : nullptr;
        row.focus_action = picked && picker->focus_load;
        if (row.focus_action && list_row_near(list, ROW))
        {
            picker->focus_load = false;
        }
        TouchRowTap tap = list_row(list, id, &row, ROW);
        if (tap == TouchRowTap::action)
        {
            action->press = FilePickerPress::load;
        }
        else if (tap == TouchRowTap::second)
        {
            action->press = FilePickerPress::browse;
        }
        else if (tap == TouchRowTap::row)
        {
            // A tap on the name picks it (and the gamepad's focus goes to LOAD); a double tap loads it.
            bool twice = picked && now - picker->tapped_ms <= DOUBLE_TAP_MS;
            picker->tapped_ms = now;
            picker->focus_load = !twice;
            if (!picked)
            {
                action->select_file = static_cast<int32_t>(index);
            }
            if (twice)
            {
                action->press = FilePickerPress::load;
            }
        }
    }
    if (picker->shown_files.empty() && picker->shown_folders.empty())
    {
        touch_ui_text(&list->ui, list->x, list->y + GAP, piccolo_text(strings, Str::picker_nothing_here),
                      list->ui.palette.text_disabled, TouchText::normal);
        list_next(list, ROW);
    }
}

// FOLDER's list: the game folders, HOME, the volumes.
static void draw_places(FilePicker* picker, const FilePickerState* state, LoadList* list, FilePickerAction* action)
{
    char id[32];
    for (size_t i = 0; i < picker->game_folders.size(); i++)
    {
        std::snprintf(id, sizeof(id), "##place%u", static_cast<unsigned>(i));
        TouchRow row;
        row.name = picker->game_folders[i].c_str();
        focus_first(picker);
        if (list_row(list, id, &row, ROW) == TouchRowTap::row)
        {
            action->press = FilePickerPress::game_folder;
            action->index = static_cast<int32_t>(i);
        }
    }
    TouchRow home;
    home.name = piccolo_text(state->strings, Str::picker_home);
    focus_first(picker);
    if (list_row(list, "##home", &home, ROW) == TouchRowTap::row)
    {
        action->press = FilePickerPress::home;
    }
    for (size_t i = 0; i < picker->volumes.size(); i++)
    {
        std::snprintf(id, sizeof(id), "##volume%u", static_cast<unsigned>(i));
        TouchRow row;
        row.name = picker->volumes[i].c_str();
        if (list_row(list, id, &row, ROW) == TouchRowTap::row)
        {
            action->press = FilePickerPress::volume;
            action->index = static_cast<int32_t>(i);
        }
    }
}

// The cores for the file, or the standalone ones.
static void draw_cores(FilePicker* picker, const FilePickerState* state, LoadList* list, FilePickerAction* action)
{
    char id[32];
    if (picker->page == FilePickerPage::cores && picker->browse_offered)
    {
        TouchRow browse;
        browse.name = piccolo_text(state->strings, Str::picker_browse_archive);
        browse.opens = true;
        focus_first(picker);
        if (list_row(list, "##browse", &browse, ROW) == TouchRowTap::row)
        {
            action->press = FilePickerPress::browse;
        }
    }
    for (size_t i = 0; i < picker->cores.size(); i++)
    {
        int32_t core = picker->cores[i];
        if (core < 0 || core >= state->catalog->count)
        {
            continue;
        }
        const LibretroCoreInfo* info = &state->catalog->entries[core].info;
        std::snprintf(id, sizeof(id), "##core%d", static_cast<int>(core));
        TouchRow row;
        row.name = info->name;
        row.detail = info->version;
        focus_first(picker);
        if (list_row(list, id, &row, TOUCH_ROW_TWO_LINES) == TouchRowTap::row)
        {
            action->press = FilePickerPress::core;
            action->index = core;
        }
    }
}

// FOLDER, FILTER and SHOW ALL FILES, from `y`; `show_all_y`: where the last goes.
static void draw_choices(const TouchUi* ui, FilePicker* picker, const FilePickerState* state, float x, float y, float width,
                         float show_all_y, FilePickerAction* action)
{
    const Localization* strings = state->strings;
    TouchRow folder;
    folder.name = piccolo_text(strings, Str::picker_folder);
    folder.detail = state->folder_preview;
    folder.opens = true;
    focus_first(picker);
    if (touch_ui_row(ui, "##folder", x, y, width, TOUCH_ROW_TWO_LINES, &folder) == TouchRowTap::row)
    {
        action->press = FilePickerPress::places;
        action->volumes_opened = true;
    }
    touch_ui_field(ui, "##filter", x, y + TOUCH_ROW_TWO_LINES + GAP, width, TOUCH_ROW_TWO_LINES,
                   piccolo_text(strings, Str::picker_filter), piccolo_text(strings, Str::picker_filter_hint), picker->filter,
                   sizeof(picker->filter));
    TouchRow all;
    all.name = piccolo_text(strings, Str::picker_show_all);
    all.checkbox = true;
    all.checked = picker->show_all;
    if (touch_ui_row(ui, "##show_all", x, show_all_y, width, ROW, &all) == TouchRowTap::row)
    {
        picker->show_all = !picker->show_all;
        action->press = FilePickerPress::show_all;
    }
}

void load_game_page_draw(FilePicker* picker, const FilePickerState* state, RetroUiFont* pixel_font, int32_t scale,
                         FilePickerAction* action)
{
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = scale;
    ui.palette = *retro_ui_palette();
    touch_ui_begin_overlay(&ui, "##load_game");
    float width = touch_ui_width(&ui);
    float height = touch_ui_height(&ui);
    touch_ui_rect(&ui, 0.0f, 0.0f, width + 1.0f, height + 1.0f, (ui.palette.panel_dark & 0x00FFFFFFu) | RETRO_UI_MODAL_DARK_ALPHA);

    const char* title = piccolo_text(state->strings, Str::picker_title);
    if (picker->page == FilePickerPage::cores)
    {
        title = piccolo_text(state->strings, Str::picker_core);
    }
    else if (picker->page == FilePickerPage::standalone)
    {
        title = piccolo_text(state->strings, Str::picker_standalone);
    }
    else if (picker->page == FilePickerPage::places)
    {
        title = piccolo_text(state->strings, Str::picker_folder);
    }
    bool files = picker->page == FilePickerPage::files;
    bool columns = files && !upright(&ui);
    if (columns)
    {
        touch_columns_begin(&picker->columns);
        ui.columns = &picker->columns;
        picker->columns.part = TouchColumnsPart::header;
    }
    float top = draw_header(&ui, title, !files, action) + GAP;
    float bottom = height;
    const char* bar = picker->page == FilePickerPage::cores ? picker->core_file.c_str() : files ? state->where : "";
    if (bar[0] != '\0')
    {
        float bar_tall = bar_height(&ui, bar);
        bottom -= bar_tall;
        draw_bar(&ui, bar, bottom, bar_tall);
    }
    bottom -= GAP;

    float x = MARGIN;
    float list_width = width - 2.0f * MARGIN;
    float choices = 2.0f * (TOUCH_ROW_TWO_LINES + GAP);
    if (files && !columns)
    {
        draw_choices(&ui, picker, state, x, top, list_width, bottom - ROW, action);
        top += choices;
        bottom -= ROW + GAP;
    }
    else if (files)
    {
        float side = std::floor(list_width * SIDE_SHARE);
        picker->columns.part = TouchColumnsPart::side;
        draw_choices(&ui, picker, state, x, top, side, top + choices, action);
        picker->columns.part = TouchColumnsPart::list;
        x += side + MARGIN;
        list_width -= side + MARGIN;
    }
    LoadList list;
    list_begin(&list, &ui, picker, x, top, list_width, bottom - top);
    switch (picker->page)
    {
    case FilePickerPage::files:
        draw_files(picker, state, &list, action);
        break;
    case FilePickerPage::places:
        draw_places(picker, state, &list, action);
        break;
    case FilePickerPage::cores:
    case FilePickerPage::standalone:
        draw_cores(picker, state, &list, action);
        break;
    }
    list_end(&list, &ui, picker);
    touch_ui_end_screen();
}

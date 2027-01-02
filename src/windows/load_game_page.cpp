// LOAD GAME and CHOOSE FOLDER on a page (load_game_page.h), in retroui's touch look. Retro pixels.

#include "load_game_page.h"
#include "load_game_rules.h"

#include <cmath>
#include <cstdio>
#include <string>

#include <SDL3/SDL.h>   // SDL_GetTicks: the double tap

#include "app_paths.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"
#include "retro_ui_controls.h"
#include "touch_columns.h"
#include "touch_header.h"
#include "touch_list.h"
#include "touch_ui.h"

constexpr float    MARGIN = 8.0f;
constexpr float    GAP = 4.0f;
constexpr float    ROW = TOUCH_ROW_ONE_LINE;
constexpr float    SIDE_SHARE = 0.4f;        // sideways: the choices' column
constexpr float    USE_UPRIGHT = 30.0f;      // USE THIS FOLDER on an upright screen
constexpr float    CHOICE_SIDEWAYS = 30.0f;  // CHOOSE FOLDER: FOLDER and FILTER on a phone held sideways
constexpr float    BAR_PAD = 4.0f;           // inside the bar at the bottom
constexpr uint64_t DOUBLE_TAP_MS = 400;

static bool upright(const TouchUi* ui)
{
    return touch_ui_height(ui) > touch_ui_width(ui);
}

static bool choosing_folder(const FilePicker* picker)
{
    return picker->mode == FilePickerMode::folder;
}

static float text_width(const void* user, const char* text)
{
    return touch_ui_text_width(static_cast<const TouchUi*>(user), text, TouchText::normal);
}

// The end of `path` that fits in a row `width` wide (touch_ui_row's own room).
static void path_in_row(const TouchUi* ui, const char* path, float width, bool opens, char* out, size_t size)
{
    float room = width - TOUCH_ROW_PADDING * 1.5f;
    if (opens)
    {
        room -= TOUCH_ROW_PADDING + touch_ui_text_width(ui, PIXEL_FONT_UTF8_ARROW_RIGHT, TouchText::normal);
    }
    load_game_path_end(path, room, text_width, ui, out, size);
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
    if (back && touch_header_back(ui))
    {
        action->press = FilePickerPress::page_back;
    }
    touch_header_page_title(ui, title, back, 1, retro_ui_text_on(palette->bar_face));
    if (touch_header_icon(ui, "##load_close", 0, 1, PIXEL_FONT_CLOSE))
    {
        action->closed = true;
    }
    return bottom;
}

// The bar at the bottom, edge to edge: where we are, or what the file is.
static float bar_height(const TouchUi* ui, const char* text)
{
    float room = touch_ui_width(ui) - 2.0f * MARGIN;
    return std::ceil(touch_ui_text_wrapped_height(ui, room, text, TouchText::help)) + 2.0f * BAR_PAD + 1.0f;
}

static void draw_bar(const TouchUi* ui, const char* text, float y, float height)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    touch_ui_rect(ui, 0.0f, y, width, height, palette->field_face);
    touch_ui_rect(ui, 0.0f, y, width, 1.0f, palette->panel_dark);
    touch_ui_text_wrapped(ui, MARGIN, y + 1.0f + BAR_PAD, width - 2.0f * MARGIN, text, palette->text, TouchText::help);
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
    focus_first(picker);   // the list's first row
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
        std::string shown = list_row_near(list, ROW) ? file_picker_row_name(picker->folders[index].c_str(), true) : std::string();
        TouchRow row;
        row.name = shown.c_str();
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
        // A game of another device has its size under its name.
        float tall = index < picker->remote.files.size() ? TOUCH_ROW_TWO_LINES : ROW;
        bool in_view = list_row_near(list, tall);
        std::string shown = in_view ? file_picker_row_name(picker->files[index].c_str(), false) : std::string();
        std::string detail = in_view ? file_picker_row_detail(picker, index, strings) : std::string();
        TouchRow row;
        row.name = shown.c_str();
        row.detail = detail.empty() ? nullptr : detail.c_str();
        row.selected = picked;
        row.action = piccolo_text(strings, Str::picker_load);
        row.second = state->selected_archive ? piccolo_text(strings, Str::picker_browse) : nullptr;
        row.focus_action = picked && picker->focus_load;
        if (row.focus_action && in_view)
        {
            picker->focus_load = false;
        }
        TouchRowTap tap = list_row(list, id, &row, tall);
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
    if (choosing_folder(picker))
    {
        picker->folder_focused = list->focus.has;
    }
    else if (picker->shown_files.empty() && picker->shown_folders.empty())
    {
        touch_ui_text(&list->ui, list->x, list->y + GAP, state->empty,
                      list->ui.palette.text_disabled, TouchText::normal);
        list_next(list, ROW);
    }
}

// A place of FOLDER's list; CHOOSE FOLDER's bar shows the path of the one with the focus.
static bool place_row(FilePicker* picker, LoadList* list, const char* id, const char* name, const char* path)
{
    char end[LIBRETRO_PATH_MAX] = {};
    if (choosing_folder(picker))
    {
        path_in_row(&list->ui, name, list->width - 4.0f, false, end, sizeof(end));
    }
    TouchRow row;
    row.name = choosing_folder(picker) ? end : name;
    float y = list->y;
    bool tapped = list_row(list, id, &row, ROW) == TouchRowTap::row;
    if (list->focus.has && list->focus.y == y)
    {
        picker->place_focused = path;
    }
    return tapped;
}

// FOLDER's list: the game folders, HOME, the volumes, the other devices.
static void draw_places(FilePicker* picker, const FilePickerState* state, LoadList* list, FilePickerAction* action)
{
    char id[32];
    for (size_t i = 0; i < picker->game_folders.size(); i++)
    {
        std::snprintf(id, sizeof(id), "##place%u", static_cast<unsigned>(i));
        focus_first(picker);
        const char* folder = picker->game_folders[i].c_str();
        if (place_row(picker, list, id, folder, folder))
        {
            action->press = FilePickerPress::game_folder;
            action->index = static_cast<int32_t>(i);
        }
    }
    focus_first(picker);
    const char* home = app_paths_home_folder();
    if (place_row(picker, list, "##home", piccolo_text(state->strings, Str::picker_home), home != nullptr ? home : "/"))
    {
        action->press = FilePickerPress::home;
    }
    for (size_t i = 0; i < picker->volumes.size(); i++)
    {
        std::snprintf(id, sizeof(id), "##volume%u", static_cast<unsigned>(i));
        const char* volume = picker->volumes[i].c_str();
        if (place_row(picker, list, id, volume, volume))
        {
            action->press = FilePickerPress::volume;
            action->index = static_cast<int32_t>(i);
        }
    }
    for (size_t i = 0; picker->remote.offered && i < picker->remote.devices.size(); i++)
    {
        const FilePickerDevice* device = &picker->remote.devices[i];
        std::snprintf(id, sizeof(id), "##device%u", static_cast<unsigned>(i));
        TouchRow row;
        row.name = device->name.c_str();
        row.detail = device->state;
        row.opens = true;
        if (list_row(list, id, &row, TOUCH_ROW_TWO_LINES) == TouchRowTap::row)
        {
            action->press = FilePickerPress::device;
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

// FILTER and FOLDER, from `y`, each `height` tall (FILTER first: T48). The
// focus starts in the list, not here; ALTERNATE puts it on FILTER.
static void draw_choices(const TouchUi* ui, FilePicker* picker, const FilePickerState* state, float x, float y, float width,
                         float height, FilePickerAction* action)
{
    const Localization* strings = state->strings;
    if (picker->focus_filter)
    {
        picker->focus_filter = false;   // ALTERNATE: the focus on FILTER, not typing yet
        retro_ui_focus_next();
    }
    // No hint inside it (Andrés, 2026-12-15): FILTER's label says what it is.
    touch_ui_field(ui, "##filter", x, y, width, height, piccolo_text(strings, Str::picker_filter), "", picker->filter,
                   sizeof(picker->filter));
    // LOAD GAME says the place we started in; CHOOSE FOLDER the folder that would be used.
    char end[LIBRETRO_PATH_MAX] = {};
    if (choosing_folder(picker))
    {
        path_in_row(ui, picker->directory, width, true, end, sizeof(end));
    }
    TouchRow folder;
    folder.name = piccolo_text(strings, Str::picker_folder);
    folder.detail = choosing_folder(picker) ? end : state->folder_preview;
    folder.opens = true;
    if (touch_ui_row(ui, "##folder", x, y + height + GAP, width, height, &folder) == TouchRowTap::row)
    {
        action->press = FilePickerPress::places;
        action->volumes_opened = true;
    }
}

// LOAD GAME's last choice: SHOW ALL FILES. CHOOSE FOLDER's: USE THIS FOLDER.
static void draw_last_choice(const TouchUi* ui, FilePicker* picker, const FilePickerState* state, float x, float y, float width,
                             float height, FilePickerAction* action)
{
    if (choosing_folder(picker))
    {
        if (touch_ui_button(ui, "##use_folder", x, y, width, height, piccolo_text(state->strings, Str::picker_use_folder),
                            TouchButton::primary, TouchText::normal))
        {
            action->press = FilePickerPress::use_folder;
        }
        return;
    }
    TouchRow all;
    all.name = piccolo_text(state->strings, Str::picker_show_all);
    all.checkbox = true;
    all.checked = picker->show_all;
    if (touch_ui_row(ui, "##show_all", x, y, width, height, &all) == TouchRowTap::row)
    {
        picker->show_all = !picker->show_all;
        action->press = FilePickerPress::show_all;
    }
}

// The bar's text ("" : no bar). CHOOSE FOLDER has it only on a console (a
// phone says the path in FOLDER), where a place's whole path is read too.
static const char* bar_text(const FilePicker* picker, const FilePickerState* state)
{
    if (choosing_folder(picker))
    {
        if (!retro_ui_console())
        {
            return "";
        }
        return picker->page == FilePickerPage::places ? picker->place_focused.c_str() : picker->directory;
    }
    if (picker->page == FilePickerPage::cores)
    {
        return picker->core_file.c_str();
    }
    return picker->page == FilePickerPage::files ? state->where : "";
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
    // Opaque: the game behind a list of names only got in the way (Andrés, 2026-12-21: "sin alpha").
    touch_ui_rect(&ui, 0.0f, 0.0f, width + 1.0f, height + 1.0f, ui.palette.bar_face | 0xFF000000u);

    bool choosing = choosing_folder(picker);
    const char* title = piccolo_text(state->strings, choosing ? Str::picker_folder_title : Str::picker_title);
    if (!choosing && !picker->title.empty())
    {
        title = picker->title.c_str();   // LOAD GAME · GAME BOY ADVANCE 2 (START A DIFFERENT GAME)
    }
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
    const char* bar = bar_text(picker, state);
    if (bar[0] != '\0')
    {
        float bar_tall = bar_height(&ui, bar);
        bottom -= bar_tall;
        draw_bar(&ui, bar, bottom, bar_tall);
    }
    bottom -= GAP;

    float x = MARGIN;
    float list_width = width - 2.0f * MARGIN;
    float choice = choosing && columns && !retro_ui_console() ? CHOICE_SIDEWAYS : TOUCH_ROW_TWO_LINES;
    float choices = 2.0f * (choice + GAP);
    if (files && !columns)
    {
        float last = choosing ? USE_UPRIGHT : ROW;
        draw_choices(&ui, picker, state, x, top, list_width, choice, action);
        if (!choosing)
        {
            draw_last_choice(&ui, picker, state, x, bottom - last, list_width, last, action);
        }
        top += choices;
        bottom -= last + GAP;
        // A line between FILTER and FOLDER and the list, in the gap over it (Andrés, 2026-12-21).
        touch_ui_rect(&ui, x, top - std::floor(GAP * 0.5f) - 1.0f, list_width, 1.0f, ui.palette.panel_dark);
    }
    else if (files)
    {
        float side = std::floor(list_width * SIDE_SHARE);
        picker->columns.part = TouchColumnsPart::side;
        draw_choices(&ui, picker, state, x, top, side, choice, action);
        draw_last_choice(&ui, picker, state, x, choosing ? bottom - ROW : top + choices, side, ROW, action);
        if (choosing && picker->columns.count > 0)
        {
            // Left from any folder goes to USE THIS FOLDER, the one just drawn.
            picker->columns.side_focused = picker->columns.spots[picker->columns.count - 1].id;
        }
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
    if (files && choosing && !columns)
    {
        draw_last_choice(&ui, picker, state, x, bottom + GAP, list_width, USE_UPRIGHT, action);   // under the folders
    }
    touch_ui_end_screen();
}

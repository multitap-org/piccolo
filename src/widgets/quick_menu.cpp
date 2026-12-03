#include "quick_menu.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app_shell.h"
#include "piccolo_text.h"
#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "host_fs.h"
#include "libretro_host.h"
#include "piccolo_settings.h"
#include "settings_view.h"
#include "shader_params.h"
#include "shader_presets.h"
#include "state_undo.h"
#include "ui_toolkit.h"

// Room for any thumbnail as saved (the picture at x1: a few hundred pixels across).
constexpr uint32_t THUMBNAIL_CAPACITY = 1024;
// The big picture scaled up: never more than this across or down.
constexpr uint32_t PREVIEW_CAPACITY = 4096;

// SAVE STATES: the slot numbers, a row of nine; the picture is never shorter
// than this.
constexpr float NUMBER_GAP = 2.0f;
constexpr float PICTURE_MIN_HEIGHT = 40.0f;
constexpr float PICTURE_LONG_TEXT_HEIGHT = 56.0f;   // shorter: an unreadable slot says ERROR only
constexpr uint32_t SLOT_UNREADABLE_FACE = 0xFF5A2424u;   // an unreadable slot's number
constexpr float TEXT_LINE = 10.0f;                       // a line of dim text in the list

// Option B: the tabs' strip down the panel's left edge, a glyph each.
constexpr float STRIP_WIDTH = 24.0f;         // retro pixels (touch: wider)
constexpr float STRIP_WIDTH_TOUCH = 28.0f;
constexpr float TAB_HEIGHT = 20.0f;
constexpr float TAB_HEIGHT_TOUCH = 24.0f;
constexpr uint32_t GLYPH_SIZE = 9;           // a glyph is 9 x 9 retro pixels

// The tabs' glyphs, drawn for piccolo ('#' lit), in QuickMenuPage's order.
static const char* const GLYPHS[static_cast<uint32_t>(QuickMenuPage::count)][GLYPH_SIZE] = {
    {"..#......", "..##.....", "..###....", "..####...", "..#####..", "..####...", "..###....", "..##.....", "..#......"},
    {"####.####", "#..#.#..#", "####.####", ".........", "####.####", "#..#.#..#", "####.####", ".........", "........."},
    {".##...##.", "#..#.#..#", "#..#.#..#", ".##...##.", ".........", "####.####", "#..#.#..#", "#..#.#..#", "........."},
    {"..#####..", ".#..#..#.", "#..#.#..#", "#########", "#..#.#..#", "#########", "#..#.#..#", ".#..#..#.", "..#####.."},
    {"....#....", "....#....", "...###...", "#########", ".#######.", "..#####..", "..##.##..", ".##...##.", ".#.....#."},
    {"#########", "#.#####.#", "#.#####.#", ".#######.", "..#####..", "...###...", "....#....", "...###...", "..#####.."},
    {"...###...", "...#.#...", "...#.#...", "####.####", "#.......#", "####.####", "...#.#...", "...#.#...", "...###..."},
    {"#########", "#.......#", "#.#####.#", "#.......#", "#.#####.#", "#.......#", "#########", "...###...", ".#######."},
    {".#.......", "#########", ".#.......", ".....#...", "#########", ".....#...", "..#......", "#########", "..#......"},
};

// ---------------------------------------------------------------------------
// State

void quick_menu_refresh(QuickMenu* menu)
{
    menu->refresh = true;
}

void quick_menu_update(QuickMenu* menu, const CoreSession* session)
{
    if (!menu->open || !menu->refresh)
    {
        return;
    }
    menu->refresh = false;
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        core_session_slot_info(session, slot, &menu->slots[slot]);
        char path[LIBRETRO_PATH_MAX] = {};
        menu->undo[slot] = core_session_running(session) &&
                           libretro_host_state_path(session->host, slot, path, sizeof(path)) && state_undo_available(path);
    }
}

void quick_menu_state(QuickMenuState* state, const QuickMenu* menu, const Localization* strings, const char* core_name,
                      const char* game_name, bool touch, bool undo_load)
{
    state->strings = strings;
    state->core_name = core_name;
    state->game_name = game_name;
    state->touch = touch;
    state->undo_load = undo_load;
    if (!menu->open)
    {
        // Nothing reads the labels of a closed menu (the draw returns first):
        // the clock and the formatting wait for the frame it opens. The
        // pointers above stay valid in case it opens before this frame's draw.
        return;
    }
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        std::snprintf(state->numbers[slot], sizeof(state->numbers[slot]), "%u", slot);
        std::snprintf(state->slot_names[slot], sizeof(state->slot_names[slot]), "%s %u",
                      piccolo_text(strings, Str::quick_menu_slot), slot);
    }
    // The slot saved last: SAVE STATES opens on it, and says so.
    state->latest = QUICK_MENU_SLOTS;
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        const StateSlotInfo* info = &menu->slots[slot];
        if (info->used && (state->latest == QUICK_MENU_SLOTS || info->modified > menu->slots[state->latest].modified))
        {
            state->latest = slot;
        }
    }
    // Each slot's label: its number, and when it was saved (the time if
    // today, the day otherwise: a slot is narrow).
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    SDL_DateTime today = {};
    SDL_TimeToDateTime(now, &today, true);
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        char* label = state->labels[slot];
        const StateSlotInfo* info = &menu->slots[slot];
        if (!info->used)
        {
            std::snprintf(label, QUICK_MENU_LABEL_MAX, "%u", slot);
            continue;
        }
        SDL_DateTime date = {};
        SDL_TimeToDateTime(info->modified, &date, true);
        if (date.year == today.year && date.month == today.month && date.day == today.day)
        {
            std::snprintf(label, QUICK_MENU_LABEL_MAX, "%u \xC2\xB7 %02d:%02d", slot, date.hour, date.minute);
        }
        else
        {
            std::snprintf(label, QUICK_MENU_LABEL_MAX, "%u \xC2\xB7 %02d-%02d", slot, date.month, date.day);
        }
    }
    // The selected slot's full date, on its big picture (a tile's label has
    // room only for the time or the day: Andrés, testing round 2).
    state->when[0] = '\0';
    const StateSlotInfo* selected = &menu->slots[menu->slot];
    if (selected->used)
    {
        SDL_DateTime date = {};
        SDL_TimeToDateTime(selected->modified, &date, true);
        std::snprintf(state->when, sizeof(state->when), "%04d-%02d-%02d %02d:%02d", date.year, date.month, date.day,
                      date.hour, date.minute);
    }
}

// ---------------------------------------------------------------------------
// Drawing

// The aspect the pictures are drawn at: the selected slot's, else any slot's
// (one game: they're all the same), else 4:3.
static float picture_aspect(const QuickMenu* menu)
{
    const UiPicture* selected = &menu->thumbs[menu->slot];
    if (selected->modified != 0 && selected->width > 0 && selected->height > 0)
    {
        return static_cast<float>(selected->width) / static_cast<float>(selected->height);
    }
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        const UiPicture* thumb = &menu->thumbs[slot];
        if (thumb->modified != 0 && thumb->width > 0 && thumb->height > 0)
        {
            return static_cast<float>(thumb->width) / static_cast<float>(thumb->height);
        }
    }
    return 4.0f / 3.0f;
}

// `width` across at `aspect`, no taller than `room_height` (narrower then):
// bounded horizontally, so a widescreen picture is shorter.
static void fit_picture(float width, float room_height, float aspect, float* out_width, float* out_height)
{
    float picture_width = width;
    float picture_height = width / aspect;
    if (picture_height > room_height)
    {
        picture_height = room_height;
        picture_width = room_height * aspect;
    }
    *out_width = static_cast<float>(static_cast<int>(picture_width));
    *out_height = static_cast<float>(static_cast<int>(picture_height));
}

// What runs: "GAME - CORE" (the pixel font draws it in capitals).
static void running_text(const QuickMenuState* state, char* out, size_t out_size)
{
    if (state->game_name[0] != '\0')
    {
        std::snprintf(out, out_size, "%s - %s", state->game_name, state->core_name);
    }
    else
    {
        std::snprintf(out, out_size, "%s", state->core_name);
    }
}

// Two items share a row when both labels fit in half of it; otherwise
// (option B's narrow column on a phone) they stack.
static bool pair_fits(const TouchUi* ui, const char* first, const char* second, float half)
{
    float widest = touch_ui_text_width(ui, first, TouchText::normal);
    float other = touch_ui_text_width(ui, second, TouchText::normal);
    widest = other > widest ? other : widest;
    return widest + 8.0f <= half;
}

// One item of the list (a whole row, or half of a pair).
static bool item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const char* id, float x, float y,
                 float width, const SidePanelItem* entry)
{
    return side_panel_item(ui, &menu->panel, frame, id, x, y, width, SIDE_PANEL_ROW, entry);
}

// A text in as many lines as it needs (never cut). Returns the y under it.
static float text_lines(const TouchUi* ui, const char* text, uint32_t color, float x, float width, float y)
{
    float height = touch_ui_text_wrapped(ui, x, y, width, text, color, TouchText::normal);
    return y + (height > TEXT_LINE ? height : TEXT_LINE) + SIDE_PANEL_GAP;
}

// The main list. Returns the y under it.
static float draw_list(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame,
                         float x, float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    float half = std::floor((width - SIDE_PANEL_GAP) * 0.5f);
    float step = SIDE_PANEL_ROW + SIDE_PANEL_GAP;

    char running[600] = {};
    running_text(state, running, sizeof(running));
    y = text_lines(ui, running, ui->palette.text_disabled, x, width, y);

    SidePanelItem resume;
    resume.label = piccolo_text(strings, Str::quick_menu_resume);
    resume.help = piccolo_text(strings, Str::quick_menu_resume_help);
    resume.style = TouchButton::primary;
    resume.first_tap_acts = QUICK_MENU_TOUCH_RESUME_FIRST_TAP;
    resume.focus_now = true;
    if (item(ui, menu, frame, "##resume", x, y, width, &resume))
    {
        action->press = QuickMenuPress::resume;
    }
    y += step;

    if (QUICK_MENU_QUICK_SLOTS_ON_LIST)
    {
        SidePanelItem quick_save;
        quick_save.label = piccolo_text(strings, Str::quick_menu_quick_save);
        quick_save.help = piccolo_text(strings, Str::quick_menu_quick_save_help);
        bool side_by_side = pair_fits(ui, quick_save.label, piccolo_text(strings, Str::quick_menu_quick_load), half);
        float pair_width = side_by_side ? half : width;
        quick_save.centered = side_by_side;
        if (item(ui, menu, frame, "##quick_save", x, y, pair_width, &quick_save))
        {
            action->press = QuickMenuPress::quick_save;
        }
        if (!side_by_side)
        {
            y += step;
        }
        SidePanelItem quick_load;
        quick_load.label = piccolo_text(strings, Str::quick_menu_quick_load);
        quick_load.enabled = menu->slots[QUICK_SLOT].used;
        quick_load.centered = side_by_side;   // as LOAD: nothing to load from an empty slot
        quick_load.help = piccolo_text(strings, quick_load.enabled                  ? Str::quick_menu_quick_load_help
                                             : menu->slots[QUICK_SLOT].unreadable ? Str::quick_menu_load_unreadable
                                                                                  : Str::quick_menu_quick_load_empty);
        if (item(ui, menu, frame, "##quick_load", x + width - pair_width, y, pair_width, &quick_load))
        {
            action->press = QuickMenuPress::quick_load;
        }
        y += step;
    }

    SidePanelItem dvr;
    dvr.label = piccolo_text(strings, Str::quick_menu_dvr);
    dvr.help = piccolo_text(strings, Str::quick_menu_dvr_help);
    if (item(ui, menu, frame, "##dvr", x, y, width, &dvr))
    {
        action->press = QuickMenuPress::dvr;   // a window widget: it replaces QUICK MENU
    }
    y += step;

    SidePanelItem shot;
    shot.label = piccolo_text(strings, Str::quick_menu_screenshot);
    shot.help = piccolo_text(strings, Str::quick_menu_screenshot_help);
    if (item(ui, menu, frame, "##screenshot", x, y, width, &shot))
    {
        action->press = QuickMenuPress::screenshot;
    }
    y += step;

    SidePanelItem soft;
    soft.label = piccolo_text(strings, Str::quick_menu_reset);
    soft.help = piccolo_text(strings, Str::quick_menu_reset_help);
    SidePanelItem hard;
    hard.label = piccolo_text(strings, Str::quick_menu_hard_reset);
    hard.help = piccolo_text(strings, Str::quick_menu_hard_reset_help);
    bool resets_side_by_side = pair_fits(ui, soft.label, hard.label, half);
    float resets_width = resets_side_by_side ? half : width;
    soft.centered = resets_side_by_side;
    hard.centered = resets_side_by_side;
    if (item(ui, menu, frame, "##soft_reset", x, y, resets_width, &soft))
    {
        action->press = QuickMenuPress::soft_reset;
    }
    if (!resets_side_by_side)
    {
        y += step;
    }
    if (item(ui, menu, frame, "##hard_reset", x + width - resets_width, y, resets_width, &hard))
    {
        action->press = QuickMenuPress::hard_reset;
    }
    y += step;

    SidePanelItem close;
    close.label = piccolo_text(strings, Str::quick_menu_close_game);
    close.help = piccolo_text(strings, Str::quick_menu_close_game_help);
    close.style = TouchButton::ghost;
    if (item(ui, menu, frame, "##close_game", x, y, width, &close))
    {
        action->press = QuickMenuPress::close_game;
    }
    y += step;
    return y;
}

// A tab: its name, its help, and whether it's there and usable.
struct TabInfo
{
    Str  name;
    Str  help;
    bool shown;
    bool enabled;
};

static TabInfo tab_info(QuickMenuPage page)
{
    switch (page)
    {
    case QuickMenuPage::list:
        return {Str::quick_menu_tab_game, Str::quick_menu_tab_game_help, true, true};
    case QuickMenuPage::states:
        return {Str::quick_menu_tab_states, Str::quick_menu_states_help, true, true};
    case QuickMenuPage::remote:
        return {Str::quick_menu_remote, Str::quick_menu_remote_help, true, true};
    case QuickMenuPage::netplay:
        return {Str::quick_menu_netplay, Str::quick_menu_not_yet, QUICK_MENU_SHOW_NETPLAY, false};
    case QuickMenuPage::cheats:
        return {Str::quick_menu_cheats, Str::quick_menu_not_yet, QUICK_MENU_SHOW_CHEATS, false};
    case QuickMenuPage::achievements:
        return {Str::quick_menu_achievements, Str::quick_menu_not_yet, QUICK_MENU_SHOW_ACHIEVEMENTS, false};
    case QuickMenuPage::controls:
        return {Str::quick_menu_tab_controls, Str::quick_menu_tab_controls_help, true, true};
    case QuickMenuPage::picture:
        return {Str::quick_menu_tab_picture, Str::quick_menu_tab_picture_help, true, true};
    case QuickMenuPage::options:
        return {Str::quick_menu_tab_core_options, Str::quick_menu_tab_options_help, true, true};
    case QuickMenuPage::count:
        break;
    }
    return {Str::quick_menu_tab_game, Str::quick_menu_tab_game_help, false, false};
}

// A glyph, its top left at (x, y), in `argb`.
static void draw_glyph(const TouchUi* ui, QuickMenuPage page, float x, float y, uint32_t argb)
{
    const char* const* rows = GLYPHS[static_cast<uint32_t>(page)];
    for (uint32_t row = 0; row < GLYPH_SIZE; row++)
    {
        for (uint32_t column = 0; column < GLYPH_SIZE; column++)
        {
            if (rows[row][column] == '#')
            {
                touch_ui_rect(ui, x + static_cast<float>(column), y + static_cast<float>(row), 1.0f, 1.0f, argb);
            }
        }
    }
}

// The strip of tabs down the panel's left edge, from `top`: a glyph each,
// the open one lit with a bar at its left. A tab opens on the first tap (a
// tab does nothing to the game); a greyed one says IN DEVELOPMENT.
static void draw_strip(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame,
                       float top, float strip_width, QuickMenuAction* action)
{
    const RetroUiPalette* palette = &ui->palette;
    float tab_height = state->touch ? TAB_HEIGHT_TOUCH : TAB_HEIGHT;
    float y = side_panel_strip_begin(ui, &menu->panel, frame, top, strip_width) + SIDE_PANEL_GAP;
    for (uint32_t i = 0; i < static_cast<uint32_t>(QuickMenuPage::count); i++)
    {
        QuickMenuPage page = static_cast<QuickMenuPage>(i);
        TabInfo info = tab_info(page);
        if (!info.shown)
        {
            continue;
        }
        bool open = page == menu->page;
        char id[16];
        std::snprintf(id, sizeof(id), "##tab%u", i);
        SidePanelItem tab;
        tab.label = "";
        tab.name = piccolo_text(state->strings, info.name);
        tab.help = piccolo_text(state->strings, info.help);
        tab.enabled = info.enabled;
        tab.style = TouchButton::plain;   // no face: the strip is the background
        tab.first_tap_acts = true;
        tab.open_tab = open;
        tab.focus_now = open && menu->focus_tabs;
        if (open)
        {
            touch_ui_rect(ui, frame->x + 1.0f, y, strip_width - 1.0f, tab_height, palette->panel_face);
            touch_ui_rect(ui, frame->x + 1.0f, y, 2.0f, tab_height, palette->highlight);
        }
        if (side_panel_item(ui, &menu->panel, frame, id, frame->x + 1.0f, y, strip_width - 1.0f, tab_height, &tab))
        {
            action->open_page = true;
            action->page = page;
        }
        uint32_t color = !info.enabled ? palette->text_disabled : open ? palette->text_highlight : palette->text;
        float glyph = static_cast<float>(GLYPH_SIZE);
        draw_glyph(ui, page, std::floor(frame->x + (strip_width - glyph) * 0.5f), std::floor(y + (tab_height - glyph) * 0.5f),
                   color);
        y += tab_height + SIDE_PANEL_GAP * 0.5f;
    }
    side_panel_strip_end(ui, &menu->panel, frame, strip_width, y);
    menu->focus_tabs = false;
}

// A tab whose part isn't there yet.
static float draw_not_yet(const TouchUi* ui, const QuickMenuState* state, float x, float y)
{
    touch_ui_text(ui, x, y, piccolo_text(state->strings, Str::quick_menu_not_yet), ui->palette.text_disabled,
                  TouchText::normal);
    return y + TEXT_LINE + SIDE_PANEL_GAP;
}

// --- CORE OPTIONS, CONTROLS, SHADER: rows and their lists ---------------------

// A text that lasts the frame (the help bar reads it after the rows).
static char* frame_text(QuickMenu* menu)
{
    char* text = menu->texts[menu->text_count % QUICK_MENU_TEXTS];
    menu->text_count++;
    text[0] = '\0';
    return text;
}

static void open_picker(QuickMenu* menu, QuickMenuPicker picker, uint32_t index)
{
    menu->picker = picker;
    menu->picker_index = index;
    menu->page_changed = true;   // the list at its top, the focus on the current value
}

static void close_picker(QuickMenu* menu)
{
    menu->back_to = menu->picker;
    menu->back_to_index = menu->picker_index;
    menu->picker = QuickMenuPicker::none;
    menu->page_changed = true;
}

// A row with its value: pressed, its list comes. Returns the y under it.
static float choice_row_in(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker, uint32_t index,
                           const char* label, const char* value, const char* help, bool first, bool one_line, float x,
                           float width, float y)
{
    float height = one_line ? SIDE_PANEL_ROW : SIDE_PANEL_VALUE_ROW;
    char id[32];
    std::snprintf(id, sizeof(id), "##choice%d_%u", static_cast<int>(picker), index);
    SidePanelItem entry;
    entry.label = label;
    entry.value = value;
    entry.value_beside = one_line;
    entry.help = help;
    entry.focus_now = menu->back_to == QuickMenuPicker::none ? first : menu->back_to == picker && menu->back_to_index == index;
    if (side_panel_item(ui, &menu->panel, frame, id, x, y, width, height, &entry))
    {
        open_picker(menu, picker, index);
    }
    return y + height + SIDE_PANEL_GAP;
}

static float choice_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker, uint32_t index,
                        const char* label, const char* value, const char* help, bool first, float x, float width, float y)
{
    return choice_row_in(ui, menu, frame, picker, index, label, value, help, first, false, x, width, y);
}

// One value of the list up. True when it was chosen.
static bool choice_item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, uint32_t index, const char* label,
                        const char* help, bool current, float x, float width, float* y)
{
    char id[32];
    std::snprintf(id, sizeof(id), "##value%u", index);
    SidePanelItem entry;
    entry.label = label;
    entry.help = help;
    entry.chosen = current;
    entry.focus_now = current;
    bool chosen = item(ui, menu, frame, id, x, *y, width, &entry);
    *y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    return chosen;
}

// The list's title: the row it belongs to.
static float picker_title(const TouchUi* ui, const char* title, float x, float width, float y)
{
    return text_lines(ui, title, ui->palette.text_disabled, x, width, y);
}

// A wrapped dim line.
static float note(const TouchUi* ui, const char* text, float x, float width, float y)
{
    return text_lines(ui, text, ui->palette.text_disabled, x, width, y);
}

// RESET, the list's last item: the value below applies again.
static bool reset_item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const Localization* strings, float x,
                       float width, float* y)
{
    SidePanelItem entry;
    entry.label = piccolo_text(strings, Str::reset);
    entry.help = piccolo_text(strings, Str::reset_help_override);
    entry.style = TouchButton::ghost;
    bool pressed = item(ui, menu, frame, "##value_reset", x, *y, width, &entry);
    *y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    return pressed;
}

// CORE OPTIONS' list: SAVE TO's layers, the sections, or an option's values.
static float draw_options_picker(const TouchUi* ui, QuickMenu* menu, CoreOptionsUi* options_ui,
                                 const CoreOptionsUiState* state, SidePanelFrame* frame, float x, float width, float y,
                                 QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const LibretroOptions* options = state->options;
    if (menu->picker == QuickMenuPicker::layer)
    {
        y = picker_title(ui, piccolo_text(strings, Str::core_options_save_to), x, width, y);
        const CoreOptionLayer layers[3] = {CoreOptionLayer::core, CoreOptionLayer::directory, CoreOptionLayer::game};
        const bool exists[3] = {true, state->has_folder, state->has_game};
        for (uint32_t i = 0; i < 3; i++)
        {
            if (!exists[i])
            {
                continue;
            }
            const char* name = core_options_ui_layer_name(state, layers[i], frame_text(menu), QUICK_MENU_TEXT_MAX);
            if (choice_item(ui, menu, frame, i, name, piccolo_text(strings, Str::core_options_save_to_help),
                            options_ui->layer == layers[i], x, width, &y))
            {
                options_ui->layer = layers[i];
                close_picker(menu);
            }
        }
        return y;
    }
    if (menu->picker == QuickMenuPicker::section)
    {
        y = picker_title(ui, piccolo_text(strings, Str::core_options_section), x, width, y);
        bool has_general = core_options_ui_fix_section(options_ui, options);
        if (has_general && choice_item(ui, menu, frame, 0, piccolo_text(strings, Str::core_options_general), nullptr,
                                       options_ui->section.empty(), x, width, &y))
        {
            options_ui->section.clear();
            close_picker(menu);
        }
        for (uint32_t c = 0; c < options->category_count; c++)
        {
            const LibretroOptionCategory* category = &options->categories[c];
            if (choice_item(ui, menu, frame, c + 1, category->label, category->info, options_ui->section == category->key, x,
                            width, &y))
            {
                options_ui->section = category->key;
                close_picker(menu);
            }
        }
        return y;
    }
    if (menu->picker_index >= options->count)
    {
        close_picker(menu);   // the core declared other options
        return y;
    }
    const LibretroOption* option = &options->options[menu->picker_index];
    y = picker_title(ui, core_options_ui_option_label(option, !options_ui->section.empty()), x, width, y);
    uint32_t current = core_options_ui_current(options_ui, state, option);
    for (uint32_t v = 0; v < option->value_count; v++)
    {
        if (choice_item(ui, menu, frame, v, core_options_ui_value_label(option, v), option->info, v == current, x, width, &y))
        {
            action->config.options.set = true;
            action->config.options.key = option->key;
            action->config.options.value = option->values[v];
            close_picker(menu);
        }
    }
    if (core_options_ui_stored_here(options_ui, state, option) && reset_item(ui, menu, frame, strings, x, width, &y))
    {
        action->config.options.reset = true;
        action->config.options.key = option->key;
        close_picker(menu);
    }
    return y;
}

// CORE OPTIONS: SAVE TO, SECTION (only when the core has categories), then
// that section's options.
static float draw_options(const TouchUi* ui, QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* quick,
                          SidePanelFrame* frame, float x, float width, float y, QuickMenuAction* action)
{
    const CoreOptionsUiState* state = quick->config != nullptr ? &quick->config->options : nullptr;
    if (state == nullptr || options_ui == nullptr || state->options == nullptr || state->options->count == 0)
    {
        return note(ui, piccolo_text(quick->strings, Str::core_options_none), x, width, y);
    }
    const Localization* strings = state->strings;
    const LibretroOptions* options = state->options;
    core_options_ui_fix_layer(options_ui, state);
    core_options_ui_fix_section(options_ui, options);
    if (menu->picker != QuickMenuPicker::none)
    {
        return draw_options_picker(ui, menu, options_ui, state, frame, x, width, y, action);
    }
    y = choice_row(ui, menu, frame, QuickMenuPicker::layer, 0, piccolo_text(strings, Str::core_options_save_to),
                   core_options_ui_layer_name(state, options_ui->layer, frame_text(menu), QUICK_MENU_TEXT_MAX),
                   piccolo_text(strings, Str::core_options_save_to_help), true, x, width, y);
    if (options->category_count > 0)
    {
        const char* section = piccolo_text(strings, Str::core_options_general);
        for (uint32_t c = 0; c < options->category_count; c++)
        {
            section = options_ui->section == options->categories[c].key ? options->categories[c].label : section;
        }
        y = choice_row(ui, menu, frame, QuickMenuPicker::section, 0, piccolo_text(strings, Str::core_options_section), section,
                       piccolo_text(strings, Str::quick_menu_section_help), false, x, width, y);
    }
    touch_ui_rect(ui, x, y, width, 1.0f, ui->palette.panel_light);
    y += 1.0f + SIDE_PANEL_GAP;
    bool categorized = !options_ui->section.empty();
    for (uint32_t i = 0; i < options->count; i++)
    {
        const LibretroOption* option = &options->options[i];
        if (!option->visible || !core_options_ui_in_section(options, option, options_ui->section))
        {
            continue;
        }
        // Its value, after the mark of the layer that stores it (C / D / G).
        char value[QUICK_MENU_TEXT_MAX];
        const char* marker = core_options_ui_marker(state, option->key);
        std::snprintf(value, sizeof(value), "%s%s%s", marker, marker[0] != '\0' ? " \xC2\xB7 " : "",
                      core_options_ui_value_label(option, core_options_ui_current(options_ui, state, option)));
        y = choice_row(ui, menu, frame, QuickMenuPicker::option, i, core_options_ui_option_label(option, categorized), value,
                       option->info != nullptr ? option->info : "", false, x, width, y);
    }
    return y;
}

// CONTROLS: each port's core device (the ports whose core offers more than one).
static float draw_controls(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* quick, SidePanelFrame* frame, float x,
                           float width, float y, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    const LibretroHost* host = state != nullptr && state->game_loaded ? state->host : nullptr;
    uint32_t ports = host != nullptr ? state->ports : 0;
    ports = host != nullptr && ports > host->input_info.port_count ? host->input_info.port_count : ports;
    if (menu->picker == QuickMenuPicker::device && menu->picker_index < ports)
    {
        uint32_t port = menu->picker_index;
        char* title = frame_text(menu);
        std::snprintf(title, QUICK_MENU_TEXT_MAX, "%s %u", piccolo_text(strings, Str::quick_menu_device), port + 1);
        y = picker_title(ui, title, x, width, y);
        const LibretroPortControllers* types = &host->input_info.ports[port];
        for (uint32_t t = 0; t < types->count; t++)
        {
            if (choice_item(ui, menu, frame, t, types->types[t].description,
                            piccolo_text(strings, Str::quick_menu_device_help), types->types[t].id == host->port_devices[port],
                            x, width, &y))
            {
                action->config.press = CoreConfigPress::port_device;
                action->config.port = port;
                action->config.device = types->types[t].id;
                close_picker(menu);
            }
        }
        return y;
    }
    bool first = true;
    for (uint32_t p = 0; p < ports; p++)
    {
        if (host->input_info.ports[p].count < 2)
        {
            continue;   // nothing to choose
        }
        char* label = frame_text(menu);
        std::snprintf(label, QUICK_MENU_TEXT_MAX, "%s %u", piccolo_text(strings, Str::quick_menu_device), p + 1);
        const char* current = libretro_input_controller_name(&host->input_info, p, host->port_devices[p]);
        y = choice_row(ui, menu, frame, QuickMenuPicker::device, p, label, current != nullptr ? current : "?",
                       piccolo_text(strings, Str::quick_menu_device_help), first, x, width, y);
        first = false;
    }
    if (first)
    {
        y = note(ui, piccolo_text(strings, Str::quick_menu_controls_none), x, width, y);
    }
    return y;
}

// The change goes to SHADER's scope, through the settings' own edit.
static void edit_setting(const QuickMenu* menu, const char* key, const SettingRowAction* change, QuickMenuAction* action)
{
    SettingsUiEdit* edit = &action->config.setting;
    if (edit->count < SETTINGS_UI_EDITS_MAX)
    {
        SettingsUiEditEntry* entry = &edit->entries[edit->count];
        edit->count++;
        entry->scope = menu->shader_scope;
        std::snprintf(entry->key, sizeof(entry->key), "%s", key);
        entry->action = *change;
    }
}

static void set_preset(const QuickMenu* menu, const char* path, QuickMenuAction* action)
{
    static SettingRowAction change;   // (its text is big for the stack)
    change = SettingRowAction{};
    change.edit = path[0] != '\0' ? SettingRowEdit::set_text : SettingRowEdit::reset;
    std::snprintf(change.text, sizeof(change.text), "%s", path);
    edit_setting(menu, PICCOLO_VIDEO_SHADER_PRESET, &change, action);
}

static const char* enum_label(const Localization* strings, const SettingEnumValue* value)
{
    return value->label == SETTING_NO_TEXT ? value->key : piccolo_text_id(strings, value->label);
}

// A preset's file name without its folder and extension.
static std::string preset_label(const std::string& path)
{
    size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

static const char* scope_name(const Localization* strings, SettingLayer layer)
{
    return piccolo_text(strings, layer == SettingLayer::game   ? Str::quick_menu_scope_game
                                 : layer == SettingLayer::core ? Str::quick_menu_scope_core
                                                               : Str::scope_global);
}

// Upright: a choice's value under its name. Else on one line, so the whole tab fits.
static float picture_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker,
                         const char* label, const char* value, const char* help, bool first, float x, float width, float y)
{
    bool upright = touch_ui_height(ui) > touch_ui_width(ui);
    return choice_row_in(ui, menu, frame, picker, 0, label, value, help, first, !upright, x, width, y);
}

// "NAME: ON". `text` is the frame's.
static SidePanelItem toggle_item(QuickMenu* menu, const Localization* strings, const char* name, bool on, const char* help)
{
    char* label = frame_text(menu);
    std::snprintf(label, QUICK_MENU_TEXT_MAX, "%s: %s", name,
                  piccolo_text(strings, on ? Str::quick_menu_on : Str::quick_menu_off));
    SidePanelItem toggle;
    toggle.label = label;
    toggle.name = name;
    toggle.centered = true;
    toggle.help = help;
    return toggle;
}

// The buttons' places: one under the other upright, else two to a row.
struct PictureButtons
{
    float    x = 0.0f;
    float    width = 0.0f;
    float    y = 0.0f;       // the row's
    bool     upright = false;
    uint32_t count = 0;      // placed so far
};

static bool picture_button(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, PictureButtons* buttons,
                           const char* id, const SidePanelItem* entry)
{
    float step = SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    bool right = !buttons->upright && buttons->count % 2 == 1;
    float width = buttons->upright ? buttons->width : std::floor((buttons->width - SIDE_PANEL_GAP) * 0.5f);
    float x = right ? buttons->x + buttons->width - width : buttons->x;
    bool pressed = item(ui, menu, frame, id, x, buttons->y, width, entry);
    buttons->count++;
    if (buttons->upright || right)
    {
        buttons->y += step;
    }
    return pressed;
}

// COLOR or GEOMETRY: on or off at PICTURE's scope.
static void picture_switch(const TouchUi* ui, QuickMenu* menu, const Settings* settings, const Localization* strings,
                           SidePanelFrame* frame, PictureButtons* buttons, const char* id, const char* key,
                           QuickMenuAction* action)
{
    SettingRowState row = {};
    if (!settings_view_row(settings, strings, menu->shader_scope, key, &row))
    {
        return;
    }
    SidePanelItem toggle = toggle_item(menu, strings, row.label, row.checked, row.help);
    if (picture_button(ui, menu, frame, buttons, id, &toggle))
    {
        static SettingRowAction change;   // (its text is big for the stack)
        change = SettingRowAction{};
        change.edit = SettingRowEdit::set_bool;
        change.boolean = !row.checked;
        edit_setting(menu, key, &change, action);
    }
}

// PARAMETERS: the shader's own, a slider each (one with no range is a title).
static float draw_params(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* quick, SidePanelFrame* frame, float x,
                         float width, float y, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    y = picker_title(ui, piccolo_text(strings, Str::quick_menu_params), x, width, y);
    const std::vector<ShaderParam>* params = quick->params;
    if (params == nullptr || menu->param_values.size() != params->size())
    {
        return note(ui, piccolo_text(strings, Str::quick_menu_params_none), x, width, y);
    }
    char* help = frame_text(menu);
    if (frame->input == SidePanelInput::nav && quick->reset_button[0] != '\0')
    {
        std::snprintf(help, QUICK_MENU_TEXT_MAX, piccolo_text(strings, Str::quick_menu_param_help_reset), quick->reset_button);
    }
    else
    {
        std::snprintf(help, QUICK_MENU_TEXT_MAX, "%s",
                      piccolo_text(strings, frame->input == SidePanelInput::nav ? Str::quick_menu_param_help
                                                                              : Str::quick_menu_param_help_drag));
    }
    bool first = true;
    bool any_here = false;
    for (size_t i = 0; i < params->size(); i++)
    {
        const ShaderParam* param = &(*params)[i];
        if (!shader_params_usable(param))
        {
            y = note(ui, param->description.c_str(), x, width, y);
            continue;
        }
        any_here = any_here || menu->param_here[i];
        float value = menu->param_values[i];
        char text[48];
        shader_params_text(param, value, text, sizeof(text));
        char id[32];
        std::snprintf(id, sizeof(id), "##param%u", static_cast<unsigned>(i));
        SidePanelItem entry;
        entry.label = param->description.c_str();
        entry.value = text;
        entry.help = help;
        entry.focus_now = first;
        entry.fraction = (value - param->minimum) / (param->maximum - param->minimum);
        float fraction = 0.0f;
        int32_t steps = 0;
        if (side_panel_slider(ui, &menu->panel, frame, id, x, y, width, &entry, &fraction, &steps))
        {
            float wanted = steps != 0 ? value + static_cast<float>(steps) * param->step
                                      : param->minimum + fraction * (param->maximum - param->minimum);
            wanted = shader_params_round(param, wanted);
            if (wanted != value)
            {
                action->param_set = true;
                action->param = i;
                action->param_value = wanted;
            }
        }
        if (frame->item_focused && menu->param_reset)
        {
            action->param_reset = true;
            action->param = i;
        }
        first = false;
        y += side_panel_slider_height(ui, width, entry.label, entry.value) + SIDE_PANEL_GAP;
    }
    menu->param_reset = false;
    SidePanelItem reset;
    reset.label = piccolo_text(strings, Str::quick_menu_params_reset);
    reset.help = piccolo_text(strings, any_here ? Str::quick_menu_params_reset_help : Str::quick_menu_params_reset_none);
    reset.style = TouchButton::ghost;
    reset.enabled = any_here;
    if (item(ui, menu, frame, "##params_reset", x, y, width, &reset))
    {
        action->param_reset_all = true;
    }
    return y + SIDE_PANEL_ROW + SIDE_PANEL_GAP;
}

// PICTURE: SCOPE, the preset (from a list), the filter, the switches and IMAGE SETTINGS.
static float draw_picture_tab(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* quick, SidePanelFrame* frame, float x,
                         float width, float y, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    if (state == nullptr || state->settings == nullptr)
    {
        return note(ui, piccolo_text(strings, Str::shader_unavailable), x, width, y);
    }
    const Settings* settings = state->settings;
    const SettingLayer layers[3] = {SettingLayer::global, SettingLayer::core, SettingLayer::game};
    uint32_t scopes = state->core_name[0] == '\0' ? 1 : (state->game_name[0] == '\0' ? 2 : 3);
    uint32_t scope = 0;
    for (uint32_t i = 0; i < 3; i++)
    {
        scope = layers[i] == menu->shader_scope ? i : scope;
    }
    SettingRowState preset = {};
    SettingRowState filter = {};
    if (!settings_view_row(settings, strings, menu->shader_scope, PICCOLO_VIDEO_SHADER_PRESET, &preset) ||
        !settings_view_row(settings, strings, menu->shader_scope, PICCOLO_VIDEO_FILTER, &filter))
    {
        return y;
    }
    // The preset of the scope below: RESET here shows it, so it can't be off here.
    const char* below = scope == 0 ? "" : settings_get_at(settings, layers[scope - 1], PICCOLO_VIDEO_SHADER_PRESET, nullptr);
    bool inherited = below != nullptr && below[0] != '\0';
    std::string current = preset.value;

    if (menu->picker == QuickMenuPicker::scope)
    {
        y = picker_title(ui, piccolo_text(strings, Str::scope), x, width, y);
        for (uint32_t i = 0; i < scopes; i++)
        {
            if (choice_item(ui, menu, frame, i, scope_name(strings, layers[i]), piccolo_text(strings, Str::scope_help), i == scope, x, width, &y))
            {
                menu->shader_scope = layers[i];
                close_picker(menu);
            }
        }
        return y;
    }
    if (menu->picker == QuickMenuPicker::preset)
    {
        y = picker_title(ui, piccolo_text(strings, Str::quick_menu_shader_preset), x, width, y);
        bool listed = current.empty();
        for (size_t i = 0; i < menu->presets.size(); i++)
        {
            listed = listed || menu->presets[i].path == current;
        }
        if (!inherited && choice_item(ui, menu, frame, 0, piccolo_text(strings, Str::shader_preset_none),
                                      piccolo_text(strings, Str::quick_menu_shader_preset_help), current.empty(), x, width, &y))
        {
            set_preset(menu, "", action);
            close_picker(menu);
        }
        if (!listed)
        {
            // One from another folder (CORE CONFIGURATION > SHADER > CHOOSE).
            char* label = frame_text(menu);
            std::snprintf(label, QUICK_MENU_TEXT_MAX, "%s", preset_label(current).c_str());
            if (choice_item(ui, menu, frame, 1, label, nullptr, true, x, width, &y))
            {
                close_picker(menu);
            }
        }
        for (size_t i = 0; i < menu->presets.size(); i++)
        {
            if (choice_item(ui, menu, frame, static_cast<uint32_t>(i) + 2, menu->presets[i].label.c_str(),
                            piccolo_text(strings, Str::quick_menu_shader_preset_help), menu->presets[i].path == current, x,
                            width, &y))
            {
                set_preset(menu, menu->presets[i].path.c_str(), action);
                close_picker(menu);
            }
        }
        if (preset.can_reset && inherited && reset_item(ui, menu, frame, strings, x, width, &y))
        {
            set_preset(menu, "", action);
            close_picker(menu);
        }
        return y;
    }
    if (menu->picker == QuickMenuPicker::params)
    {
        return draw_params(ui, menu, quick, frame, x, width, y, action);
    }
    if (menu->picker == QuickMenuPicker::filter)
    {
        y = picker_title(ui, filter.label, x, width, y);
        static SettingRowAction change;
        for (uint32_t i = 0; i < filter.descriptor->value_count; i++)
        {
            if (choice_item(ui, menu, frame, i, enum_label(strings, &filter.descriptor->values[i]), filter.help,
                            i == filter.enum_index, x, width, &y))
            {
                change = SettingRowAction{};
                change.edit = SettingRowEdit::set_enum;
                change.enum_index = i;
                edit_setting(menu, PICCOLO_VIDEO_FILTER, &change, action);
                close_picker(menu);
            }
        }
        if (filter.can_reset && reset_item(ui, menu, frame, strings, x, width, &y))
        {
            change = SettingRowAction{};
            change.edit = SettingRowEdit::reset;
            edit_setting(menu, PICCOLO_VIDEO_FILTER, &change, action);
            close_picker(menu);
        }
        return y;
    }

    if (!state->shaders_available)
    {
        y = note(ui, piccolo_text(strings, Str::shader_unavailable), x, width, y);
    }
    bool on = !current.empty();
    std::string preset_name = preset_label(current);
    y = picture_row(ui, menu, frame, QuickMenuPicker::scope, piccolo_text(strings, Str::scope),
                    scope_name(strings, layers[scope]), piccolo_text(strings, Str::scope_help), true, x, width, y);
    y = picture_row(ui, menu, frame, QuickMenuPicker::preset, piccolo_text(strings, Str::quick_menu_shader_preset),
                    on ? preset_name.c_str() : piccolo_text(strings, Str::shader_preset_none),
                    piccolo_text(strings, Str::quick_menu_shader_preset_help), false, x, width, y);
    y = picture_row(ui, menu, frame, QuickMenuPicker::filter, filter.label,
                    enum_label(strings, &filter.descriptor->values[filter.enum_index]), filter.help, false, x, width, y);

    PictureButtons buttons;
    buttons.x = x;
    buttons.width = width;
    buttons.y = y;
    buttons.upright = touch_ui_height(ui) > touch_ui_width(ui);
    // SHADER: OFF remembers the preset for ON.
    bool can_toggle = on ? !inherited : !menu->shader_off.empty();
    SidePanelItem toggle = toggle_item(menu, strings, piccolo_text(strings, Str::setting_shader_preset), on,
                                       piccolo_text(strings, can_toggle ? Str::quick_menu_shader_toggle_help
                                                             : on ? Str::quick_menu_shader_inherited : Str::quick_menu_shader_none));
    toggle.enabled = can_toggle;
    if (picture_button(ui, menu, frame, &buttons, "##shader_on", &toggle))
    {
        if (on)
        {
            menu->shader_off = current;
        }
        set_preset(menu, on ? "" : menu->shader_off.c_str(), action);
    }
    SidePanelItem params;
    params.label = piccolo_text(strings, Str::quick_menu_params);
    params.centered = true;
    params.enabled = quick->params != nullptr;
    params.focus_now = menu->back_to == QuickMenuPicker::params;
    params.help = piccolo_text(strings, params.enabled ? Str::quick_menu_params_help : Str::quick_menu_params_none);
    if (picture_button(ui, menu, frame, &buttons, "##params", &params))
    {
        menu->param_reset = false;
        open_picker(menu, QuickMenuPicker::params, 0);
    }
    picture_switch(ui, menu, settings, strings, frame, &buttons, "##color", PICCOLO_IMAGE_COLOR, action);
    picture_switch(ui, menu, settings, strings, frame, &buttons, "##geometry", PICCOLO_VIDEO_GEOMETRY, action);
    SidePanelItem image;
    image.label = piccolo_text(strings, Str::image_title);
    image.help = piccolo_text(strings, Str::quick_menu_image_settings_help);
    image.centered = true;
    float image_y = buttons.count % 2 == 1 && !buttons.upright ? buttons.y + SIDE_PANEL_ROW + SIDE_PANEL_GAP : buttons.y;
    if (item(ui, menu, frame, "##image_settings", x, image_y, width, &image))
    {
        action->press = QuickMenuPress::image_settings;
    }
    return image_y + SIDE_PANEL_ROW + SIDE_PANEL_GAP;
}

// The picked slot's picture, `width` across, at most `height` tall: the one
// scaled up by a whole number (sharp bilinear), or its thumbnail for the
// frame before that one is up; its date at the bottom left, LATEST at the top
// right. An empty or unreadable slot says so. Returns its height.
static float draw_picture(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, float x, float y,
                          float width, float height)
{
    const RetroUiPalette* palette = &ui->palette;
    float aspect = picture_aspect(menu);
    float box_width = 0.0f;
    float box_height = 0.0f;
    fit_picture(width, height, aspect, &box_width, &box_height);
    touch_ui_push_clip(ui, x, y, width, box_height);   // nothing on it runs past it
    touch_ui_rect(ui, x, y, width, box_height, 0xFF000000u);
    float picture_x = std::floor(x + (width - box_width) * 0.5f);
    float scale = static_cast<float>(ui->scale);
    menu->preview_width = box_width * scale;   // what the whole number is chosen for (window pixels)
    menu->preview_height = box_height * scale;
    const UiPicture* picture = nullptr;
    if (menu->preview.shown && menu->preview_slot == menu->slot)
    {
        picture = &menu->preview;
    }
    else if (menu->thumbs[menu->slot].shown)
    {
        picture = &menu->thumbs[menu->slot];
    }
    if (picture != nullptr)
    {
        float u = 0.0f;
        float v = 0.0f;
        video_texture_uv_max(&picture->texture, &u, &v);
        touch_ui_image_smooth(ui, picture->texture.ui_texture, picture_x, y, box_width, box_height, u, v);
    }
    const StateSlotInfo* info = &menu->slots[menu->slot];
    float pad = 3.0f;
    float line = touch_ui_text_height(ui, TouchText::normal);
    if (state->when[0] != '\0')
    {
        // The most that fits: the slot and its date, the slot and its time or
        // day, or the slot alone.
        char full[64];
        std::snprintf(full, sizeof(full), "%s %u \xC2\xB7 %s", piccolo_text(state->strings, Str::quick_menu_slot), menu->slot,
                      state->when);
        const char* when = full;
        if (touch_ui_text_width(ui, when, TouchText::normal) + 2.0f * pad > width)
        {
            when = state->labels[menu->slot];
        }
        if (touch_ui_text_width(ui, when, TouchText::normal) + 2.0f * pad > width)
        {
            when = state->numbers[menu->slot];
        }
        float text_width = touch_ui_text_width(ui, when, TouchText::normal);
        touch_ui_rect(ui, x, y + box_height - line - 2.0f * pad, text_width + 2.0f * pad, line + 2.0f * pad, 0xC0000000u);
        touch_ui_text(ui, x + pad, y + box_height - line - pad, when, palette->text, TouchText::normal);
    }
    if (menu->slot == state->latest)
    {
        const char* latest = piccolo_text(state->strings, Str::quick_menu_latest);
        float text_width = touch_ui_text_width(ui, latest, TouchText::normal);
        touch_ui_rect(ui, x + width - text_width - 2.0f * pad, y, text_width + 2.0f * pad, line + 2.0f * pad, palette->highlight);
        touch_ui_text(ui, x + width - text_width - pad, y + pad, latest, palette->text_highlight, TouchText::normal);
    }
    if (!info->used)
    {
        const char* empty = piccolo_text(state->strings, info->unreadable ? Str::quick_menu_unreadable_long
                                                                           : Str::quick_menu_empty);
        float room = width - 2.0f * pad;
        // Two lines at most of the long text; a small picture says ERROR only.
        if (info->unreadable && (touch_ui_text_wrapped_height(ui, room, empty, TouchText::normal) > 2.0f * line + 1.0f ||
                                 box_height < PICTURE_LONG_TEXT_HEIGHT))
        {
            empty = piccolo_text(state->strings, Str::quick_menu_unreadable);
        }
        uint32_t color = info->unreadable ? 0xFFFF9A8Au : palette->text_disabled;
        float text_width = touch_ui_text_width(ui, empty, TouchText::normal);
        float text_height = touch_ui_text_wrapped_height(ui, room, empty, TouchText::normal);
        float text_x = text_width < room ? std::floor(x + (width - text_width) * 0.5f) : x + pad;
        touch_ui_text_wrapped(ui, text_x, std::floor(y + (box_height - text_height) * 0.5f), room, empty, color,
                              TouchText::normal);
    }
    touch_ui_pop_clip();
    return box_height;
}

// SAVE STATES: the picture, the slot numbers, SAVE / LOAD, the undos.
static float draw_states(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame,
                         float x, float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    float half = std::floor((width - SIDE_PANEL_GAP) * 0.5f);
    float step = SIDE_PANEL_ROW + SIDE_PANEL_GAP;

    // The picture takes the height the rest leaves (the numbers and two rows of buttons).
    float rest = 3.0f * step + SIDE_PANEL_GAP;
    float room = frame->list_bottom - y - rest;
    float tallest = width * 3.0f / 4.0f;
    float height = room < tallest ? room : tallest;
    height = height < PICTURE_MIN_HEIGHT ? PICTURE_MIN_HEIGHT : height;   // shorter than that, the page scrolls
    y += draw_picture(ui, menu, state, x, y, width, height) + SIDE_PANEL_GAP;

    // The numbers, as wide as the picture: lit when the slot holds a state,
    // red when it can't be read, outlined when picked. A press picks (touch:
    // one tap), so nothing is overwritten by accident; A or Enter held saves
    // into it. The quick slot isn't one of them.
    const float slot_count = static_cast<float>(QUICK_MENU_SLOT_LAST - QUICK_MENU_SLOT_FIRST + 1);
    const char* slot_help = piccolo_text(strings, frame->input == SidePanelInput::touch ? Str::quick_menu_slot_help_touch
                                                                                      : Str::quick_menu_slot_help);
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        const StateSlotInfo* info = &menu->slots[slot];
        char id[16];
        std::snprintf(id, sizeof(id), "##slot%u", slot);
        SidePanelItem entry;
        entry.label = state->numbers[slot];
        entry.name = state->slot_names[slot];   // the help bar's name: SLOT 3 (it keeps the pointer past this loop)
        entry.help = slot_help;
        entry.chosen = slot == menu->slot;
        entry.centered = true;
        entry.first_tap_acts = true;
        entry.focus_now = slot == menu->slot;
        entry.hold_ms = static_cast<uint32_t>(INPUT_LONG_PRESS_MS);   // (keys and gamepads only)
        entry.face = info->used ? 0u : info->unreadable ? SLOT_UNREADABLE_FACE : ui->palette.field_face;
        // Whole pixels, the first at the picture's left edge and the last at its right.
        float index = static_cast<float>(slot - QUICK_MENU_SLOT_FIRST);
        float left = std::floor(index * (width + NUMBER_GAP) / slot_count);
        float right = std::floor((index + 1.0f) * (width + NUMBER_GAP) / slot_count) - NUMBER_GAP;
        bool picked = side_panel_item(ui, &menu->panel, frame, id, x + left, y, right - left, SIDE_PANEL_ROW, &entry);
        bool held = side_panel_last_held(frame);
        if (picked || held)
        {
            menu->slot = slot;
        }
        if (held)
        {
            action->press = QuickMenuPress::save;
        }
    }
    y += step;

    const StateSlotInfo* info = &menu->slots[menu->slot];
    SidePanelItem save;
    save.label = piccolo_text(strings, Str::quick_menu_save);
    save.centered = true;
    save.help = piccolo_text(strings, Str::quick_menu_save_help);
    if (item(ui, menu, frame, "##save", x, y, half, &save))
    {
        action->press = QuickMenuPress::save;
    }
    SidePanelItem load;
    load.label = piccolo_text(strings, Str::quick_menu_load);
    load.centered = true;
    load.enabled = info->used;
    load.help = piccolo_text(strings, info->used         ? Str::quick_menu_load_help
                                      : info->unreadable ? Str::quick_menu_load_unreadable
                                                         : Str::quick_menu_load_empty);
    if (item(ui, menu, frame, "##load", x + width - half, y, half, &load))
    {
        action->press = QuickMenuPress::load;
    }
    y += step;

    // The undos (Andrés, 2026-11-26): the picked slot's last save, the last state load.
    SidePanelItem undo_save;
    undo_save.label = piccolo_text(strings, Str::quick_menu_undo_save);
    undo_save.centered = true;
    undo_save.enabled = menu->undo[menu->slot];
    undo_save.help = piccolo_text(strings, undo_save.enabled ? Str::quick_menu_undo_save_help : Str::quick_menu_undo_save_none);
    if (item(ui, menu, frame, "##undo_save", x, y, half, &undo_save))
    {
        action->press = QuickMenuPress::undo_save;
    }
    SidePanelItem undo_load;
    undo_load.label = piccolo_text(strings, Str::quick_menu_undo_load);
    undo_load.centered = true;
    undo_load.enabled = state->undo_load;
    undo_load.help = piccolo_text(strings, undo_load.enabled ? Str::quick_menu_undo_load_help : Str::quick_menu_undo_load_none);
    if (item(ui, menu, frame, "##undo_load", x + width - half, y, half, &undo_load))
    {
        action->press = QuickMenuPress::undo_load;
    }
    y += step;
    return y;
}

// REMOTE PLAY TOGETHER: who is in over a link, each with KICK and BAN; LINK
// AND SETTINGS opens TOOLS > REMOTE PLAY.
static float draw_remote(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame,
                         float x, float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const RetroUiPalette* palette = &ui->palette;
    float half = std::floor((width - SIDE_PANEL_GAP) * 0.5f);
    float step = SIDE_PANEL_ROW + SIDE_PANEL_GAP;

    bool first = true;
    uint32_t shown = 0;
    if (state->remote_live)
    {
        for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
        {
            const GuestWindowGuest* guest = &state->guests[peer];
            if (!guest->present)
            {
                continue;
            }
            shown++;
            char who[160];
            if (guest->port != INPUT_NO_PORT)
            {
                std::snprintf(who, sizeof(who), "%s \xC2\xB7 %s %d", guest->name[0] != '\0' ? guest->name : "?",
                              piccolo_text(strings, Str::guests_player_port), guest->port + 1);
            }
            else
            {
                std::snprintf(who, sizeof(who), "%s \xC2\xB7 %s", guest->name[0] != '\0' ? guest->name : "?",
                              piccolo_text(strings, Str::guests_watch));
            }
            y = text_lines(ui, who, palette->text, x, width, y);
            char kick_id[24];
            char ban_id[24];
            std::snprintf(kick_id, sizeof(kick_id), "##kick%u", peer);
            std::snprintf(ban_id, sizeof(ban_id), "##ban%u", peer);
            SidePanelItem kick;
            kick.label = piccolo_text(strings, Str::guests_kick);
            kick.help = piccolo_text(strings, Str::guests_kick_tip);
            kick.focus_now = first;
            kick.centered = true;
            SidePanelItem ban;
            ban.label = piccolo_text(strings, Str::guests_ban);
            ban.help = piccolo_text(strings, Str::guests_ban_tip);
            ban.centered = true;
            bool kicked = item(ui, menu, frame, kick_id, x, y, half, &kick);
            bool banned = item(ui, menu, frame, ban_id, x + width - half, y, half, &ban);
            if (kicked || banned)
            {
                action->guest.kick = kicked;
                action->guest.ban = banned;
                action->guest.kick_peer = peer;
                std::memcpy(action->guest.kick_key, guest->key, sizeof(action->guest.kick_key));
            }
            first = false;
            y += step + SIDE_PANEL_GAP;
        }
    }
    if (shown == 0)
    {
        const char* none = piccolo_text(strings, state->remote_live ? Str::guests_none : Str::guests_no_link);
        y = text_lines(ui, none, palette->text_disabled, x, width, y);
    }
    SidePanelItem open;
    open.label = piccolo_text(strings, Str::quick_menu_remote_open);
    open.help = piccolo_text(strings, Str::quick_menu_remote_open_help);
    open.opens = true;
    open.focus_now = first;
    if (item(ui, menu, frame, "##remote_open", x, y, width, &open))
    {
        action->press = QuickMenuPress::remote_open;
    }
    y += step;
    return y;
}

void quick_menu_update_shader(QuickMenu* menu, const Settings* settings, const char* core_name, const char* game_name)
{
    if (menu->open && menu->page == QuickMenuPage::picture)
    {
        bool has_core = core_name[0] != '\0';
        settings_view_scope(settings, has_core, has_core && game_name[0] != '\0', &menu->shader_scope,
                            &menu->shader_choose_scope);
    }
}

void quick_menu_update_params(QuickMenu* menu, const QuickMenuState* state, const Settings* settings)
{
    if (menu->picker != QuickMenuPicker::params || state->params == nullptr || state->shader == nullptr || settings == nullptr)
    {
        menu->param_values.clear();
        menu->param_here.clear();
        return;
    }
    const std::vector<ShaderParam>* params = state->params;
    if (menu->param_values.size() == params->size() && menu->param_revision == settings->revision &&
        menu->param_scope == menu->shader_scope && menu->param_shader == *state->shader)
    {
        return;
    }
    menu->param_values.clear();
    menu->param_here.clear();
    for (size_t i = 0; i < params->size(); i++)
    {
        menu->param_values.push_back(shader_params_value(settings, menu->shader_scope, *state->shader, &(*params)[i]));
        menu->param_here.push_back(shader_params_set_here(settings, menu->shader_scope, *state->shader, &(*params)[i]));
    }
    menu->param_revision = settings->revision;
    menu->param_scope = menu->shader_scope;
    menu->param_shader = *state->shader;
}

bool quick_menu_apply_params(QuickMenu* menu, const QuickMenuAction* action, const std::vector<ShaderParam>* params,
                             const std::string* shader, Settings* settings)
{
    bool changed = action->param_set || action->param_reset || action->param_reset_all;
    if (!changed || params == nullptr)
    {
        return false;
    }
    for (size_t i = 0; i < params->size(); i++)
    {
        const ShaderParam* param = &(*params)[i];
        if (action->param_reset_all || (action->param_reset && action->param == i))
        {
            shader_params_reset(settings, menu->shader_scope, *shader, param);
        }
        else if (action->param_set && action->param == i)
        {
            shader_params_set(settings, menu->shader_scope, *shader, param, action->param_value);
        }
    }
    menu->config_used = true;   // saved when it closes
    return true;
}

void quick_menu_read_presets(QuickMenu* menu, const std::vector<std::string>* folders, const char* extension)
{
    menu->presets.clear();
    std::vector<ShaderPresetFile> files;
    shader_presets_list(folders, extension, QUICK_MENU_PRESETS_MAX, &files);
    for (size_t i = 0; i < files.size(); i++)
    {
        QuickMenuPreset preset;
        preset.path = files[i].path;
        preset.label = preset_label(preset.path);
        menu->presets.push_back(preset);
    }
}

// The keyboard's keys on SAVE STATES: 1-9 pick a slot, S saves, L loads.
static void handle_keys(QuickMenu* menu, const QuickMenuState* state, QuickMenuAction* action)
{
    if (state->touch || menu->page != QuickMenuPage::states || ui_toolkit_wants_text())
    {
        return;
    }
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        RetroUiKey key = static_cast<RetroUiKey>(static_cast<int32_t>(RetroUiKey::digit_0) + static_cast<int32_t>(slot));
        if (retro_ui_key_pressed(key, false))
        {
            menu->slot = slot;
            menu->page_changed = true;   // the focus follows (it's on the picked number)
        }
    }
    if (retro_ui_key_pressed(RetroUiKey::s, false))
    {
        action->press = QuickMenuPress::save;
    }
    if (menu->slots[menu->slot].used && retro_ui_key_pressed(RetroUiKey::l, false))
    {
        action->press = QuickMenuPress::load;
    }
}

void quick_menu_draw(QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* state, RetroUiFont* pixel_font,
                     int32_t scale, QuickMenuAction* action)
{
    *action = {};
    menu->text_count = 0;
    if (!menu->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    uint32_t slot_before = menu->slot;
    uint64_t now_ms = SDL_GetTicks();
    if (menu->opening)
    {
        side_panel_open(&menu->panel, now_ms);
        menu->opening = false;
    }
    else if (menu->page_changed)
    {
        side_panel_page(&menu->panel);
    }
    else if (menu->covered)
    {
        menu->panel.move_to = menu->panel.list_focused;
    }
    menu->covered = false;
    menu->page_changed = false;

    retro_ui_push_theme(pixel_font, scale);   // tooltips are the theme's
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = scale;
    ui.palette = *retro_ui_palette();
    SidePanelFrame frame;
    if (side_panel_begin(&ui, "##quick_menu", &menu->panel, now_ms, state->touch, &frame))
    {
        action->closed = true;
    }
    // LB / RB (PAGE UP / DOWN): the next or previous tab that's there and usable.
    uint32_t usable[static_cast<uint32_t>(QuickMenuPage::count)] = {};
    int usable_count = 0;
    int current = 0;
    for (uint32_t i = 0; i < static_cast<uint32_t>(QuickMenuPage::count); i++)
    {
        TabInfo info = tab_info(static_cast<QuickMenuPage>(i));
        if (info.shown && info.enabled)
        {
            if (static_cast<QuickMenuPage>(i) == menu->page)
            {
                current = usable_count;
            }
            usable[usable_count] = i;
            usable_count++;
        }
    }
    int next = retro_ui_tab_switch(current, usable_count);
    if (next >= 0)
    {
        action->open_page = true;
        action->page = static_cast<QuickMenuPage>(usable[next]);
    }
    TouchSidebarTap tap = side_panel_header(&ui, &frame, piccolo_text(strings, tab_info(menu->page).name),
                                            menu->picker != QuickMenuPicker::none);
    if (tap == TouchSidebarTap::back)
    {
        close_picker(menu);
    }
    else if (tap == TouchSidebarTap::close)
    {
        action->closed = true;
    }

    float top = side_panel_top(&ui);
    float strip = state->touch ? STRIP_WIDTH_TOUCH : STRIP_WIDTH;
    draw_strip(&ui, menu, state, &frame, top, strip, action);
    float y = side_panel_list_begin(&ui, &menu->panel, &frame, top);
    float x = frame.x + strip + SIDE_PANEL_MARGIN;
    float width = frame.width - strip - 2.0f * SIDE_PANEL_MARGIN;
    switch (menu->page)
    {
    case QuickMenuPage::states:
        y = draw_states(&ui, menu, state, &frame, x, width, y, action);
        break;
    case QuickMenuPage::remote:
        y = draw_remote(&ui, menu, state, &frame, x, width, y, action);
        break;
    case QuickMenuPage::netplay:
    case QuickMenuPage::cheats:
    case QuickMenuPage::achievements:
        y = draw_not_yet(&ui, state, x, y);
        break;
    case QuickMenuPage::controls:
        y = draw_controls(&ui, menu, state, &frame, x, width, y, action);
        break;
    case QuickMenuPage::picture:
        frame.whole_rows = true;
        y = draw_picture_tab(&ui, menu, state, &frame, x, width, y, action);
        break;
    case QuickMenuPage::options:
        y = draw_options(&ui, menu, options_ui, state, &frame, x, width, y, action);
        break;
    case QuickMenuPage::list:
    case QuickMenuPage::count:
        y = draw_list(&ui, menu, state, &frame, x, width, y, action);
        break;
    }
    side_panel_list_end(&ui, &menu->panel, &frame, y);
    side_panel_help_bar(&ui, &menu->panel, &frame);
    menu->panel_left = frame.x;
    side_panel_end();
    retro_ui_pop_theme();
    handle_keys(menu, state, action);
    action->slot_picked = menu->slot != slot_before;
}

bool quick_menu_back(QuickMenu* menu)
{
    if (menu->picker == QuickMenuPicker::none)
    {
        return false;   // tabs, not pages: BACK closes the panel
    }
    close_picker(menu);
    return true;
}

// ---------------------------------------------------------------------------
// Apply

void quick_menu_open(QuickMenu* menu, uint32_t slot)
{
    menu->open = true;
    menu->opening = true;
    menu->picker = QuickMenuPicker::none;
    menu->back_to = QuickMenuPicker::none;
    menu->shader_choose_scope = true;
    menu->config_used = false;
    menu->page = QuickMenuPage::list;
    menu->slot = slot >= QUICK_MENU_SLOT_FIRST && slot <= QUICK_MENU_SLOT_LAST ? slot : QUICK_MENU_SLOT_FIRST;
    menu->refresh = true;
}

// A slot's PNG into its thumbnail's pixels (B8G8R8A8), when it changed.
static void load_thumbnail(QuickMenu* menu, uint32_t slot)
{
    const StateSlotInfo* info = &menu->slots[slot];
    UiPicture* thumb = &menu->thumbs[slot];
    if (!info->used || !info->has_thumbnail)
    {
        thumb->modified = 0;
        thumb->shown = false;
        return;
    }
    if (thumb->modified == info->modified)
    {
        return;
    }
    thumb->modified = info->modified;   // kept as this state's even if unreadable: tried and logged once
    ui_picture_load_png(thumb, info->thumbnail_path, THUMBNAIL_CAPACITY, "Quick menu: thumbnail");
}

// The selected slot's thumbnail scaled up by the biggest whole number that
// fits the big picture's size, with nearest: drawn bilinear to that size,
// it's sharp bilinear (sharp pixels, soft only where a pixel falls between
// two screen pixels).
static void build_preview(QuickMenu* menu)
{
    const UiPicture* thumb = &menu->thumbs[menu->slot];
    if (thumb->modified == 0 || thumb->width == 0 || thumb->height == 0 || menu->preview_width <= 0.0f)
    {
        menu->preview.shown = false;
        menu->preview.modified = 0;
        return;
    }
    uint32_t scale = ui_picture_whole_scale(thumb->width, thumb->height, menu->preview_width, menu->preview_height,
                                            PREVIEW_CAPACITY);
    UiPicture* preview = &menu->preview;
    if (menu->preview_slot == menu->slot && preview->modified == thumb->modified && menu->preview_scale == scale)
    {
        return;
    }
    menu->preview_slot = menu->slot;
    menu->preview_scale = scale;
    preview->modified = thumb->modified;
    ui_picture_scale_from(preview, thumb, scale);
}

void quick_menu_apply_page(QuickMenu* menu, const QuickMenuAction* action)
{
    if (action->open_page && action->page != menu->page)
    {
        menu->page = action->page;
        menu->page_changed = true;
        menu->picker = QuickMenuPicker::none;
        menu->back_to = QuickMenuPicker::none;
        menu->pick_latest = action->page == QuickMenuPage::states;
    }
}

void quick_menu_apply(QuickMenu* menu, const QuickMenuAction* action, CoreSession* session)
{
    if (action->closed)
    {
        menu->open = false;
    }
    quick_menu_apply_page(menu, action);
    const CoreConfigWindowAction* config = &action->config;
    menu->config_used = menu->config_used || config->options.set || config->options.reset || config->setting.count > 0 ||
                        config->press != CoreConfigPress::none;
    if (menu->pick_latest && !menu->refresh)
    {
        // SAVE STATES opens on the slot saved last (none saved: the one selected).
        uint32_t latest = QUICK_MENU_SLOTS;
        for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
        {
            const StateSlotInfo* info = &menu->slots[slot];
            if (info->used && (latest == QUICK_MENU_SLOTS || info->modified > menu->slots[latest].modified))
            {
                latest = slot;
            }
        }
        if (latest < QUICK_MENU_SLOTS)
        {
            menu->slot = latest;
        }
        menu->pick_latest = false;
    }
    bool used = action->press == QuickMenuPress::save || action->press == QuickMenuPress::load ||
                action->press == QuickMenuPress::undo_save;
    if (action->slot_picked || used)
    {
        // F2 / F4 follow the picked slot. Only looking at the page changes
        // nothing: they stay on the quick slot until a slot is picked or used.
        session->state_slot = menu->slot;
    }
    if (menu->open)
    {
        // The pictures this frame asks for, uploaded later in the frame.
        for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
        {
            load_thumbnail(menu, slot);
        }
        build_preview(menu);
    }
}

// ---------------------------------------------------------------------------
// Upload

void quick_menu_upload(QuickMenu* menu, AppShell* shell)
{
    bool pending = menu->preview.upload_pending;
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        pending = pending || menu->thumbs[slot].upload_pending;
    }
    if (!pending)
    {
        return;
    }
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        ui_picture_prepare(&menu->thumbs[slot], shell);
    }
    ui_picture_prepare(&menu->preview, shell);
    if (!app_shell_acquire(shell))
    {
        return;   // try on the next frame
    }
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        ui_picture_upload(&menu->thumbs[slot], shell);
    }
    ui_picture_upload(&menu->preview, shell);
}

void quick_menu_destroy(QuickMenu* menu, AppShell* shell)
{
    for (uint32_t slot = 0; slot < QUICK_MENU_SLOTS; slot++)
    {
        ui_picture_destroy(&menu->thumbs[slot], shell);   // waits for the GPU
    }
    ui_picture_destroy(&menu->preview, shell);
}

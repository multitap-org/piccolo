#include "quick_menu_parts.h"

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
#include "panel_levels.h"
#include "panel_strip.h"
#include "piccolo_settings.h"
#include "settings_view.h"
#include "shader_presets.h"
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
constexpr float TEXT_LINE = 10.0f;                       // a line of dim text in the list

// The tabs' strip down the panel's left edge, a glyph each.
constexpr float STRIP_WIDTH = 24.0f;   // retro pixels (touch: PANEL_STRIP_TOUCH, PANEL_TAB_TOUCH)
constexpr float TAB_HEIGHT = 20.0f;

// The tabs' icons, in QuickMenuPage's order.
static constexpr UiIcon GLYPHS[static_cast<uint32_t>(QuickMenuPage::count)] = {
    UiIcon::game,  UiIcon::states,  UiIcon::remote, UiIcon::cheats, UiIcon::achievements,
    UiIcon::input, UiIcon::picture, UiIcon::core,
};

// ---------------------------------------------------------------------------
// State

void quick_menu_refresh(QuickMenu* menu)
{
    menu->refresh = true;
}

void quick_menu_update(QuickMenu* menu, const CoreSession* session)
{
    if ((menu->open || menu->slots_shown) && menu->refresh)
    {
        quick_menu_read_slots(menu, session);
    }
}

void quick_menu_read_slots(QuickMenu* menu, const CoreSession* session)
{
    menu->refresh = false;
    for (uint32_t slot = QUICK_SLOT; slot <= QUICK_MENU_SLOT_LAST; slot++)   // the quick slot too (QUICK SAVE)
    {
        core_session_slot_info(session, slot, &menu->slots[slot]);
    }
}

// The slot saved last, from `first` on (QUICK_MENU_SLOTS: none is used).
uint32_t quick_menu_latest_slot(const QuickMenu* menu, uint32_t first)
{
    uint32_t latest = QUICK_MENU_SLOTS;
    for (uint32_t slot = first; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        const StateSlotInfo* info = &menu->slots[slot];
        if (info->used && (latest == QUICK_MENU_SLOTS || info->modified > menu->slots[latest].modified))
        {
            latest = slot;
        }
    }
    return latest;
}

void quick_menu_slot_when(const StateSlotInfo* info, char* out, size_t out_size)
{
    out[0] = '\0';
    if (!info->used)
    {
        return;
    }
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    SDL_DateTime today = {};
    SDL_TimeToDateTime(now, &today, true);
    SDL_DateTime date = {};
    SDL_TimeToDateTime(info->modified, &date, true);
    if (date.year == today.year && date.month == today.month && date.day == today.day)
    {
        std::snprintf(out, out_size, "%02d:%02d", date.hour, date.minute);
    }
    else
    {
        std::snprintf(out, out_size, "%02d-%02d", date.month, date.day);
    }
}

void quick_menu_state(QuickMenuState* state, const QuickMenu* menu, const Localization* strings, const char* core_name,
                      const char* game_name, bool touch, bool undo_save, bool undo_load)
{
    state->strings = strings;
    state->core_name = core_name;
    state->game_name = game_name;
    state->touch = touch;
    state->undo_save = undo_save;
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
    // The slot saved last, the quick slot too: marked LATEST.
    state->latest = quick_menu_latest_slot(menu, QUICK_SLOT);
    // Each slot's label: its number, and when it was saved.
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        char* label = state->labels[slot];
        char when[QUICK_MENU_WHEN_MAX] = {};
        quick_menu_slot_when(&menu->slots[slot], when, sizeof(when));
        if (when[0] != '\0')
        {
            std::snprintf(label, QUICK_MENU_LABEL_MAX, "%u \xC2\xB7 %s", slot, when);
        }
        else
        {
            std::snprintf(label, QUICK_MENU_LABEL_MAX, "%u", slot);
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
static float quick_picture_aspect(const QuickMenu* menu)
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
static void quick_fit_picture(float width, float room_height, float aspect, float* out_width, float* out_height)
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
void quick_running_text(const QuickMenuState* state, char* out, size_t out_size)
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
// (the narrow column on a phone) they stack.
bool quick_pair_fits(const TouchUi* ui, const char* first, const char* second, float half)
{
    float widest = touch_ui_text_width(ui, first, TouchText::normal);
    float other = touch_ui_text_width(ui, second, TouchText::normal);
    widest = other > widest ? other : widest;
    return widest + 16.0f <= half;   // the label's inset at the left (side_panel's 8) and as much at the right
}

// One item of the list (a whole row, or half of a pair).
bool quick_item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const char* id, float x, float y,
                 float width, const SidePanelItem* entry)
{
    return side_panel_item(ui, &menu->panel, frame, id, x, y, width, SIDE_PANEL_ROW, entry);
}

// A text in as many lines as it needs (never cut). Returns the y under it.
float quick_text(const TouchUi* ui, const char* text, uint32_t color, float x, float width, float y)
{
    float height = touch_ui_text_wrapped(ui, x, y, width, text, color, TouchText::normal);
    return y + (height > TEXT_LINE ? height : TEXT_LINE) + SIDE_PANEL_GAP;
}

// The line between the list's groups. Returns the y under it.
static float draw_line(const TouchUi* ui, float x, float width, float y)
{
    touch_ui_rect(ui, x, y, width, 1.0f, ui->palette.panel_light);
    return y + 1.0f + SIDE_PANEL_GAP;
}

// A setting's row with its value, and its list (below).
static float picture_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker,
                         const char* label, const char* value, const char* help, bool first, float x, float width, float y);
static float draw_enum_list(const TouchUi* ui, QuickMenu* menu, const Localization* strings, SidePanelFrame* frame,
                            SettingLayer scope, const SettingRowState* row, float x, float width, float y,
                            QuickMenuAction* action);

// SETTINGS' STATISTICS, set everywhere (it has no SCOPE), with the QUICK MENU's own help.
static bool statistics_row(const QuickMenuState* state, SettingRowState* row)
{
    if (!settings_view_row(state->config->settings, state->strings, SettingLayer::global, PICCOLO_STATISTICS, row))
    {
        return false;
    }
    row->help = piccolo_text(state->strings, Str::quick_menu_statistics_help);
    row->can_reset = false;   // OFF is in its list
    return true;
}

// What is on the screen, under the widgets, as piccoletto's quick menu
// (Andrés, 2026-12-25 on a phone; everywhere, 2026-12-26). Returns the y under them.
static float draw_screen_rows(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                             float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    float step = SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    y = draw_line(ui, x, width, y);
    SidePanelItem touch;
    touch.label = piccolo_text(strings, state->touch_shown ? Str::quick_menu_hide_touch : Str::quick_menu_show_touch);
    touch.help = piccolo_text(strings, Str::quick_menu_touch_help);
    if (quick_item(ui, menu, frame, "##touch_controls", x, y, width, &touch))
    {
        action->press = QuickMenuPress::touch_controls;
    }
    y += step;
    SidePanelItem edit;
    edit.label = piccolo_text(strings, Str::input_touch_pad_edit);
    edit.help = piccolo_text(strings, Str::quick_menu_edit_layout_help);
    if (quick_item(ui, menu, frame, "##edit_layout", x, y, width, &edit))
    {
        action->press = QuickMenuPress::edit_layout;
    }
    y += step;
    SidePanelItem rotate;
    rotate.label = piccolo_text(strings, Str::quick_menu_rotate);
    rotate.help = piccolo_text(strings, Str::quick_menu_rotate_help);
    rotate.enabled = state->rotates;
    if (quick_item(ui, menu, frame, "##rotate", x, y, width, &rotate))
    {
        action->press = QuickMenuPress::rotate;
    }
    y += step;
    SettingRowState statistics = {};
    if (statistics_row(state, &statistics))
    {
        y = picture_row(ui, menu, frame, QuickMenuPicker::statistics, statistics.label,
                            settings_view_enum_label(strings, &statistics.descriptor->values[statistics.enum_index]), statistics.help,
                            false, x, width, y);
    }
    return y;
}

// The main list. Returns the y under it.
static float draw_list(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame,
                         float x, float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    float half = std::floor((width - SIDE_PANEL_GAP) * 0.5f);
    float step = SIDE_PANEL_ROW + SIDE_PANEL_GAP;

    SettingRowState statistics = {};
    if (menu->picker == QuickMenuPicker::statistics && statistics_row(state, &statistics))
    {
        return draw_enum_list(ui, menu, strings, frame, SettingLayer::global, &statistics, x, width, y, action);
    }

    char running[600] = {};
    quick_running_text(state, running, sizeof(running));
    y = quick_text(ui, running, ui->palette.text_disabled, x, width, y);

    SidePanelItem resume;
    resume.label = piccolo_text(strings, Str::quick_menu_resume);
    resume.help = piccolo_text(strings, Str::quick_menu_resume_help);
    resume.style = TouchButton::primary;
    resume.first_tap_acts = QUICK_MENU_TOUCH_RESUME_FIRST_TAP;
    resume.focus_now = menu->back_to == QuickMenuPicker::none;   // (STATISTICS' list closed: its row)
    if (quick_item(ui, menu, frame, "##resume", x, y, width, &resume))
    {
        action->press = QuickMenuPress::resume;
    }
    y += step;

    if (QUICK_MENU_QUICK_SLOTS_ON_LIST)
    {
        SidePanelItem quick_save;
        quick_save.label = piccolo_text(strings, Str::quick_menu_quick_save);
        quick_save.help = piccolo_text(strings, Str::quick_menu_quick_save_help);
        bool side_by_side = quick_pair_fits(ui, quick_save.label, piccolo_text(strings, Str::quick_menu_quick_load), half);
        float pair_width = side_by_side ? half : width;
        if (quick_item(ui, menu, frame, "##quick_save", x, y, pair_width, &quick_save))
        {
            action->press = QuickMenuPress::quick_save;
        }
        if (!side_by_side)
        {
            y += step;
        }
        SidePanelItem quick_load;
        quick_load.label = piccolo_text(strings, Str::quick_menu_quick_load);
        quick_load.enabled = quick_menu_press_enabled(menu, state, QuickMenuPress::quick_load, menu->slot);
        quick_load.help = piccolo_text(strings, quick_load.enabled                  ? Str::quick_menu_quick_load_help
                                             : menu->slots[QUICK_SLOT].unreadable ? Str::quick_menu_load_unreadable
                                                                                  : Str::quick_menu_quick_load_empty);
        if (quick_item(ui, menu, frame, "##quick_load", x + width - pair_width, y, pair_width, &quick_load))
        {
            action->press = QuickMenuPress::quick_load;
        }
        y += step;
    }

    SidePanelItem shot;
    shot.label = piccolo_text(strings, Str::quick_menu_screenshot);
    shot.help = piccolo_text(strings, Str::quick_menu_screenshot_help);
    if (quick_item(ui, menu, frame, "##screenshot", x, y, width, &shot))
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
    // Every GAME button has its label at the left, pairs too (Andrés, 2026-12-04).
    bool resets_side_by_side = quick_pair_fits(ui, soft.label, hard.label, half);
    float resets_width = resets_side_by_side ? half : width;
    if (quick_item(ui, menu, frame, "##soft_reset", x, y, resets_width, &soft))
    {
        action->press = QuickMenuPress::soft_reset;
    }
    if (!resets_side_by_side)
    {
        y += step;
    }
    if (quick_item(ui, menu, frame, "##hard_reset", x + width - resets_width, y, resets_width, &hard))
    {
        action->press = QuickMenuPress::hard_reset;
    }
    y += step;

    SidePanelItem close;
    close.label = piccolo_text(strings, Str::quick_menu_close_game);
    close.help = piccolo_text(strings, Str::quick_menu_close_game_help);
    if (quick_item(ui, menu, frame, "##close_game", x, y, width, &close))
    {
        action->press = QuickMenuPress::close_game;
    }
    y += step;

    // The in-game widgets, under a line: each opens over QUICK MENU, as its hotkey.
    y = draw_line(ui, x, width, y);
    SidePanelItem save_file;
    save_file.label = piccolo_text(strings, Str::save_file_title);
    save_file.help = piccolo_text(strings, Str::quick_menu_save_file_help);
    if (quick_item(ui, menu, frame, "##save_file", x, y, width, &save_file))
    {
        action->press = QuickMenuPress::save_file;
    }
    y += step;
    if (state->ports)
    {
        SidePanelItem ports;
        ports.label = piccolo_text(strings, Str::ports_title);
        ports.help = piccolo_text(strings, Str::quick_menu_port_manager_help);
        if (quick_item(ui, menu, frame, "##port_manager", x, y, width, &ports))
        {
            action->press = QuickMenuPress::port_manager;
        }
        y += step;
    }
    // On a phone's panel it is always there, greyed while the game has one
    // screen, as on the menu bar (Andrés, 2026-12-20: the GAME tab has the
    // three widgets TOOLS doesn't).
    if (state->views || state->foot)
    {
        SidePanelItem screens;
        screens.label = piccolo_text(strings, Str::screen_manager_title);
        screens.enabled = state->views;
        screens.help = piccolo_text(strings, state->views ? Str::quick_menu_screen_manager_help
                                                          : Str::quick_menu_screen_manager_one);
        if (quick_item(ui, menu, frame, "##screen_manager", x, y, width, &screens))
        {
            action->press = QuickMenuPress::screen_manager;
        }
        y += step;
    }
    SidePanelItem dvr;
    dvr.label = piccolo_text(strings, Str::quick_menu_dvr);
    dvr.help = piccolo_text(strings, Str::quick_menu_dvr_help);
    if (quick_item(ui, menu, frame, "##dvr", x, y, width, &dvr))
    {
        action->press = QuickMenuPress::dvr;
    }
    y += step;
    if (!state->foot)   // (a phone's is a tab at the strip's foot)
    {
        SidePanelItem main_menu;
        main_menu.label = piccolo_text(strings, Str::map_role_menu);
        main_menu.help = piccolo_text(strings, Str::quick_menu_main_menu_help);
        if (quick_item(ui, menu, frame, "##main_menu", x, y, width, &main_menu))
        {
            action->press = QuickMenuPress::main_menu;
        }
        y += step;
    }
    return draw_screen_rows(ui, menu, state, frame, x, width, y, action);
}

QuickTabInfo quick_tab_info(QuickMenuPage page)
{
    switch (page)
    {
    case QuickMenuPage::list:
        return {Str::quick_menu_tab_game, Str::quick_menu_tab_game_help, true, true};
    case QuickMenuPage::states:
        return {Str::quick_menu_tab_states, Str::quick_menu_states_help, true, true};
    case QuickMenuPage::remote:
        return {Str::quick_menu_remote, Str::quick_menu_remote_help, true, true};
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

// A sublist's name, the panel's title.
static Str sub_title(QuickMenuSub sub)
{
    switch (sub)
    {
    case QuickMenuSub::settings:
        return Str::quick_menu_picture_settings;
    case QuickMenuSub::shaders:
        return Str::quick_menu_shaders;
    case QuickMenuSub::pairing:
    case QuickMenuSub::paired:
        return Str::quick_menu_pairing;
    case QuickMenuSub::code:
        return Str::pair_mode_code;
    case QuickMenuSub::discover:
        return Str::pair_mode_device;
    case QuickMenuSub::typing:
        return Str::pair_enter_code;
    case QuickMenuSub::unsigned_build:
        return Str::unsigned_build;
    case QuickMenuSub::device:   // (its own name: QuickMenu::title)
    case QuickMenuSub::none:
    case QuickMenuSub::count:
        break;
    }
    return Str::quick_menu_tab_game;
}

// The strip of tabs down the panel's left edge, from `top`: a glyph each,
// the open one lit with a bar at its left. A tab opens on the first tap (a
// tab does nothing to the game); a greyed one says IN DEVELOPMENT.
static void draw_strip(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame,
                       float top, float strip_width, QuickMenuAction* action)
{
    float tab_height = state->touch ? PANEL_TAB_TOUCH : TAB_HEIGHT;
    uint32_t shown = 0;
    for (uint32_t i = 0; i < static_cast<uint32_t>(QuickMenuPage::count); i++)
    {
        shown += quick_tab_info(static_cast<QuickMenuPage>(i)).shown ? 1u : 0u;
    }
    PanelStripPlan plan;
    plan.width = strip_width;
    plan.tab_height = tab_height;
    if (state->foot)
    {
        plan = panel_strip_plan(&menu->strip_group, frame, PanelLevel::none, top, shown, strip_width, tab_height);
    }
    else
    {
        frame->strip_foot = 0.0f;
    }
    float y = side_panel_strip_begin(ui, &menu->panel, frame, top, strip_width) + SIDE_PANEL_GAP;
    if (plan.foot_group)
    {
        y = panel_strip_draw_foot_up(ui, &menu->panel, frame, state->strings, &plan, y, &action->foot);
    }
    for (uint32_t i = 0; i < static_cast<uint32_t>(QuickMenuPage::count) && !plan.foot_group; i++)
    {
        QuickMenuPage page = static_cast<QuickMenuPage>(i);
        QuickTabInfo info = quick_tab_info(page);
        if (!info.shown)
        {
            continue;
        }
        bool open = page == menu->page;
        char id[16];
        std::snprintf(id, sizeof(id), "##tab%u", i);
        SidePanelItem tab;
        tab.name = piccolo_text(state->strings, info.name);
        tab.help = piccolo_text(state->strings, info.help);
        tab.enabled = info.enabled;
        tab.open_tab = open;
        if (side_panel_glyph_tab(ui, &menu->panel, frame, id, frame->x + 1.0f, y, strip_width - 1.0f, tab_height, GLYPHS[i],
                                 &tab))
        {
            action->open_page = true;
            action->page = page;
        }
        y += tab_height + RETRO_UI_STRIP_TAB_GAP;
    }
    side_panel_strip_end(ui, &menu->panel, frame, strip_width, y);
    if (state->foot)
    {
        // The one panel's other levels (panel_levels.h); none is lit: this is the QUICK MENU.
        panel_strip_draw_foot(ui, &menu->panel, frame, state->strings, &plan, &menu->strip_group, &action->foot);
    }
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
char* quick_frame_text(QuickMenu* menu)
{
    char* text = menu->texts[menu->text_count % QUICK_MENU_TEXTS];
    menu->text_count++;
    text[0] = '\0';
    return text;
}

// A row with its value: pressed, its list comes. Returns the y under it.
float quick_choice_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker, uint32_t index,
                           const char* label, const char* value, const char* help, const bool* layers, bool first,
                           bool one_line, float x, float width, float y)
{
    float height = one_line ? SIDE_PANEL_ROW : SIDE_PANEL_VALUE_ROW;
    char id[32];
    std::snprintf(id, sizeof(id), "##choice%d_%u", static_cast<int>(picker), index);
    SidePanelItem entry;
    entry.label = label;
    entry.value = value;
    entry.value_beside = one_line;
    entry.layers = layers;
    entry.help = help;
    entry.focus_now = menu->back_to != QuickMenuPicker::none ? menu->back_to == picker && menu->back_to_index == index
                                                             : first && menu->sub_from == QuickMenuSub::none;
    if (side_panel_item(ui, &menu->panel, frame, id, x, y, width, height, &entry))
    {
        quick_menu_open_picker(menu, picker, index);
    }
    return y + height + SIDE_PANEL_GAP;
}

static float choice_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker, uint32_t index,
                        const char* label, const char* value, const char* help, bool first, float x, float width, float y)
{
    return quick_choice_row(ui, menu, frame, picker, index, label, value, help, nullptr, first, false, x, width, y);
}

// One value of the list up. True when it was chosen.
bool quick_choice_item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, uint32_t index, const char* label,
                        const char* help, bool current, float x, float width, float* y)
{
    char id[32];
    std::snprintf(id, sizeof(id), "##value%u", index);
    SidePanelItem entry;
    entry.label = label;
    entry.help = help;
    entry.chosen = current;
    entry.focus_now = current;
    bool chosen = quick_item(ui, menu, frame, id, x, *y, width, &entry);
    *y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    return chosen;
}

// The list's title: the row it belongs to.
float quick_picker_title(const TouchUi* ui, const char* title, float x, float width, float y)
{
    return quick_text(ui, title, ui->palette.text_disabled, x, width, y);
}

// A wrapped dim line.
static float note(const TouchUi* ui, const char* text, float x, float width, float y)
{
    return quick_text(ui, text, ui->palette.text_disabled, x, width, y);
}

// RESET, the list's last item: the value below applies again (reset), a press
// (Andrés, 2026-12-17: RESET ALL is the one held).
static SettingRowEdit reset_item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const Localization* strings,
                                 float x, float width, float* y)
{
    SidePanelItem entry;
    entry.label = piccolo_text(strings, Str::reset);
    entry.help = piccolo_text(strings, Str::reset_help_override);
    entry.style = TouchButton::ghost;
    bool pressed = quick_item(ui, menu, frame, "##value_reset", x, *y, width, &entry);
    *y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    return pressed ? SettingRowEdit::reset : SettingRowEdit::none;
}

// A list's RESET: its item, or RESET (the UI action). Only while the scope has a value.
static SettingRowEdit list_reset(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const Localization* strings,
                                 bool can_reset, float x, float width, float* y)
{
    if (!can_reset)
    {
        return SettingRowEdit::none;
    }
    SettingRowEdit edit = reset_item(ui, menu, frame, strings, x, width, y);
    return edit == SettingRowEdit::none && menu->reset_row ? SettingRowEdit::reset : edit;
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
        y = quick_picker_title(ui, piccolo_text(strings, Str::core_options_save_to), x, width, y);
        const CoreOptionLayer layers[3] = {CoreOptionLayer::core, CoreOptionLayer::directory, CoreOptionLayer::game};
        const bool exists[3] = {true, state->has_folder, state->has_game};
        for (uint32_t i = 0; i < 3; i++)
        {
            if (!exists[i])
            {
                continue;
            }
            const char* name = core_options_ui_layer_name(state, layers[i], quick_frame_text(menu), QUICK_MENU_TEXT_MAX);
            if (quick_choice_item(ui, menu, frame, i, name, piccolo_text(strings, Str::core_options_save_to_help),
                            options_ui->layer == layers[i], x, width, &y))
            {
                options_ui->layer = layers[i];
                quick_menu_close_picker(menu);
            }
        }
        return y;
    }
    if (menu->picker == QuickMenuPicker::section)
    {
        y = quick_picker_title(ui, piccolo_text(strings, Str::core_options_section), x, width, y);
        bool has_general = core_options_ui_fix_section(options_ui, options);
        if (has_general && quick_choice_item(ui, menu, frame, 0, piccolo_text(strings, Str::core_options_general), nullptr,
                                       options_ui->section.empty(), x, width, &y))
        {
            options_ui->section.clear();
            quick_menu_close_picker(menu);
        }
        for (uint32_t c = 0; c < static_cast<uint32_t>(options->categories.size()); c++)
        {
            const LibretroOptionCategory* category = &options->categories[c];
            if (quick_choice_item(ui, menu, frame, c + 1, category->label.c_str(),
                                  category->info.empty() ? nullptr : category->info.c_str(),
                                  options_ui->section == category->key, x, width, &y))
            {
                options_ui->section = category->key;
                quick_menu_close_picker(menu);
            }
        }
        return y;
    }
    if (menu->picker_index >= options->options.size())
    {
        quick_menu_close_picker(menu);   // the core declared other options
        return y;
    }
    const LibretroOption* option = &options->options[menu->picker_index];
    y = quick_picker_title(ui, core_options_ui_option_label(option, !options_ui->section.empty()), x, width, y);
    uint32_t current = core_options_ui_current(options_ui, state, option);
    for (uint32_t v = 0; v < static_cast<uint32_t>(option->values.size()); v++)
    {
        if (quick_choice_item(ui, menu, frame, v, core_options_ui_value_label(option, v),
                              option->info.empty() ? nullptr : option->info.c_str(), v == current, x, width, &y))
        {
            action->config.options.set = true;
            action->config.options.key = option->key.c_str();
            action->config.options.value = option->values[v].c_str();
            quick_menu_close_picker(menu);
        }
    }
    if (core_options_ui_stored_here(options_ui, state, option) &&
        (reset_item(ui, menu, frame, strings, x, width, &y) != SettingRowEdit::none || menu->reset_row))
    {
        action->config.options.reset = true;
        action->config.options.key = option->key.c_str();
        quick_menu_close_picker(menu);
    }
    return y;
}

// CORE OPTIONS: SAVE TO, SECTION (only when the core has categories), then
// that section's options.
static float draw_options(const TouchUi* ui, QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* quick,
                          SidePanelFrame* frame, float x, float width, float y, QuickMenuAction* action)
{
    const CoreOptionsUiState* state = quick->config != nullptr ? &quick->config->options : nullptr;
    if (state == nullptr || options_ui == nullptr || state->options == nullptr || state->options->options.empty())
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
                   core_options_ui_layer_name(state, options_ui->layer, quick_frame_text(menu), QUICK_MENU_TEXT_MAX),
                   piccolo_text(strings, Str::core_options_save_to_help), true, x, width, y);
    if (!options->categories.empty())
    {
        const char* section = piccolo_text(strings, Str::core_options_general);
        for (size_t c = 0; c < options->categories.size(); c++)
        {
            section = options_ui->section == options->categories[c].key ? options->categories[c].label.c_str() : section;
        }
        y = choice_row(ui, menu, frame, QuickMenuPicker::section, 0, piccolo_text(strings, Str::core_options_section), section,
                       piccolo_text(strings, Str::quick_menu_section_help), false, x, width, y);
    }
    touch_ui_rect(ui, x, y, width, 1.0f, ui->palette.panel_light);
    y += 1.0f + SIDE_PANEL_GAP;
    bool categorized = !options_ui->section.empty();
    for (uint32_t i = 0; i < static_cast<uint32_t>(options->options.size()); i++)
    {
        const LibretroOption* option = &options->options[i];
        if (!option->visible || !core_options_ui_in_section(options, option, options_ui->section.c_str()))
        {
            continue;
        }
        bool layers[3] = {};
        core_options_ui_layers_set(state, option->key.c_str(), layers);
        y = quick_choice_row(ui, menu, frame, QuickMenuPicker::option, i, core_options_ui_option_label(option, categorized),
                             core_options_ui_value_label(option, core_options_ui_current(options_ui, state, option)),
                             option->info.c_str(), layers, false, false, x, width, y);
        // RESET on the row: it leaves SAVE TO's layer (a core option has that one; CORE
        // SETTINGS' own RESET ALL asks first, in OPTIONS MANAGER).
        if (menu->reset_row && frame->item_focused && core_options_ui_stored_here(options_ui, state, option))
        {
            action->config.options.reset = true;
            action->config.options.key = option->key.c_str();
        }
    }
    return y;
}

// CONTROLS: each port's core device, a choice where the core offers more
// than one, else greyed (nothing to choose, but what's plugged in shows);
// then PORT MANAGER, as GAME's (Andrés, 2026-12-16).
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
        char* title = quick_frame_text(menu);
        std::snprintf(title, QUICK_MENU_TEXT_MAX, "%s %u", piccolo_text(strings, Str::quick_menu_device), port + 1);
        y = quick_picker_title(ui, title, x, width, y);
        const LibretroPortControllers* types = &host->input_info.ports[port];
        for (uint32_t t = 0; t < types->count; t++)
        {
            if (quick_choice_item(ui, menu, frame, t, types->types[t].description,
                            piccolo_text(strings, Str::quick_menu_device_help), types->types[t].id == host->port_devices[port],
                            x, width, &y))
            {
                action->config.press = CoreConfigPress::port_device;
                action->config.port = port;
                action->config.device = types->types[t].id;
                quick_menu_close_picker(menu);
            }
        }
        return y;
    }
    bool first = true;
    for (uint32_t p = 0; p < ports; p++)
    {
        char* label = quick_frame_text(menu);
        std::snprintf(label, QUICK_MENU_TEXT_MAX, "%s %u", piccolo_text(strings, Str::quick_menu_device), p + 1);
        const char* current = libretro_input_port_name(&host->input_info, p, host->port_devices[p]);
        if (host->input_info.ports[p].count >= 2)
        {
            y = choice_row(ui, menu, frame, QuickMenuPicker::device, p, label, current,
                           piccolo_text(strings, Str::quick_menu_device_help), first, x, width, y);
        }
        else
        {
            char id[24];
            std::snprintf(id, sizeof(id), "##device%u", p);
            SidePanelItem entry;   // as a choice row, greyed: it takes the focus, its help says why
            entry.label = label;
            entry.value = current;
            entry.help = piccolo_text(strings, Str::quick_menu_device_only);
            entry.enabled = false;
            entry.focus_now = first && menu->back_to == QuickMenuPicker::none && menu->sub_from == QuickMenuSub::none;
            side_panel_item(ui, &menu->panel, frame, id, x, y, width, SIDE_PANEL_VALUE_ROW, &entry);
            y += SIDE_PANEL_VALUE_ROW + SIDE_PANEL_GAP;
        }
        first = false;
    }
    if (first)
    {
        y = note(ui, piccolo_text(strings, Str::quick_menu_controls_none), x, width, y);
    }
    if (quick->ports)
    {
        // Under a line, as GAME's widgets.
        touch_ui_rect(ui, x, y, width, 1.0f, ui->palette.panel_light);
        y += 1.0f + SIDE_PANEL_GAP;
        SidePanelItem manager;
        manager.label = piccolo_text(strings, Str::ports_title);
        manager.help = piccolo_text(strings, Str::quick_menu_port_manager_help);
        manager.focus_now = first;
        if (quick_item(ui, menu, frame, "##controls_port_manager", x, y, width, &manager))
        {
            action->press = QuickMenuPress::port_manager;
        }
        y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    }
    return y;
}

void quick_set_preset(SettingLayer scope, SettingRowEdit what, const char* path, QuickMenuAction* action)
{
    static SettingRowAction change;   // (its text is big for the stack)
    change = SettingRowAction{};
    change.edit = what;
    std::snprintf(change.text, sizeof(change.text), "%s", path);
    settings_ui_edit_add(&action->config.setting, scope, PICCOLO_VIDEO_SHADER_PRESET, &change);
}

// Upright: a choice's value under its name. Else on one line, so the whole tab fits.
// RESET (the UI action) on the row just drawn (Andrés, 2026-12-04): tapped,
// the focused row off the SCOPE; held, RESET ALL: every row of the tab off the
// SCOPE, as its RESET ALL item held (Andrés, 2026-12-17).
static SettingRowEdit row_reset(const QuickMenu* menu, const SidePanelFrame* frame)
{
    return menu->reset_held || (menu->reset_row && frame->item_focused) ? SettingRowEdit::reset : SettingRowEdit::none;
}

// A setting of PICTURE's back to the layer below, at its scope.
void quick_reset_setting(SettingLayer scope, SettingRowEdit what, const char* key, QuickMenuAction* action)
{
    static SettingRowAction change;
    change = SettingRowAction{};
    change.edit = what;
    settings_ui_edit_add(&action->config.setting, scope, key, &change);
}

static float picture_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuPicker picker,
                         const char* label, const char* value, const char* help, bool first, float x, float width, float y)
{
    bool upright = touch_ui_height(ui) > touch_ui_width(ui);
    return quick_choice_row(ui, menu, frame, picker, 0, label, value, help, nullptr, first, !upright, x, width, y);
}

// GEOMETRY SETTINGS or COLOR SETTINGS: a selector, ENABLED or DISABLED at PICTURE's scope (Andrés, 2026-12-04).
const char* quick_switch_value(const Localization* strings, bool enabled)
{
    return piccolo_text(strings, enabled ? Str::quick_menu_enabled : Str::quick_menu_disabled);
}

static float picture_switch(const TouchUi* ui, QuickMenu* menu, const CoreConfigWindowState* config, const Localization* strings,
                            SidePanelFrame* frame, QuickMenuPicker picker, const char* key, Str title, Str help, float x,
                            float width, float y, QuickMenuAction* action)
{
    SettingLayer scope = *config->scope;
    SettingRowState row = {};
    if (!settings_view_row(config->settings, strings, scope, key, &row))
    {
        return y;
    }
    y = picture_row(ui, menu, frame, picker, piccolo_text(strings, title), quick_switch_value(strings, row.checked),
                    piccolo_text(strings, help), false, x, width, y);
    SettingRowEdit reset = row_reset(menu, frame);
    if (reset != SettingRowEdit::none && row.can_reset)
    {
        quick_reset_setting(scope, reset, key, action);
    }
    return y;
}

// ...its list: ENABLED, DISABLED, RESET.
static float draw_switch_list(const TouchUi* ui, QuickMenu* menu, const CoreConfigWindowState* config, const Localization* strings,
                              SidePanelFrame* frame, const char* key, Str title, Str help, float x, float width, float y,
                              QuickMenuAction* action)
{
    static SettingRowAction change;
    SettingLayer scope = *config->scope;
    SettingRowState row = {};
    if (!settings_view_row(config->settings, strings, scope, key, &row))
    {
        return y;
    }
    y = quick_picker_title(ui, piccolo_text(strings, title), x, width, y);
    for (uint32_t i = 0; i < 2; i++)
    {
        bool enabled = i == 0;
        if (quick_choice_item(ui, menu, frame, i, quick_switch_value(strings, enabled), piccolo_text(strings, help),
                              enabled == row.checked, x, width, &y))
        {
            change = SettingRowAction{};
            change.edit = SettingRowEdit::set_bool;
            change.boolean = enabled;
            settings_ui_edit_add(&action->config.setting, scope, key, &change);
            quick_menu_close_picker(menu);
        }
    }
    SettingRowEdit reset = list_reset(ui, menu, frame, strings, row.can_reset, x, width, &y);
    if (reset != SettingRowEdit::none)
    {
        quick_reset_setting(scope, reset, key, action);
        quick_menu_close_picker(menu);
    }
    return y;
}

// SCALING or FILTER, its row and its list.
static float draw_enum_list(const TouchUi* ui, QuickMenu* menu, const Localization* strings, SidePanelFrame* frame,
                            SettingLayer scope, const SettingRowState* row, float x, float width, float y,
                            QuickMenuAction* action)
{
    static SettingRowAction change;
    y = quick_picker_title(ui, row->label, x, width, y);
    for (uint32_t i = 0; i < row->descriptor->value_count; i++)
    {
        if (quick_choice_item(ui, menu, frame, i, settings_view_enum_label(strings, &row->descriptor->values[i]), row->help, i == row->enum_index, x,
                        width, &y))
        {
            change = SettingRowAction{};
            change.edit = SettingRowEdit::set_enum;
            change.enum_index = i;
            settings_ui_edit_add(&action->config.setting, scope, row->key, &change);
            quick_menu_close_picker(menu);
        }
    }
    SettingRowEdit reset = list_reset(ui, menu, frame, strings, row->can_reset, x, width, &y);
    if (reset != SettingRowEdit::none)
    {
        quick_reset_setting(scope, reset, row->key, action);
        quick_menu_close_picker(menu);
    }
    return y;
}

static float draw_scope_list(const TouchUi* ui, QuickMenu* menu, const CoreConfigWindowState* config, const Localization* strings,
                             SidePanelFrame* frame, float x, float width, float y)
{
    y = quick_picker_title(ui, piccolo_text(strings, Str::scope), x, width, y);
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        SettingLayer layer = SETTINGS_SCOPE_LAYERS[i];
        if (!settings_view_scope_exists_now(config->settings, layer) || !settings_view_scope_offered(layer, true))
        {
            continue;
        }
        if (quick_choice_item(ui, menu, frame, i, settings_view_scope_name(strings, layer), piccolo_text(strings, Str::scope_help),
                        layer == *config->scope, x, width, &y))
        {
            *config->scope = layer;   // the app's one SCOPE
            quick_menu_close_picker(menu);
        }
    }
    return y;
}

// PRESET's help: with RESET's button, which takes the shader off, named as the pad that drives names it.
const char* quick_preset_help(QuickMenu* menu, const Localization* strings)
{
    if (menu->reset_button[0] == '\0')
    {
        return piccolo_text(strings, Str::quick_menu_shader_preset_help);
    }
    char* help = quick_frame_text(menu);
    std::snprintf(help, QUICK_MENU_TEXT_MAX, piccolo_text(strings, Str::quick_menu_shader_preset_help_reset), menu->reset_button);
    return help;
}

// PRESET's list: NONE, the presets, RESET (the wider scope's applies again).
static float draw_preset_list(const TouchUi* ui, QuickMenu* menu, const Localization* strings, SidePanelFrame* frame,
                              SettingLayer scope, const SettingRowState* preset, float x, float width, float y,
                              QuickMenuAction* action)
{
    std::string current = preset->value;
    const char* help = quick_preset_help(menu, strings);
    y = quick_picker_title(ui, piccolo_text(strings, Str::quick_menu_shader_preset), x, width, y);
    bool listed = current.empty();
    for (size_t i = 0; i < menu->presets.size(); i++)
    {
        listed = listed || menu->presets[i].path == current;
    }
    if (quick_choice_item(ui, menu, frame, 0, piccolo_text(strings, Str::shader_preset_none), help, current.empty(), x, width, &y))
    {
        quick_set_preset(scope, SettingRowEdit::set_empty, "", action);
        quick_menu_close_picker(menu);
    }
    if (!listed)
    {
        // One from another folder (the desktop's CHOOSE).
        char* label = quick_frame_text(menu);
        std::snprintf(label, QUICK_MENU_TEXT_MAX, "%s", quick_menu_preset_label(current.c_str()).c_str());
        if (quick_choice_item(ui, menu, frame, 1, label, nullptr, true, x, width, &y))
        {
            quick_menu_close_picker(menu);
        }
    }
    for (size_t i = 0; i < menu->presets.size(); i++)
    {
        if (quick_choice_item(ui, menu, frame, static_cast<uint32_t>(i) + 2, menu->presets[i].label.c_str(), help,
                        menu->presets[i].path == current, x, width, &y))
        {
            quick_set_preset(scope, SettingRowEdit::set_text, menu->presets[i].path.c_str(), action);
            quick_menu_close_picker(menu);
        }
    }
    SettingRowEdit reset = preset->can_reset ? reset_item(ui, menu, frame, strings, x, width, &y) : SettingRowEdit::none;
    if (reset != SettingRowEdit::none)
    {
        quick_set_preset(scope, reset, "", action);
        quick_menu_close_picker(menu);
    }
    else if (menu->reset_row)
    {
        quick_set_preset(scope, SettingRowEdit::set_empty, "", action);   // RESET: NONE, as on its row
        quick_menu_close_picker(menu);
    }
    return y;
}

bool quick_sub_row(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuSub sub, uint32_t index,
                   SidePanelItem* entry, bool first, float x, float width, float* y)
{
    char id[32];
    std::snprintf(id, sizeof(id), "##sub%u_%u", static_cast<uint32_t>(sub), index);
    entry->opens = true;
    entry->focus_now = menu->back_to == QuickMenuPicker::none &&
                       (menu->sub_from == QuickMenuSub::none ? first : menu->sub_from == sub && menu->sub_from_index == index);
    bool pressed = quick_item(ui, menu, frame, id, x, *y, width, entry);
    if (pressed)
    {
        quick_menu_open_sub(menu, sub);
        menu->sub_index = index;
    }
    *y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    return pressed;
}

// PICTURE's.
static float picture_sub(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, QuickMenuSub sub, Str label, Str help,
                         const Localization* strings, float x, float width, float y)
{
    SidePanelItem entry;
    entry.label = piccolo_text(strings, label);
    entry.help = piccolo_text(strings, help);
    quick_sub_row(ui, menu, frame, sub, 0, &entry, false, x, width, &y);
    return y;
}

// SETTINGS: FILTER, SCALING, and ADVANCED, which opens PICTURE SETTINGS (Andrés, 2026-12-04).
static float draw_settings(const TouchUi* ui, QuickMenu* menu, const CoreConfigWindowState* config, const Localization* strings,
                           SidePanelFrame* frame, float x, float width, float y, QuickMenuAction* action)
{
    SettingLayer scope = *config->scope;
    SettingRowState scaling = {};
    SettingRowState filter = {};
    if (!settings_view_row(config->settings, strings, scope, PICCOLO_VIDEO_SCALING, &scaling) ||
        !settings_view_row(config->settings, strings, scope, PICCOLO_VIDEO_FILTER, &filter))
    {
        return y;
    }
    filter.help = piccolo_text(strings, Str::quick_menu_filter_help);
    if (menu->picker == QuickMenuPicker::scaling)
    {
        return draw_enum_list(ui, menu, strings, frame, scope, &scaling, x, width, y, action);
    }
    if (menu->picker == QuickMenuPicker::filter)
    {
        return draw_enum_list(ui, menu, strings, frame, scope, &filter, x, width, y, action);
    }
    y = picture_row(ui, menu, frame, QuickMenuPicker::filter, filter.label,
                    settings_view_enum_label(strings, &filter.descriptor->values[filter.enum_index]), filter.help, true, x, width, y);
    SettingRowEdit filter_reset = row_reset(menu, frame);
    if (filter_reset != SettingRowEdit::none && filter.can_reset)
    {
        quick_reset_setting(scope, filter_reset, PICCOLO_VIDEO_FILTER, action);
    }
    y = picture_row(ui, menu, frame, QuickMenuPicker::scaling, scaling.label,
                    settings_view_enum_label(strings, &scaling.descriptor->values[scaling.enum_index]), scaling.help, false, x, width, y);
    SettingRowEdit scaling_reset = row_reset(menu, frame);
    if (scaling_reset != SettingRowEdit::none && scaling.can_reset)
    {
        quick_reset_setting(scope, scaling_reset, PICCOLO_VIDEO_SCALING, action);
    }
    SidePanelItem image;
    image.label = piccolo_text(strings, Str::quick_menu_advanced);
    image.name = piccolo_text(strings, Str::image_title);
    image.help = piccolo_text(strings, Str::quick_menu_image_settings_help);
    if (quick_item(ui, menu, frame, "##image_settings", x, y, width, &image))
    {
        action->press = QuickMenuPress::image_settings;
    }
    return y + SIDE_PANEL_ROW + SIDE_PANEL_GAP;
}

// SHADERS: PRESET, PARAMETERS, GEOMETRY SETTINGS, COLOR SETTINGS. RESET on
// PRESET: NONE at the scope, whatever the wider ones have.
static float draw_shaders(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* quick, SidePanelFrame* frame, float x,
                          float width, float y, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    SettingLayer scope = *state->scope;
    SettingRowState preset = {};
    if (!settings_view_row(state->settings, strings, scope, PICCOLO_VIDEO_SHADER_PRESET, &preset))
    {
        return y;
    }
    if (menu->picker == QuickMenuPicker::preset)
    {
        return draw_preset_list(ui, menu, strings, frame, scope, &preset, x, width, y, action);
    }
    if (menu->picker == QuickMenuPicker::geometry)
    {
        return draw_switch_list(ui, menu, state, strings, frame, PICCOLO_VIDEO_GEOMETRY, Str::quick_menu_geometry,
                                Str::quick_menu_geometry_help, x, width, y, action);
    }
    if (menu->picker == QuickMenuPicker::color)
    {
        return draw_switch_list(ui, menu, state, strings, frame, PICCOLO_IMAGE_COLOR, Str::quick_menu_color,
                                Str::quick_menu_color_help, x, width, y, action);
    }
    if (!state->shaders_available)
    {
        y = note(ui, piccolo_text(strings, Str::shader_unavailable), x, width, y);
    }
    bool on = preset.value != nullptr && preset.value[0] != '\0';
    char* name = quick_frame_text(menu);
    std::snprintf(name, QUICK_MENU_TEXT_MAX, "%s",
                  on ? quick_menu_preset_label(preset.value).c_str() : piccolo_text(strings, Str::shader_preset_none));
    y = picture_row(ui, menu, frame, QuickMenuPicker::preset, piccolo_text(strings, Str::quick_menu_shader_preset), name,
                    quick_preset_help(menu, strings), true, x, width, y);
    menu->preset_focused = frame->item_focused;
    // RESET on PRESET: NONE at the scope, whatever the wider ones have (Andrés, 2026-12-04);
    // RESET ALL: off the scope, as every row.
    if (menu->reset_held && preset.can_reset)
    {
        quick_set_preset(scope, SettingRowEdit::reset, "", action);
    }
    else if (row_reset(menu, frame) == SettingRowEdit::reset && on)
    {
        quick_set_preset(scope, SettingRowEdit::set_empty, "", action);
    }
    SidePanelItem params;
    params.label = piccolo_text(strings, Str::quick_menu_params);
    params.enabled = quick->params != nullptr;
    params.help = piccolo_text(strings, params.enabled ? Str::quick_menu_params_help : Str::quick_menu_params_none);
    if (quick_item(ui, menu, frame, "##params", x, y, width, &params))
    {
        action->press = QuickMenuPress::shader_params;
    }
    y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    y = picture_switch(ui, menu, state, strings, frame, QuickMenuPicker::geometry, PICCOLO_VIDEO_GEOMETRY,
                       Str::quick_menu_geometry, Str::quick_menu_geometry_help, x, width, y, action);
    return picture_switch(ui, menu, state, strings, frame, QuickMenuPicker::color, PICCOLO_IMAGE_COLOR,
                          Str::quick_menu_color, Str::quick_menu_color_help, x, width, y, action);
}

// RESET ALL on PICTURE's first page: the rows of SETTINGS and SHADERS too, which aren't drawn there.
static void reset_picture_subs(const CoreConfigWindowState* config, const Localization* strings, QuickMenuAction* action)
{
    static const char* const KEYS[] = {PICCOLO_VIDEO_FILTER, PICCOLO_VIDEO_SCALING, PICCOLO_VIDEO_SHADER_PRESET, PICCOLO_VIDEO_GEOMETRY,
                                       PICCOLO_IMAGE_COLOR};
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
    {
        SettingRowState row = {};
        if (settings_view_row(config->settings, strings, *config->scope, KEYS[i], &row) && row.can_reset)
        {
            quick_reset_setting(*config->scope, SettingRowEdit::reset, KEYS[i], action);
        }
    }
}

// PICTURE: SCOPE, SETTINGS and SHADERS.
static float draw_picture_tab(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* quick, SidePanelFrame* frame, float x,
                              float width, float y, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    if (state == nullptr || state->settings == nullptr)
    {
        return note(ui, piccolo_text(strings, Str::shader_unavailable), x, width, y);
    }
    if (menu->sub == QuickMenuSub::settings)
    {
        return draw_settings(ui, menu, state, strings, frame, x, width, y, action);
    }
    if (menu->sub == QuickMenuSub::shaders)
    {
        return draw_shaders(ui, menu, quick, frame, x, width, y, action);
    }
    if (menu->picker == QuickMenuPicker::scope)
    {
        return draw_scope_list(ui, menu, state, strings, frame, x, width, y);
    }
    SettingRowState gap = {};
    SettingLayer scope = *state->scope;
    bool has_gap = quick->views_apart && settings_view_row(state->settings, strings, scope, PICCOLO_SCREEN_GAP, &gap);
    if (menu->picker == QuickMenuPicker::screen_gap && has_gap)
    {
        return draw_enum_list(ui, menu, strings, frame, scope, &gap, x, width, y, action);
    }
    y = picture_row(ui, menu, frame, QuickMenuPicker::scope, piccolo_text(strings, Str::scope),
                    settings_view_scope_name(strings, scope), piccolo_text(strings, Str::scope_help), true, x, width, y);
    // RESET ALL, held (Andrés, 2026-12-17): every row of the tab off SCOPE, as the pad's RESET held.
    SidePanelItem reset_all;
    reset_all.label = piccolo_text(strings, Str::reset_all);
    reset_all.help = piccolo_text(strings, Str::reset_all_help_override);
    reset_all.style = TouchButton::ghost;
    reset_all.hold_ms = static_cast<uint32_t>(INPUT_LONG_PRESS_MS);
    reset_all.hold_pointer = true;   // a finger or the mouse too
    quick_item(ui, menu, frame, "##reset_all", x, y, width, &reset_all);
    y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    if (side_panel_last_held(frame))
    {
        menu->reset_held = true;   // the rows after it this frame
    }
    if (menu->reset_held)
    {
        reset_picture_subs(state, strings, action);
    }
    // SCREEN LAYOUT (it opens SCREEN MANAGER) and SCREEN GAP: only while the game's views are laid out.
    SettingRowState layout = {};
    if (quick->views && settings_view_row(state->settings, strings, scope, PICCOLO_SCREEN_LAYOUT, &layout))
    {
        SidePanelItem entry;
        entry.label = layout.label;
        entry.name = settings_view_enum_label(strings, &layout.descriptor->values[layout.enum_index]);
        entry.help = layout.help;
        if (quick_item(ui, menu, frame, "##screen_layout", x, y, width, &entry))
        {
            action->press = QuickMenuPress::screen_manager;
        }
        SettingRowEdit layout_reset = row_reset(menu, frame);
        if (layout_reset != SettingRowEdit::none && layout.can_reset)
        {
            quick_reset_setting(scope, layout_reset, PICCOLO_SCREEN_LAYOUT, action);
        }
        y += SIDE_PANEL_ROW + SIDE_PANEL_GAP;
    }
    if (has_gap)
    {
        y = picture_row(ui, menu, frame, QuickMenuPicker::screen_gap, gap.label,
                        settings_view_enum_label(strings, &gap.descriptor->values[gap.enum_index]), gap.help, false, x, width, y);
        SettingRowEdit gap_reset = row_reset(menu, frame);
        if (gap_reset != SettingRowEdit::none && gap.can_reset)
        {
            quick_reset_setting(scope, gap_reset, PICCOLO_SCREEN_GAP, action);
        }
    }
    y = picture_sub(ui, menu, frame, QuickMenuSub::settings, Str::quick_menu_picture_settings, Str::quick_menu_picture_settings_help,
                    strings, x, width, y);
    return picture_sub(ui, menu, frame, QuickMenuSub::shaders, Str::quick_menu_shaders, Str::quick_menu_shaders_help, strings, x, width, y);
}

// The picked slot's picture, `width` across, at most `height` tall: the one
// scaled up by a whole number (sharp bilinear), or its thumbnail for the
// frame before that one is up; its date at the bottom left, LATEST at the top
// right. An empty or unreadable slot says so. Returns its height.
static float draw_picture(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, float x, float y,
                          float width, float height)
{
    const RetroUiPalette* palette = &ui->palette;
    float aspect = quick_picture_aspect(menu);
    float box_width = 0.0f;
    float box_height = 0.0f;
    quick_fit_picture(width, height, aspect, &box_width, &box_height);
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
        touch_ui_rect(ui, x + width - text_width - 2.0f * pad, y, text_width + 2.0f * pad, line + 2.0f * pad, 0xC0000000u);   // (as the date's)
        touch_ui_text(ui, x + width - text_width - pad, y + pad, latest, palette->text, TouchText::normal);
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
        uint32_t color = info->unreadable ? QUICK_MENU_UNREADABLE_TEXT : palette->text_disabled;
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
        char id[24];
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
        entry.hold_ring = false;   // no room by a number: its help says so, the bar under it fills
        entry.face = info->used ? 0u : info->unreadable ? QUICK_MENU_UNREADABLE_FACE : ui->palette.field_face;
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
    // SAVE over a slot that is used: a 1 s hold (Andrés, 2026-12-04); an empty one at once.
    SidePanelItem save;
    save.label = piccolo_text(strings, Str::quick_menu_save);   // over a used slot, with the hold's ring
    save.help = piccolo_text(strings, Str::quick_menu_save_help);
    save.hold_ms = info->used ? static_cast<uint32_t>(INPUT_LONG_PRESS_MS) : 0u;
    save.hold_pointer = info->used;
    bool save_tapped = quick_item(ui, menu, frame, "##save", x, y, half, &save);
    if ((save_tapped && !info->used) || side_panel_last_held(frame))
    {
        action->press = QuickMenuPress::save;
    }
    SidePanelItem load;
    load.label = piccolo_text(strings, Str::quick_menu_load);
    load.enabled = quick_menu_press_enabled(menu, state, QuickMenuPress::load, menu->slot);
    load.help = piccolo_text(strings, info->used         ? Str::quick_menu_load_help
                                      : info->unreadable ? Str::quick_menu_load_unreadable
                                                         : Str::quick_menu_load_empty);
    if (quick_item(ui, menu, frame, "##load", x + width - half, y, half, &load))
    {
        action->press = QuickMenuPress::load;
    }
    y += step;

    // The undos (Andrés, 2026-11-26): the last save, the last state load.
    SidePanelItem undo_save;
    undo_save.label = piccolo_text(strings, Str::quick_menu_undo_save);
    undo_save.enabled = quick_menu_press_enabled(menu, state, QuickMenuPress::undo_save, menu->slot);
    undo_save.help = piccolo_text(strings, undo_save.enabled ? Str::quick_menu_undo_save_help : Str::quick_menu_undo_save_none);
    if (quick_item(ui, menu, frame, "##undo_save", x, y, half, &undo_save))
    {
        action->press = QuickMenuPress::undo_save;
    }
    SidePanelItem undo_load;
    undo_load.label = piccolo_text(strings, Str::quick_menu_undo_load);
    undo_load.enabled = quick_menu_press_enabled(menu, state, QuickMenuPress::undo_load, menu->slot);
    undo_load.help = piccolo_text(strings, undo_load.enabled ? Str::quick_menu_undo_load_help : Str::quick_menu_undo_load_none);
    if (quick_item(ui, menu, frame, "##undo_load", x + width - half, y, half, &undo_load))
    {
        action->press = QuickMenuPress::undo_load;
    }
    y += step;
    return y;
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
        preset.label = quick_menu_preset_label(preset.path.c_str());
        menu->presets.push_back(preset);
    }
}

// The keyboard's keys on SAVE STATES: 1-9 pick a slot, S saves, L loads.
static void quick_handle_keys(QuickMenu* menu, const QuickMenuState* state, uint64_t now_ms, QuickMenuAction* action)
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
    // S: at once on an empty slot, held 1 s over a used one.
    bool used = menu->slots[menu->slot].used;
    if (!used && retro_ui_key_pressed(RetroUiKey::s, false))
    {
        action->press = QuickMenuPress::save;
    }
    if (input_hold_update(&menu->save_key_hold, used && retro_ui_key_down(RetroUiKey::s), now_ms,
                          static_cast<uint64_t>(INPUT_LONG_PRESS_MS)))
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
    *action = QuickMenuAction();   // not "= {}": GCC 13 finds no conversion from the empty list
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
    menu->preset_focused = false;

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
        QuickTabInfo info = quick_tab_info(static_cast<QuickMenuPage>(i));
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
    Str title = menu->sub != QuickMenuSub::none ? sub_title(menu->sub) : quick_tab_info(menu->page).name;
    bool named = menu->sub == QuickMenuSub::device;
    TouchSidebarTap tap = side_panel_header(&ui, &frame, named ? menu->title : piccolo_text(strings, title), quick_menu_has_back(menu));
    if (tap == TouchSidebarTap::back)
    {
        quick_menu_back(menu);
    }
    else if (tap == TouchSidebarTap::close)
    {
        action->closed = true;
    }

    float top = side_panel_top(&ui);
    float strip = state->touch ? PANEL_STRIP_TOUCH : STRIP_WIDTH;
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
        y = quick_menu_draw_remote(&ui, menu, state, &frame, x, width, y, action);
        break;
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
    quick_handle_keys(menu, state, frame.now_ms, action);
    action->slot_picked = menu->slot != slot_before;
}

// ---------------------------------------------------------------------------
// Apply

void quick_menu_open(QuickMenu* menu, uint32_t slot)
{
    menu->open = true;
    menu->page_draws = false;
    menu->opening = true;
    menu->picker = QuickMenuPicker::none;
    menu->back_to = QuickMenuPicker::none;
    menu->sub = QuickMenuSub::none;
    menu->sub_from = QuickMenuSub::none;
    menu->config_used = false;
    // The page it was on when it closed stays (Andrés, 2026-12-17: after a
    // LOAD, SAVE STATES again); the first time, the list.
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

// Only the page change (◀, a page opened).
static void apply_page(QuickMenu* menu, const QuickMenuAction* action)
{
    if (action->open_page && action->page != menu->page)
    {
        menu->page = action->page;
        menu->page_changed = true;
        menu->picker = QuickMenuPicker::none;
        menu->back_to = QuickMenuPicker::none;
        menu->sub = QuickMenuSub::none;
        menu->sub_from = QuickMenuSub::none;
        menu->ask_cap = 0;
        menu->pick_latest = action->page == QuickMenuPage::states;
    }
}

void quick_menu_strip_tabs(PanelStrip* strip)
{
    strip->count = 0;
    for (uint32_t i = 0; i < static_cast<uint32_t>(QuickMenuPage::count) && strip->count < PANEL_STRIP_TABS_MAX; i++)
    {
        QuickTabInfo info = quick_tab_info(static_cast<QuickMenuPage>(i));
        if (!info.shown)
        {
            continue;
        }
        PanelStripTab* tab = &strip->tabs[strip->count];
        tab->glyph = GLYPHS[i];
        tab->enabled = info.enabled;
        tab->page = static_cast<int32_t>(i);
        strip->count++;
    }
}

void quick_menu_show_page(QuickMenu* menu, QuickMenuPage page)
{
    QuickMenuAction action;
    action.open_page = true;
    action.page = page;
    apply_page(menu, &action);
}

void quick_menu_apply(QuickMenu* menu, const QuickMenuAction* action, CoreSession* session)
{
    if (action->closed)
    {
        menu->open = false;
    }
    apply_page(menu, action);
    const CoreConfigWindowAction* config = &action->config;
    menu->config_used = menu->config_used || config->options.set || config->options.reset || config->options.clear >= 0 ||
                        config->setting.count > 0 || !config->setting.resets.empty() || config->press != CoreConfigPress::none;
    if (menu->pick_latest && !menu->refresh)
    {
        // SAVE STATES opens on the slot saved last (none saved: the one selected).
        uint32_t latest = quick_menu_latest_slot(menu, QUICK_MENU_SLOT_FIRST);
        if (latest < QUICK_MENU_SLOTS)
        {
            menu->slot = latest;
        }
        menu->pick_latest = false;
    }
    bool used = action->press == QuickMenuPress::save || action->press == QuickMenuPress::load;
    if (action->slot_picked || used)
    {
        // F2 / F4 follow the picked slot. Only looking at the page changes
        // nothing: they stay on the quick slot until a slot is picked or used.
        session->state_slot = menu->slot;
    }
    if ((menu->open && !menu->page_draws) || menu->slots_shown)   // (the page reads the files itself)
    {
        // The pictures this frame asks for, uploaded later in the frame.
        for (uint32_t slot = QUICK_SLOT; slot <= QUICK_MENU_SLOT_LAST; slot++)   // the quick slot's too (GAME's picture)
        {
            load_thumbnail(menu, slot);
        }
        if (menu->open)
        {
            build_preview(menu);
        }
    }
}

// ---------------------------------------------------------------------------
// Upload

void quick_menu_upload(QuickMenu* menu, AppShell* shell)
{
    bool pending = menu->preview.upload_pending;
    for (uint32_t slot = QUICK_SLOT; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        pending = pending || menu->thumbs[slot].upload_pending;
    }
    if (!pending)
    {
        return;
    }
    for (uint32_t slot = QUICK_SLOT; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        ui_picture_prepare(&menu->thumbs[slot], shell);
    }
    ui_picture_prepare(&menu->preview, shell);
    if (!app_shell_acquire(shell))
    {
        return;   // try on the next frame
    }
    for (uint32_t slot = QUICK_SLOT; slot <= QUICK_MENU_SLOT_LAST; slot++)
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

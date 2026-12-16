// QUICK MENU as the desktop's traditional window (quick_menu.h; Andrés,
// 2026-12-02, "Desktop keeps windows"; its form 2026-12-15, the "QUICK MENU
// parts" mockup's 60 and 61): the panel's tabs as a list of sections at the
// left, the open one's contents at the right, the help as tooltips.
//
//   +- QUICK MENU ------------------------------------------ X +
//   | SUPER METROID - SNES9X                                    |
//   | +- - - - - - - -+  [RESUME                             ]  |
//   | |GAME           |  [QUICK SAVE      ][QUICK LOAD       ]  |
//   | |SAVE STATES    |  [SCREENSHOT                         ]  |
//   | |REMOTE PLAY    |  ...                                    |
//   | |CONTROLS       |                                         |
//   | |PICTURE        |                                         |
//   | |CORE OPTIONS   |                                         |
//   | +- - - - - - - -+                                         |
//   +-----------------------------------------------------------+
//
// The panel, the most developed, dictates what each section holds (Andrés,
// 2026-12-15): the same items, names and options; the window only changes the
// form. It fills the same QuickMenuAction as the panel and keeps its state in
// the same QuickMenu; what an item does is quick_menu_parts.h's, app_ui.cpp's
// and quick_menu_apply's. The window has the room, so no sublists or lists of
// values: PICTURE shows SETTINGS and SHADERS as parts, a row's values are a
// combo. REMOTE PLAY has PAIRING and INVITE as tabs: INVITE's rows are TOOLS >
// REMOTE PLAY's (guest_window_draw_invite); PAIRING lists the paired devices,
// and its processes (GENERATE PAIRING CODE, PAIR A DEVICE) open TOOLS > PAIR
// over this one.
//
// The UI actions: ACCEPT and the arrows are the toolkit's (the d-pad's left
// reaches the list), CANCEL closes it (Escape at once), PAGE LEFT / RIGHT
// change sections, RESET on a row resets it (PRESET: NONE), held it is RESET
// ALL (PICTURE, CORE OPTIONS), as in the panel. It opens with the focus on
// RESUME; a section picked in the list keeps the focus there, PAGE LEFT /
// RIGHT take it into the section.

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "input_hold.h"   // INPUT_LONG_PRESS_MS
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "quick_menu_parts.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "settings_ui.h"
#include "side_panel.h"   // the panel's measures (pair_fits)
#include "ui_toolkit.h"

// The window's width, in retro pixels (no wider than the screen); its height is GAME's.
constexpr float WINDOW_WIDTH = 460.0f;
constexpr uint32_t SLOT_UNREADABLE_FACE = 0xFF5A2424u;   // an unreadable slot's number (as the panel's)
constexpr float HOLD_SECONDS = static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f;

// --- Pieces -----------------------------------------------------------------

// The last item's help: the help bar's with the keys, its tooltip with the mouse.
static void help(const char* name, const char* text)
{
    retro_ui_item_help(name, text);
}

// Every action is an item, as the panel's (Andrés, 2026-12-16: the panel "se
// ve mucho mejor"): its label at the left, as tall and as far apart as the
// panel's (retro_ui_begin_items around each section).

// An item across `width` (0: the rest of the line), greyed when not `enabled`.
static bool button(const char* label, const char* help_text, bool enabled, float width)
{
    retro_ui_begin_disabled(!enabled);
    bool pressed = retro_ui_item_button(label, width, false);
    retro_ui_end_disabled();
    if (enabled)
    {
        help(label, help_text);
    }
    else
    {
        retro_ui_disabled_item_tooltip(help_text);
    }
    return pressed && enabled;
}

// A button held 1 s to act (HARD RESET, CLOSE GAME, SAVE over a used slot):
// its label has the hold's ring after it, filling while it's held. True once when done.
static bool hold_button(QuickMenu* menu, QuickMenuHold which, const char* label, const char* help_text, float width)
{
    char shown[QUICK_MENU_TEXT_MAX];
    retro_ui_hold_label(label, menu->holds[static_cast<uint32_t>(which)], shown, sizeof(shown));
    char id[QUICK_MENU_TEXT_MAX + 16];
    std::snprintf(id, sizeof(id), "%s###hold%u", shown, static_cast<uint32_t>(which));   // (the id stays while the ring turns)
    retro_ui_item_button(id, width, false);
    help(label, help_text);
    bool done = false;
    menu->holds[static_cast<uint32_t>(which)] = retro_ui_item_hold(HOLD_SECONDS, &done);
    return done;
}

// Two buttons' width across the line.
static float half_width()
{
    return std::floor((retro_ui_width_left() - retro_ui_item_spacing()) * 0.5f);
}

// A row: its label in the column, then its combo.
static void row_label(const char* label, const char* help_text, float label_width)
{
    retro_ui_label(label);
    retro_ui_item_tooltip(help_text);
    retro_ui_same_line_at(label_width);
}

// --- GAME -------------------------------------------------------------------

// Two items share a row when both labels fit in half of it with the inset at
// either side (the panel's rule, quick_pair_fits); else they stack.
static bool pair_fits(const char* first, const char* second, float half)
{
    float block = retro_ui_item_height() / SIDE_PANEL_ROW;   // a retro pixel
    float widest = retro_ui_text_width(first);
    float other = retro_ui_text_width(second);
    widest = other > widest ? other : widest;
    return widest + 2.0f * SIDE_PANEL_TEXT_INSET * block <= half;
}

// HARD RESET's label as shown, with its ring (what must fit).
static void hard_reset_shown(const Localization* strings, char* out, size_t out_size)
{
    retro_ui_hold_label(piccolo_text(strings, Str::quick_menu_hard_reset), 0.0f, out, out_size);
}

// GAME's height for a section `width` across: its items (`step`: one with the
// gap under it) and its line (`line`). The window is as tall as it, so no
// room is left empty under it.
static float game_height(const QuickMenuState* state, float width, float step, float line)
{
    const Localization* strings = state->strings;
    float half = std::floor((width - step + retro_ui_item_height()) * 0.5f);   // (step - height: the gap)
    char hard[QUICK_MENU_TEXT_MAX];
    hard_reset_shown(strings, hard, sizeof(hard));
    uint32_t rows = 4;   // RESUME, SCREENSHOT, CLOSE GAME, GAME DVR
    rows += pair_fits(piccolo_text(strings, Str::quick_menu_reset), hard, half) ? 1u : 2u;
    if (QUICK_MENU_QUICK_SLOTS_ON_LIST)
    {
        rows += pair_fits(piccolo_text(strings, Str::quick_menu_quick_save), piccolo_text(strings, Str::quick_menu_quick_load),
                          half) ? 1u : 2u;
    }
    rows += state->ports ? 1u : 0u;
    rows += state->views ? 1u : 0u;
    return static_cast<float>(rows) * step + line;
}

static void draw_game(QuickMenu* menu, const QuickMenuState* state, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    float width = retro_ui_width_left();
    float half = half_width();
    if (retro_ui_item_button(piccolo_text(strings, Str::quick_menu_resume), width, true))
    {
        action->press = QuickMenuPress::resume;
    }
    help(piccolo_text(strings, Str::quick_menu_resume), piccolo_text(strings, Str::quick_menu_resume_help));
    if (QUICK_MENU_QUICK_SLOTS_ON_LIST)
    {
        const char* save = piccolo_text(strings, Str::quick_menu_quick_save);
        const char* load = piccolo_text(strings, Str::quick_menu_quick_load);
        bool beside = pair_fits(save, load, half);
        if (button(save, piccolo_text(strings, Str::quick_menu_quick_save_help), true, beside ? half : width))
        {
            action->press = QuickMenuPress::quick_save;
        }
        if (beside)
        {
            retro_ui_same_line();
        }
        bool can_load = menu->slots[QUICK_SLOT].used;
        Str load_help = can_load                             ? Str::quick_menu_quick_load_help
                        : menu->slots[QUICK_SLOT].unreadable ? Str::quick_menu_load_unreadable
                                                             : Str::quick_menu_quick_load_empty;
        if (button(load, piccolo_text(strings, load_help), can_load, 0.0f))
        {
            action->press = QuickMenuPress::quick_load;
        }
    }
    if (button(piccolo_text(strings, Str::quick_menu_screenshot), piccolo_text(strings, Str::quick_menu_screenshot_help), true,
               width))
    {
        action->press = QuickMenuPress::screenshot;
    }
    const char* reset = piccolo_text(strings, Str::quick_menu_reset);
    char hard[QUICK_MENU_TEXT_MAX];
    hard_reset_shown(strings, hard, sizeof(hard));
    bool beside = pair_fits(reset, hard, half);
    if (button(reset, piccolo_text(strings, Str::quick_menu_reset_help), true, beside ? half : width))
    {
        action->press = QuickMenuPress::soft_reset;
    }
    if (beside)
    {
        retro_ui_same_line();
    }
    if (hold_button(menu, QuickMenuHold::hard_reset, piccolo_text(strings, Str::quick_menu_hard_reset),
                    piccolo_text(strings, Str::quick_menu_hard_reset_help), retro_ui_width_left()))
    {
        action->press = QuickMenuPress::hard_reset;
    }
    if (hold_button(menu, QuickMenuHold::close_game, piccolo_text(strings, Str::quick_menu_close_game),
                    piccolo_text(strings, Str::quick_menu_close_game_help), width))
    {
        action->press = QuickMenuPress::close_game;
    }
    // The in-game widgets, under the panel's line: each opens over QUICK MENU, as its hotkey.
    retro_ui_item_separator();
    if (state->ports &&
        button(piccolo_text(strings, Str::ports_title), piccolo_text(strings, Str::quick_menu_port_manager_help), true, width))
    {
        action->press = QuickMenuPress::port_manager;
    }
    if (state->views && button(piccolo_text(strings, Str::screen_manager_title),
                               piccolo_text(strings, Str::quick_menu_screen_manager_help), true, width))
    {
        action->press = QuickMenuPress::screen_manager_widget;
    }
    if (button(piccolo_text(strings, Str::quick_menu_dvr), piccolo_text(strings, Str::quick_menu_dvr_help), true, width))
    {
        action->press = QuickMenuPress::dvr;
    }
}

// --- SAVE STATES ------------------------------------------------------------

// The picked slot's picture, `width` across, at most `height` tall (as the
// panel's: the one scaled up by a whole number, else its thumbnail); its date
// at the bottom left, LATEST at the top right, or why there's none.
static void draw_picture(QuickMenu* menu, const QuickMenuState* state, float width, float height)
{
    const RetroUiPalette* palette = retro_ui_palette();
    float box_width = 0.0f;
    float box_height = 0.0f;
    quick_fit_picture(width, height, quick_picture_aspect(menu), &box_width, &box_height);
    retro_ui_canvas(width, box_height);
    retro_ui_canvas_rect(0.0f, 0.0f, width, box_height, 0xFF000000u);
    float x = std::floor((width - box_width) * 0.5f);
    menu->preview_width = box_width;   // window pixels: what the whole number is chosen for
    menu->preview_height = box_height;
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
        retro_ui_canvas_image_smooth(picture->texture.ui_texture, x, 0.0f, box_width, box_height, u, v, 0xFFFFFFFFu);
    }
    float pad = std::floor(retro_ui_font_size() * 0.5f);
    float band = retro_ui_font_size() + 2.0f * pad;
    const StateSlotInfo* info = &menu->slots[menu->slot];
    if (state->when[0] != '\0')
    {
        char when[64];
        std::snprintf(when, sizeof(when), "%s %u \xC2\xB7 %s", piccolo_text(state->strings, Str::quick_menu_slot), menu->slot,
                      state->when);
        retro_ui_canvas_rect(0.0f, box_height - band, retro_ui_text_width(when) + 2.0f * pad, band, 0xC0000000u);
        retro_ui_canvas_text(pad, box_height - band + pad, when, palette->text);
    }
    if (menu->slot == state->latest)
    {
        const char* latest = piccolo_text(state->strings, Str::quick_menu_latest);
        float text_width = retro_ui_text_width(latest);
        retro_ui_canvas_rect(width - text_width - 2.0f * pad, 0.0f, text_width + 2.0f * pad, band, palette->highlight);
        retro_ui_canvas_text(width - text_width - pad, pad, latest, palette->text_highlight);
    }
    if (!info->used)
    {
        const char* empty = piccolo_text(state->strings, info->unreadable ? Str::quick_menu_unreadable_long
                                                                           : Str::quick_menu_empty);
        if (retro_ui_text_width(empty) > width - 2.0f * pad)
        {
            empty = piccolo_text(state->strings, info->unreadable ? Str::quick_menu_unreadable : Str::quick_menu_empty);
        }
        float text_x = std::floor((width - retro_ui_text_width(empty)) * 0.5f);
        float text_y = std::floor((box_height - retro_ui_font_size()) * 0.5f);
        retro_ui_canvas_text(text_x > pad ? text_x : pad, text_y, empty, info->unreadable ? 0xFFFF9A8Au : palette->text_disabled);
    }
}

// SAVE STATES: the picture, the slot numbers (a press picks, ACCEPT held 1 s
// saves into it), SAVE (held over a used slot) / LOAD, the undos.
// `focus`: the focus goes to the picked slot (the section was just opened by its keys).
static void draw_states(QuickMenu* menu, const QuickMenuState* state, float block, bool focus, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    float width = retro_ui_width_left();
    // The picture takes the height the rest leaves (the numbers and two rows of buttons).
    float rest = 4.0f * retro_ui_item_step();
    float room = retro_ui_height_left() - rest;
    float least = 40.0f * block;
    draw_picture(menu, state, width, room > least ? room : least);

    float gap = retro_ui_item_spacing();
    const float slot_count = static_cast<float>(QUICK_MENU_SLOT_LAST - QUICK_MENU_SLOT_FIRST + 1);
    const char* slot_help = piccolo_text(strings, Str::quick_menu_slot_help);
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        if (slot != QUICK_MENU_SLOT_FIRST)
        {
            retro_ui_same_line();
        }
        const StateSlotInfo* info = &menu->slots[slot];
        // Whole pixels, the leftover ones spread over the row (the panel's rule):
        // the last one ends where SAVE / LOAD's row ends.
        float index = static_cast<float>(slot - QUICK_MENU_SLOT_FIRST);
        float left = std::floor(index * (width + gap) / slot_count);
        float right = std::floor((index + 1.0f) * (width + gap) / slot_count) - gap;
        RetroUiTile tile = {};
        tile.width = right - left;
        tile.height = retro_ui_item_height();
        tile.chosen = slot == menu->slot;
        tile.edge = block;
        tile.focus = focus && slot == menu->slot;
        tile.face = info->used ? 0u : info->unreadable ? SLOT_UNREADABLE_FACE : retro_ui_palette()->field_face;
        retro_ui_push_index(slot);
        bool picked = retro_ui_tile("slot", state->numbers[slot], &tile);
        help(state->slot_names[slot], slot_help);
        bool done = false;
        retro_ui_item_hold(HOLD_SECONDS, &done);
        retro_ui_pop_id();
        if (picked)
        {
            menu->slot = slot;
        }
        if (done)
        {
            menu->slot = slot;
            action->press = QuickMenuPress::save;
        }
    }

    const StateSlotInfo* info = &menu->slots[menu->slot];
    float half = half_width();
    const char* save = piccolo_text(strings, Str::quick_menu_save);
    const char* save_help = piccolo_text(strings, Str::quick_menu_save_help);
    if (info->used)
    {
        if (hold_button(menu, QuickMenuHold::save, save, save_help, half))
        {
            action->press = QuickMenuPress::save;
        }
    }
    else if (button(save, save_help, true, half))
    {
        action->press = QuickMenuPress::save;
    }
    retro_ui_same_line();
    Str load_help = info->used ? Str::quick_menu_load_help : info->unreadable ? Str::quick_menu_load_unreadable : Str::quick_menu_load_empty;
    if (button(piccolo_text(strings, Str::quick_menu_load), piccolo_text(strings, load_help), info->used, retro_ui_width_left()))
    {
        action->press = QuickMenuPress::load;
    }
    half = half_width();
    bool undo_save = menu->undo[menu->slot];
    if (button(piccolo_text(strings, Str::quick_menu_undo_save),
               piccolo_text(strings, undo_save ? Str::quick_menu_undo_save_help : Str::quick_menu_undo_save_none), undo_save, half))
    {
        action->press = QuickMenuPress::undo_save;
    }
    retro_ui_same_line();
    if (button(piccolo_text(strings, Str::quick_menu_undo_load),
               piccolo_text(strings, state->undo_load ? Str::quick_menu_undo_load_help : Str::quick_menu_undo_load_none),
               state->undo_load, retro_ui_width_left()))
    {
        action->press = QuickMenuPress::undo_load;
    }
}

// --- REMOTE PLAY ------------------------------------------------------------

// PAIRING: the paired devices, and the process in TOOLS > PAIR.
static void draw_pairing(const QuickMenuState* state, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::quick_menu_pairing_help), 0.0f);
    // The two ways to pair, then the devices already paired (the panel's order).
    const char* code = piccolo_text(strings, Str::pair_mode_code);
    const char* by_device = piccolo_text(strings, Str::pair_mode_device);
    float half = half_width();
    bool beside = pair_fits(code, by_device, half);
    if (retro_ui_item_button(code, beside ? half : 0.0f, false))
    {
        action->press = QuickMenuPress::pair_code;
    }
    if (beside)
    {
        retro_ui_same_line();
    }
    if (retro_ui_item_button(by_device, 0.0f, false))
    {
        action->press = QuickMenuPress::pair_device;
    }
    if (state->net == nullptr || !state->net->devices_known)
    {
        return;
    }
    for (size_t i = 0; i < state->net->devices.size(); i++)
    {
        const NetWindowDevice* device = &state->net->devices[i];
        retro_ui_text(device->record.name.c_str());
        if (device->online == 1 || device->connected)
        {
            retro_ui_same_line();
            retro_ui_dim_text(piccolo_text(strings, Str::net_online), nullptr);
        }
    }
}

// PAIRING and INVITE, as tabs (`select`: the section just opened, on the one up last).
static void draw_remote(QuickMenu* menu, const QuickMenuState* state, bool select, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    if (!retro_ui_begin_tabs("remote"))
    {
        return;
    }
    if (retro_ui_begin_tab("pairing", piccolo_text(strings, Str::quick_menu_pairing), select && !menu->invite_tab))
    {
        menu->invite_tab = false;
        draw_pairing(state, action);
        retro_ui_end_tab();
    }
    if (retro_ui_begin_tab("invite", piccolo_text(strings, Str::quick_menu_invite), select && menu->invite_tab))
    {
        if (!menu->invite_tab || select)
        {
            action->press = QuickMenuPress::invite;   // the session's title and picture (guest_prepare)
        }
        menu->invite_tab = true;
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::quick_menu_invite_help), 0.0f);
        if (state->session != nullptr)
        {
            guest_window_draw_invite(state->session, &state->guest, &action->guest);
        }
        retro_ui_end_tab();
    }
    retro_ui_end_tabs();
}

// --- CONTROLS ---------------------------------------------------------------

// Each port's core device: a choice where the core offers more than one,
// else greyed (there's nothing to choose, but what's plugged in shows);
// then PORT MANAGER, as GAME's (the panel's rule, Andrés, 2026-12-16).
static void draw_controls(const QuickMenuState* quick, float label_width, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    const LibretroHost* host = state != nullptr && state->game_loaded ? state->host : nullptr;
    uint32_t ports = host != nullptr ? state->ports : 0;
    ports = host != nullptr && ports > host->input_info.port_count ? host->input_info.port_count : ports;
    for (uint32_t p = 0; p < ports; p++)
    {
        const LibretroPortControllers* types = &host->input_info.ports[p];
        bool choice = types->count >= 2;
        const char* row_help = piccolo_text(strings, choice ? Str::quick_menu_device_help : Str::quick_menu_device_only);
        char label[QUICK_MENU_TEXT_MAX];
        std::snprintf(label, sizeof(label), "%s %u", piccolo_text(strings, Str::quick_menu_device), p + 1);
        retro_ui_begin_disabled(!choice);
        row_label(label, row_help, label_width);
        const char* current = libretro_input_controller_name(&host->input_info, p, host->port_devices[p]);
        retro_ui_push_index(p);
        retro_ui_next_width(retro_ui_width_left());
        if (retro_ui_begin_choice("device", current != nullptr ? current : "?"))
        {
            for (uint32_t t = 0; t < types->count; t++)
            {
                if (retro_ui_choice_item(t, types->types[t].description, types->types[t].id == host->port_devices[p]))
                {
                    action->config.press = CoreConfigPress::port_device;
                    action->config.port = p;
                    action->config.device = types->types[t].id;
                }
            }
            retro_ui_end_choice();
        }
        retro_ui_end_disabled();
        if (!choice)
        {
            retro_ui_disabled_item_tooltip(row_help);
        }
        retro_ui_pop_id();
    }
    if (ports == 0)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::quick_menu_controls_none), 0.0f);
    }
    if (quick->ports)
    {
        retro_ui_item_separator();
        if (button(piccolo_text(strings, Str::ports_title), piccolo_text(strings, Str::quick_menu_port_manager_help), true, 0.0f))
        {
            action->press = QuickMenuPress::port_manager;
        }
    }
}

// --- PICTURE ----------------------------------------------------------------

// GEOMETRY SETTINGS or COLOR SETTINGS: ENABLED or DISABLED at the SCOPE,
// RESET at its end while the scope has its own (held: off every scope).
static void picture_switch(const QuickMenu* menu, const Settings* settings, SettingLayer scope, const Localization* strings,
                           const char* key, Str title, Str help_id, float label_width, QuickMenuAction* action)
{
    SettingRowState row = {};
    if (!settings_view_row(settings, strings, scope, key, &row))
    {
        return;
    }
    RetroUiRow line = {};
    line.id = key;
    line.label = piccolo_text(strings, title);
    line.help = piccolo_text(strings, help_id);
    line.label_width = label_width;
    line.end_button = piccolo_text(strings, Str::reset);
    line.end_button_hidden = !row.can_reset;
    line.end_button_help = piccolo_text(strings, Str::reset_help_override);
    line.end_button_hold = SETTINGS_UI_RESET_HOLD_SECONDS;
    retro_ui_row_begin(&line);
    if (retro_ui_begin_choice("value", quick_switch_value(strings, row.checked)))
    {
        for (uint32_t i = 0; i < 2; i++)
        {
            bool enabled = i == 0;
            if (retro_ui_choice_item(i, quick_switch_value(strings, enabled), enabled == row.checked))
            {
                static SettingRowAction change;
                change = SettingRowAction{};
                change.edit = SettingRowEdit::set_bool;
                change.boolean = enabled;
                quick_edit_setting(scope, key, &change, action);
            }
        }
        retro_ui_end_choice();
    }
    bool reset = retro_ui_row_end(&line);
    bool focused = retro_ui_row_focused();
    if ((reset || (menu->reset_row && focused)) && row.can_reset)
    {
        quick_reset_setting(scope, SettingRowEdit::reset, key, action);
    }
    if (retro_ui_row_end_held() || (menu->reset_held && focused && row.can_reset))   // its RESET or the pad's, held
    {
        quick_reset_setting(scope, SettingRowEdit::reset_every_scope, key, action);
    }
}

// PRESET: NONE, one from another folder, the presets; RESET at its end (the
// wider scope's applies again); RESET (the UI action) on it: NONE at the scope.
static void draw_preset(QuickMenu* menu, const QuickMenuState* quick, SettingLayer scope, const SettingRowState* preset,
                        float label_width, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    std::string current = preset->value != nullptr ? preset->value : "";
    bool on = !current.empty();
    std::string name = on ? quick_preset_label(current) : piccolo_text(strings, Str::shader_preset_none);
    const char* preset_help = quick_preset_help(menu, strings);
    RetroUiRow line = {};
    line.id = "preset";
    line.label = piccolo_text(strings, Str::quick_menu_shader_preset);
    line.help = preset_help;
    line.label_width = label_width;
    line.end_button = piccolo_text(strings, Str::reset);
    line.end_button_hidden = !preset->can_reset;
    line.end_button_help = piccolo_text(strings, Str::reset_help_override);
    line.end_button_hold = SETTINGS_UI_RESET_HOLD_SECONDS;
    retro_ui_row_begin(&line);
    if (retro_ui_begin_choice("value", name.c_str()))
    {
        if (retro_ui_choice_item(0, piccolo_text(strings, Str::shader_preset_none), !on))
        {
            quick_set_preset(scope, SettingRowEdit::set_empty, "", action);
        }
        bool listed = !on;
        for (size_t i = 0; i < menu->presets.size(); i++)
        {
            listed = listed || menu->presets[i].path == current;
        }
        if (!listed)
        {
            retro_ui_choice_item(1, name.c_str(), true);   // one from another folder (CORE CONFIGURATION > SHADER > CHOOSE)
        }
        for (size_t i = 0; i < menu->presets.size(); i++)
        {
            if (retro_ui_choice_item(static_cast<uint32_t>(i) + 2, menu->presets[i].label.c_str(), menu->presets[i].path == current))
            {
                quick_set_preset(scope, SettingRowEdit::set_text, menu->presets[i].path.c_str(), action);
            }
        }
        retro_ui_end_choice();
    }
    if (retro_ui_row_end(&line) && preset->can_reset)
    {
        quick_set_preset(scope, SettingRowEdit::reset, "", action);
    }
    else if (retro_ui_row_end_held() || (menu->reset_held && retro_ui_row_focused() && preset->can_reset))
    {
        quick_set_preset(scope, SettingRowEdit::reset_every_scope, "", action);   // its RESET or the pad's, held
    }
    else if (menu->reset_row && retro_ui_row_focused() && on)
    {
        quick_set_preset(scope, SettingRowEdit::set_empty, "", action);   // RESET on PRESET: NONE at the scope (Andrés, 2026-12-04)
    }
}

// PICTURE: SCOPE, then SETTINGS (FILTER, SCALING, ADVANCED: IMAGE SETTINGS)
// and SHADERS (PRESET, PARAMETERS, GEOMETRY and COLOR SETTINGS).
static void draw_picture_tab(QuickMenu* menu, const QuickMenuState* quick, QuickMenuAction* action)
{
    const Localization* strings = quick->strings;
    const CoreConfigWindowState* state = quick->config;
    if (state == nullptr || state->settings == nullptr)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::shader_unavailable), 0.0f);
        return;
    }
    settings_ui_scope(state->settings, strings, state->scope, true);   // no GLOBAL in the QUICK MENU
    SettingLayer scope = *state->scope;
    static const char* const KEYS[] = {PICCOLO_VIDEO_FILTER, PICCOLO_VIDEO_SCALING};
    float label_width = settings_ui_label_width_of(state->settings, strings, KEYS, 2);
    float own = retro_ui_label_column_width(retro_ui_text_width(piccolo_text(strings, Str::quick_menu_geometry)));
    label_width = own > label_width ? own : label_width;
    own = retro_ui_label_column_width(retro_ui_text_width(piccolo_text(strings, Str::quick_menu_color)));
    label_width = own > label_width ? own : label_width;
    SettingsUiContext ui = {};
    ui.settings = state->settings;
    ui.edit = &action->config.setting;
    ui.strings = strings;
    ui.scope = scope;
    ui.label_width = label_width;

    // SCREEN LAYOUT (it opens SCREEN MANAGER) and SCREEN GAP: only while the game's views are laid out;
    // right under SCOPE, as on the panel.
    SettingRowState layout = {};
    if (quick->views && settings_view_row(state->settings, strings, scope, PICCOLO_SCREEN_LAYOUT, &layout))
    {
        char shown[96] = {};
        std::snprintf(shown, sizeof(shown), "%s: %s", layout.label,
                      quick_enum_label(strings, &layout.descriptor->values[layout.enum_index]));
        if (button(shown, layout.help, true, retro_ui_width_left()))
        {
            action->press = QuickMenuPress::screen_manager;
        }
    }
    if (quick->views_apart)
    {
        settings_ui_row(&ui, PICCOLO_SCREEN_GAP, nullptr);
    }
    retro_ui_spacing();
    retro_ui_separator_text(piccolo_text(strings, Str::quick_menu_picture_settings));
    settings_ui_row(&ui, PICCOLO_VIDEO_FILTER, nullptr);
    settings_ui_row(&ui, PICCOLO_VIDEO_SCALING, nullptr);
    if (button(piccolo_text(strings, Str::quick_menu_advanced), piccolo_text(strings, Str::quick_menu_image_settings_help), true,
               retro_ui_width_left()))
    {
        action->press = QuickMenuPress::image_settings;
    }

    retro_ui_spacing();
    retro_ui_separator_text(piccolo_text(strings, Str::quick_menu_shaders));
    if (!state->shaders_available)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::shader_unavailable), 0.0f);
    }
    SettingRowState preset = {};
    if (settings_view_row(state->settings, strings, scope, PICCOLO_VIDEO_SHADER_PRESET, &preset))
    {
        draw_preset(menu, quick, scope, &preset, label_width, action);
    }
    bool params = quick->params != nullptr;
    if (button(piccolo_text(strings, Str::quick_menu_params),
               piccolo_text(strings, params ? Str::quick_menu_params_help : Str::quick_menu_params_none), params,
               retro_ui_width_left()))
    {
        action->press = QuickMenuPress::shader_params;
    }
    picture_switch(menu, state->settings, scope, strings, PICCOLO_VIDEO_GEOMETRY, Str::quick_menu_geometry, Str::quick_menu_geometry_help,
                   label_width, action);
    picture_switch(menu, state->settings, scope, strings, PICCOLO_IMAGE_COLOR, Str::quick_menu_color, Str::quick_menu_color_help,
                   label_width, action);
}

// --- CORE OPTIONS -----------------------------------------------------------

static void draw_options(CoreOptionsUi* options_ui, const QuickMenuState* quick, float block,
                         QuickMenuAction* action)
{
    const CoreOptionsUiState* state = quick->config != nullptr ? &quick->config->options : nullptr;
    if (state == nullptr || options_ui == nullptr || state->options == nullptr || state->options->count == 0)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(quick->strings, Str::core_options_none), 0.0f);
        return;
    }
    // SAVE TO / SECTION; the options size their own column (as CORE CONFIGURATION's).
    core_options_ui_draw_running(options_ui, state, 80.0f * block, &action->config.options);
}

// --- The window -------------------------------------------------------------

// The sections there and usable (the panel's tabs), in order; how many.
static uint32_t usable_sections(QuickMenuPage* pages)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < static_cast<uint32_t>(QuickMenuPage::count); i++)
    {
        QuickTabInfo info = quick_tab_info(static_cast<QuickMenuPage>(i));
        if (info.shown && info.enabled)
        {
            pages[count] = static_cast<QuickMenuPage>(i);
            count++;
        }
    }
    return count;
}

// The list of sections' width: its longest name's.
static float list_width_of(const Localization* strings, const QuickMenuPage* pages, uint32_t count)
{
    float list_width = 0.0f;
    for (uint32_t i = 0; i < count; i++)
    {
        float name = retro_ui_text_width(piccolo_text(strings, quick_tab_info(pages[i]).name));
        list_width = name > list_width ? name : list_width;
    }
    return list_width + 2.0f * retro_ui_font_size();
}

// The list of sections at the left, the open one at the right, both
// `height` tall. `select`: it just opened or changed section.
static void draw_sections(QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* state, bool select, float block,
                          float height, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    QuickMenuPage pages[static_cast<uint32_t>(QuickMenuPage::count)] = {};
    uint32_t count = usable_sections(pages);
    // PAGE LEFT / RIGHT: the next or previous section, the focus into it.
    int current = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        current = pages[i] == menu->page ? static_cast<int>(i) : current;
    }
    float list_width = list_width_of(strings, pages, count);
    int next = retro_ui_tab_switch(current, static_cast<int>(count));
    if (next >= 0)
    {
        action->open_page = true;
        action->page = pages[next];
    }
    // The focus goes into a section its keys opened, not one picked in the list.
    bool into = menu->page_changed && !menu->section_picked;
    if (menu->page_changed)
    {
        menu->section_picked = false;
    }

    retro_ui_begin_list("sections", list_width, height);
    for (uint32_t i = 0; i < count; i++)
    {
        QuickTabInfo info = quick_tab_info(pages[i]);
        const char* name = piccolo_text(strings, info.name);
        if (retro_ui_list_item(i, name, pages[i] == menu->page, nullptr) && pages[i] != menu->page && next < 0)
        {
            action->open_page = true;
            action->page = pages[i];
            menu->section_picked = true;
        }
        help(name, piccolo_text(strings, info.help));
    }
    retro_ui_end_list();
    retro_ui_focus_past_here();   // it opens on RESUME, not on the list
    retro_ui_same_line();

    retro_ui_begin_scroll_area("content", 0.0f, height);
    retro_ui_push_index(static_cast<uint32_t>(menu->page));   // each section's own ids
    if (into && menu->page != QuickMenuPage::states)
    {
        retro_ui_focus_next();
    }
    // The panel's spacing in every section but CORE OPTIONS (CORE CONFIGURATION's own rows).
    bool items = menu->page != QuickMenuPage::options;
    if (items)
    {
        retro_ui_begin_items();
    }
    switch (menu->page)
    {
    case QuickMenuPage::states:
        draw_states(menu, state, block, into, action);
        break;
    case QuickMenuPage::remote:
        draw_remote(menu, state, select, action);
        break;
    case QuickMenuPage::controls:
        draw_controls(state, 80.0f * block, action);
        break;
    case QuickMenuPage::picture:
        draw_picture_tab(menu, state, action);
        break;
    case QuickMenuPage::options:
        draw_options(options_ui, state, block, action);
        break;
    case QuickMenuPage::netplay:
    case QuickMenuPage::cheats:
    case QuickMenuPage::achievements:
        retro_ui_dim_text(piccolo_text(strings, Str::quick_menu_not_yet), nullptr);
        break;
    case QuickMenuPage::list:
    case QuickMenuPage::count:
        draw_game(menu, state, action);
        break;
    }
    if (items)
    {
        retro_ui_end_items();
    }
    retro_ui_pop_id();
    retro_ui_end_scroll_area();
}

void quick_menu_window_draw(QuickMenu* menu, CoreOptionsUi* options_ui, const QuickMenuState* state, RetroUiFont* pixel_font,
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
    // No sublists or lists of values here (the window shows them in place).
    menu->sub = QuickMenuSub::none;
    menu->picker = QuickMenuPicker::none;
    bool select = menu->opening || menu->page_changed;
    menu->opening = false;
    menu->covered = false;
    menu->preset_focused = false;
    menu->panel_left = 0.0f;

    float block = static_cast<float>(scale > 0 ? scale : 1);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    retro_ui_push_theme(pixel_font, scale);
    float width = WINDOW_WIDTH * block;
    width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    // As tall as GAME, its longest fixed section (the list of sections, if
    // that's taller): no room left empty under it; the others fit in it or
    // scroll. Around the sections: the title bar, the padding (4 retro pixels,
    // the theme's), the line with the game's name.
    QuickMenuPage pages[static_cast<uint32_t>(QuickMenuPage::count)] = {};
    uint32_t count = usable_sections(pages);
    float padding = 4.0f * block;
    float content_width = width - 2.0f * padding - list_width_of(strings, pages, count) - retro_ui_item_spacing();
    float gap = SIDE_PANEL_GAP * block;
    float sections = game_height(state, content_width, retro_ui_item_height() + gap, block + gap);
    float list = retro_ui_list_height(count);
    sections = list > sections ? list : sections;
    float around = retro_ui_line_height() + 2.0f * padding + retro_ui_text_line_step();
    float room = screen_height - 24.0f * block - around;
    sections = sections < room ? sections : room;
    float height = around + sections;
    RetroUiWindow frame = {};
    frame.id = "quick_menu_window";
    frame.title = piccolo_text(strings, Str::quick_menu_title);
    frame.width = width;
    frame.height = height;
    frame.centered_on_open = true;
    frame.focus_on_open = true;
    frame.scrolls = false;   // each tab's contents do
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        if (closed)
        {
            action->closed = true;
        }
        char running[600] = {};
        quick_running_text(state, running, sizeof(running));
        retro_ui_dim_text(running, nullptr);
        draw_sections(menu, options_ui, state, select, block, sections, action);
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    menu->page_changed = false;
    quick_handle_keys(menu, state, SDL_GetTicks(), action);
    action->slot_picked = menu->slot != slot_before;
}

#include "quick_menu.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "app_shell.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "state_undo.h"
#include "ui_toolkit.h"

// Room for any thumbnail as saved (the picture at x1: a few hundred pixels across).
constexpr uint32_t THUMBNAIL_CAPACITY = 1024;
// The big picture scaled up: never more than this across or down.
constexpr uint32_t PREVIEW_CAPACITY = 4096;

// SAVE STATES: the slot numbers, a row of ten; a picture shorter than this
// isn't drawn (a phone on its side: one line says what the slot holds).
constexpr float NUMBER_GAP = 2.0f;
constexpr float PICTURE_MIN_HEIGHT = 40.0f;
constexpr uint32_t SLOT_UNREADABLE_FACE = 0xFF5A2424u;   // an unreadable slot's number
constexpr float TEXT_LINE = 10.0f;                       // a line of dim text in the list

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

// One item of the list (a whole row, or half of a pair).
static bool item(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const char* id, float x, float y,
                 float width, const SidePanelItem* entry)
{
    return side_panel_item(ui, &menu->panel, frame, id, x, y, width, SIDE_PANEL_ROW, entry);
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
    touch_ui_text(ui, x, y, running, ui->palette.text_disabled, TouchText::normal);
    y += TEXT_LINE + SIDE_PANEL_GAP;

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
        if (item(ui, menu, frame, "##quick_save", x, y, half, &quick_save))
        {
            action->press = QuickMenuPress::quick_save;
        }
        SidePanelItem quick_load;
        quick_load.label = piccolo_text(strings, Str::quick_menu_quick_load);
        quick_load.enabled = menu->slots[QUICK_SLOT].used;   // as LOAD: nothing to load from an empty slot
        quick_load.help = piccolo_text(strings, quick_load.enabled ? Str::quick_menu_quick_load_help
                                                                   : Str::quick_menu_quick_load_empty);
        if (item(ui, menu, frame, "##quick_load", x + width - half, y, half, &quick_load))
        {
            action->press = QuickMenuPress::quick_load;
        }
        y += step;
    }

    SidePanelItem states;
    states.label = piccolo_text(strings, Str::quick_menu_tab_states);
    states.help = piccolo_text(strings, Str::quick_menu_states_help);
    states.opens = true;
    states.detail = state->latest < QUICK_MENU_SLOTS ? state->labels[state->latest] : nullptr;
    if (item(ui, menu, frame, "##states", x, y, width, &states))
    {
        action->open_page = true;
        action->page = QuickMenuPage::states;
    }
    y += step;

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
    if (item(ui, menu, frame, "##soft_reset", x, y, half, &soft))
    {
        action->press = QuickMenuPress::soft_reset;
    }
    SidePanelItem hard;
    hard.label = piccolo_text(strings, Str::quick_menu_hard_reset);
    hard.help = piccolo_text(strings, Str::quick_menu_hard_reset_help);
    if (item(ui, menu, frame, "##hard_reset", x + width - half, y, half, &hard))
    {
        action->press = QuickMenuPress::hard_reset;
    }
    y += step;

    SidePanelItem remote;
    remote.label = piccolo_text(strings, Str::quick_menu_remote);
    remote.help = piccolo_text(strings, Str::quick_menu_remote_help);
    remote.opens = true;
    if (item(ui, menu, frame, "##remote", x, y, width, &remote))
    {
        action->open_page = true;
        action->page = QuickMenuPage::remote;
    }
    y += step;

    // What will live here, greyed until it exists (Andrés, 2026-12-01: so the
    // list is as long as it will be).
    const char* not_yet = piccolo_text(strings, Str::quick_menu_not_yet);
    const bool shown[3] = {QUICK_MENU_SHOW_NETPLAY, QUICK_MENU_SHOW_CHEATS, QUICK_MENU_SHOW_ACHIEVEMENTS};
    const Str names[3] = {Str::quick_menu_netplay, Str::quick_menu_cheats, Str::quick_menu_achievements};
    const char* ids[3] = {"##netplay", "##cheats", "##achievements"};
    for (uint32_t i = 0; i < 3; i++)
    {
        if (!shown[i])
        {
            continue;
        }
        SidePanelItem later;
        later.label = piccolo_text(strings, names[i]);
        later.help = not_yet;
        later.enabled = false;
        item(ui, menu, frame, ids[i], x, y, width, &later);
        y += step;
    }

    SidePanelItem config;
    config.label = piccolo_text(strings, Str::quick_menu_config);
    config.help = piccolo_text(strings, Str::quick_menu_config_help);
    config.opens = true;
    if (item(ui, menu, frame, "##config", x, y, width, &config))
    {
        action->press = QuickMenuPress::config;   // a MAIN MENU window: QUICK MENU closes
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
        char when[64];
        std::snprintf(when, sizeof(when), "%s %u \xC2\xB7 %s", piccolo_text(state->strings, Str::quick_menu_slot), menu->slot,
                      state->when);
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
        uint32_t color = info->unreadable ? 0xFFFF9A8Au : palette->text_disabled;
        float text_width = touch_ui_text_width(ui, empty, TouchText::normal);
        float text_x = text_width < width ? std::floor(x + (width - text_width) * 0.5f) : x + pad;
        touch_ui_text_wrapped(ui, text_x, std::floor(y + (box_height - line) * 0.5f), width - 2.0f * pad, empty, color,
                              TouchText::normal);
    }
    return box_height;
}

// The picked slot in one line, when there's no room for its picture.
static void draw_slot_line(const TouchUi* ui, const QuickMenu* menu, const QuickMenuState* state, float x, float y,
                           float width)
{
    const StateSlotInfo* info = &menu->slots[menu->slot];
    char line[128];
    if (info->used)
    {
        std::snprintf(line, sizeof(line), "%s %u \xC2\xB7 %s", piccolo_text(state->strings, Str::quick_menu_slot), menu->slot,
                      state->when);
    }
    else
    {
        std::snprintf(line, sizeof(line), "%s %u \xC2\xB7 %s", piccolo_text(state->strings, Str::quick_menu_slot), menu->slot,
                      piccolo_text(state->strings, info->unreadable ? Str::quick_menu_unreadable : Str::quick_menu_empty));
    }
    touch_ui_rect(ui, x, y, width, SIDE_PANEL_ROW, ui->palette.field_face);
    touch_ui_push_clip(ui, x, y, width, SIDE_PANEL_ROW);
    uint32_t color = !info->used && info->unreadable ? 0xFFFF9A8Au : ui->palette.text;
    touch_ui_text(ui, x + 4.0f, touch_ui_centered_text_y(ui, y, SIDE_PANEL_ROW, TouchText::normal), line, color,
                  TouchText::normal);
    touch_ui_pop_clip();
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
    if (height >= PICTURE_MIN_HEIGHT)
    {
        y += draw_picture(ui, menu, state, x, y, width, height) + SIDE_PANEL_GAP;
    }
    else
    {
        menu->preview_width = 0.0f;
        draw_slot_line(ui, menu, state, x, y, width);
        y += step;
    }

    // The numbers: lit when the slot holds a state, red when it can't be
    // read, outlined when picked. Picking isn't an action: one tap does it,
    // and the keyboard's or gamepad's focus picks too.
    float number = std::floor((width - NUMBER_GAP * static_cast<float>(QUICK_MENU_SLOTS - 1)) /
                              static_cast<float>(QUICK_MENU_SLOTS));
    const char* slot_help = piccolo_text(strings, Str::quick_menu_slot_help);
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
        entry.first_tap_acts = true;
        entry.focus_now = slot == menu->slot;
        entry.face = info->used ? 0u : info->unreadable ? SLOT_UNREADABLE_FACE : ui->palette.field_face;
        float slot_x = x + static_cast<float>(slot) * (number + NUMBER_GAP);
        bool picked = side_panel_item(ui, &menu->panel, frame, id, slot_x, y, number, SIDE_PANEL_ROW, &entry);
        if (picked || (frame->input == SidePanelInput::nav && side_panel_last_focused()))
        {
            menu->slot = slot;
        }
    }
    y += step;

    const StateSlotInfo* info = &menu->slots[menu->slot];
    SidePanelItem save;
    save.label = piccolo_text(strings, Str::quick_menu_save);
    save.help = piccolo_text(strings, Str::quick_menu_save_help);
    if (item(ui, menu, frame, "##save", x, y, half, &save))
    {
        action->press = QuickMenuPress::save;
    }
    SidePanelItem load;
    load.label = piccolo_text(strings, Str::quick_menu_load);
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
    undo_save.enabled = menu->undo[menu->slot];
    undo_save.help = piccolo_text(strings, undo_save.enabled ? Str::quick_menu_undo_save_help : Str::quick_menu_undo_save_none);
    if (item(ui, menu, frame, "##undo_save", x, y, half, &undo_save))
    {
        action->press = QuickMenuPress::undo_save;
    }
    SidePanelItem undo_load;
    undo_load.label = piccolo_text(strings, Str::quick_menu_undo_load);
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
            touch_ui_push_clip(ui, x, y, width, TEXT_LINE);
            touch_ui_text(ui, x, y, who, palette->text, TouchText::normal);
            touch_ui_pop_clip();
            y += TEXT_LINE + SIDE_PANEL_GAP;
            char kick_id[24];
            char ban_id[24];
            std::snprintf(kick_id, sizeof(kick_id), "##kick%u", peer);
            std::snprintf(ban_id, sizeof(ban_id), "##ban%u", peer);
            SidePanelItem kick;
            kick.label = piccolo_text(strings, Str::guests_kick);
            kick.help = piccolo_text(strings, Str::guests_kick_tip);
            kick.focus_now = first;
            SidePanelItem ban;
            ban.label = piccolo_text(strings, Str::guests_ban);
            ban.help = piccolo_text(strings, Str::guests_ban_tip);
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
        touch_ui_text(ui, x, y, none, palette->text_disabled, TouchText::normal);
        y += TEXT_LINE + SIDE_PANEL_GAP;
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

// The keys of SAVE STATES: 0-9 pick a slot, S saves, L loads (the keyboard;
// a gamepad's X / Y come through quick_menu_pad_button).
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

void quick_menu_draw(QuickMenu* menu, const QuickMenuState* state, RetroUiFont* pixel_font, int32_t scale,
                     QuickMenuAction* action)
{
    *action = {};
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
    Str title = menu->page == QuickMenuPage::states   ? Str::quick_menu_tab_states
              : menu->page == QuickMenuPage::remote   ? Str::guests_title
                                                      : Str::quick_menu_title;
    TouchSidebarTap tap = side_panel_header(&ui, &frame, piccolo_text(strings, title), menu->page != QuickMenuPage::list);
    if (tap == TouchSidebarTap::back)
    {
        action->open_page = true;
        action->page = QuickMenuPage::list;
    }
    else if (tap == TouchSidebarTap::close)
    {
        action->closed = true;
    }

    float y = side_panel_list_begin(&ui, &menu->panel, &frame, side_panel_top(&ui));
    float x = frame.x + SIDE_PANEL_MARGIN;
    float width = frame.width - 2.0f * SIDE_PANEL_MARGIN;
    if (menu->page == QuickMenuPage::states)
    {
        y = draw_states(&ui, menu, state, &frame, x, width, y, action);
    }
    else if (menu->page == QuickMenuPage::remote)
    {
        y = draw_remote(&ui, menu, state, &frame, x, width, y, action);
    }
    else
    {
        y = draw_list(&ui, menu, state, &frame, x, width, y, action);
    }
    side_panel_list_end(&ui, &menu->panel, &frame, y);
    side_panel_help_bar(&ui, &menu->panel, &frame, piccolo_text(strings, Str::quick_menu_touch_idle));
    side_panel_end();
    retro_ui_pop_theme();
    handle_keys(menu, state, action);
    action->slot_picked = menu->slot != slot_before;
}

QuickMenuPress quick_menu_pad_button(const QuickMenu* menu, bool save)
{
    if (!QUICK_MENU_PAD_SAVE_LOAD || !menu->open || menu->page != QuickMenuPage::states)
    {
        return QuickMenuPress::none;
    }
    if (save)
    {
        return QuickMenuPress::save;
    }
    return menu->slots[menu->slot].used ? QuickMenuPress::load : QuickMenuPress::none;
}

bool quick_menu_back(QuickMenu* menu)
{
    if (!menu->open || menu->page == QuickMenuPage::list)
    {
        return false;
    }
    menu->page = QuickMenuPage::list;
    menu->page_changed = true;
    return true;
}

// ---------------------------------------------------------------------------
// Apply

void quick_menu_open(QuickMenu* menu, uint32_t slot)
{
    menu->open = true;
    menu->opening = true;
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
    if (action->slot_picked || menu->open)
    {
        session->state_slot = menu->slot;   // F2 / F4 follow the picked slot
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

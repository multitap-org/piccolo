// The debug window's previews (debug_preview.h): fake state only. No toolkit
// calls in the state and apply parts.

#include "debug_preview.h"

#include "continue_card.h"   // continue_order_*

#include <cstring>

#include "net_caps_ui.h"
#include "net_trust.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "remapper_widget.h"
#include "settings_rail.h"
#include "ui_toolkit.h"   // the screen's size, for SETTINGS' page

#include <cstdio>

#include <SDL3/SDL_time.h>

#include "imgui.h"      // the display's size, for the phone previews' scale
#include "menu_button.h"
#include "stats_hud.h"
#include "touch_ui.h"

// The fake devices (the pixel font draws them in capitals) and code.
static const char PREVIEW_DEVICE[] = "LIVING ROOM PC";
static const char PREVIEW_DEVICE_PAIRED[] = "STEAM DECK";
static const char PREVIEW_CODE[] = "482193706";

static const char PREVIEW_GAME[] = "SUPER METROID";
static const char PREVIEW_CORE[] = "SNES9X";
static const char PREVIEW_LINK[] = "https://beacon.get-piccolo.app/join/k3x9q2#preview";

static bool is_pair(DebugPreview preview)
{
    return preview >= DebugPreview::pair_device_list && preview <= DebugPreview::pair_code_done_piccoletto;
}

// The phone's HOME: a few recent games (fake).
static const MobileGameRow PREVIEW_GAMES[] = {
    {"SUPER METROID (JAPAN, USA)", "snes9x"},
    {"POKEMON - CRYSTAL VERSION (USA, EUROPE)", "sameboy"},
    {"SONIC THE HEDGEHOG 2 (WORLD)", "genesis_plus_gx"},
    {"METROID FUSION (USA)", "mgba"},
};

static bool is_phone(DebugPreview preview)
{
    return preview >= DebugPreview::phone_home && preview <= DebugPreview::phone_menu;
}

// PORT MANAGER (fake): nobody OUT; MULTIPORT's linked copies (the DualSense
// on ports 1 and 3, the SN30 Pro on 3 and 4: underlined, first, in
// alphabetical order), the keyboard (SPLIT), a second DualSense, and a
// phone over the network on port 2; the DualSense's copy on port 3 picked.
// GUI: the DualSense and the XBOX PAD carry the flag, the keyboard a dimmed
// one; DUALSENSE 2's line (not in GUI) shows for its first seconds.
static PortsViewChip preview_chip(uint32_t key, const char* label, bool linked)
{
    PortsViewChip chip;
    chip.key = key;
    chip.label = label;
    chip.linked = linked;
    return chip;
}

static bool is_overlay(DebugPreview preview)
{
    return preview >= DebugPreview::overlay_ring && preview <= DebugPreview::overlay_menu;
}

// A menu of six actions, or a button with one.
static void show_overlay(DebugPreviews* previews, DebugPreview which)
{
    static const char* const ACTIONS[][2] = {{"FAST FORWARD", "fast_forward"}, {"REWIND", "rewind"},
                                             {"SAVE STATE", "save_state"},     {"LOAD STATE", "load_state"},
                                             {"SCREENSHOT", "screenshot"},     {"GAME DVR", "record"}};
    pad_glyphs_load(&previews->overlay_glyphs, "");
    previews->overlay = PadExtras{};
    previews->overlay_choices = OverlayChoices{};
    PadExtra extra;
    extra.shape = which == DebugPreview::overlay_button ? PadExtraShape::button
                  : which == DebugPreview::overlay_list ? PadExtraShape::list : PadExtraShape::ring;
    extra.action.kind = PadExtraKind::hotkey;
    extra.action.id = ACTIONS[0][0];
    for (size_t a = 0; a < sizeof(ACTIONS) / sizeof(ACTIONS[0]); a++)
    {
        OverlayChoice choice;
        choice.id = ACTIONS[a][0];
        choice.label = ACTIONS[a][0];
        choice.glyph = ACTIONS[a][1];
        previews->overlay_choices.kinds[static_cast<int32_t>(PadExtraKind::hotkey)].push_back(choice);
        PadExtraAction action;
        action.kind = PadExtraKind::hotkey;
        action.id = choice.id;
        if (extra.shape != PadExtraShape::button)
        {
            extra.entries.push_back(action);
        }
    }
    previews->overlay.extras.push_back(extra);
    overlay_window_open(&previews->overlay_window, 0);
}

static void draw_overlay(DebugPreviews* previews, const DebugPreviewView* view, RetroUiFont* pixel_font, int32_t scale,
                         DebugPreviewActions* actions)
{
    if (view->shown == DebugPreview::overlay_button || view->shown == DebugPreview::overlay_menu)
    {
        OverlayWindowState state;
        state.strings = view->strings;
        state.choices = &previews->overlay_choices;
        state.glyphs = &previews->overlay_glyphs;
        overlay_window_draw(&previews->overlay_window, &previews->overlay, &state, pixel_font, scale, &actions->overlay);
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    TouchUi ui;
    ui.font = pixel_font;
    ui.scale = touch_ui_scale_for(io.DisplaySize.x, io.DisplaySize.y);
    ui.palette = *retro_ui_palette();
    std::vector<PadExtraFaces> faces;
    overlay_faces(&previews->overlay_choices, &previews->overlay, &faces);
    PadExtrasPlay play;
    play.plays[0].held = true;
    play.plays[0].entry = static_cast<int32_t>(SDL_GetTicks() / 800 % previews->overlay.extras[0].entries.size());
    touch_ui_begin_overlay(&ui, "##overlay_preview");
    pad_extras_draw(&ui, &previews->overlay, &faces, &previews->overlay_glyphs, &play, &view->pad_look);
    touch_ui_end_screen();
    actions->overlay_tapped = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
}

static void show_devices(DebugPreviews* previews)
{
    PortsWidget* widget = &previews->devices;
    *widget = PortsWidget{};
    PortsView* view = &widget->view;
    view->port_count = 4;
    view->chip_height = 18.0f;   // the touch size
    PortsViewChip keyboard = preview_chip(1, "KEYBOARD", false);
    keyboard.adds = true;
    keyboard.gui = true;       // GUI: the keyboard always drives (dimmed flag)
    keyboard.gui_dim = true;
    PortsViewChip phone = preview_chip(5, "PIXEL 8", false);
    phone.has_ping = true;
    phone.ping_known = true;
    phone.ping_ms = 24;
    // GUI's flag on every copy of the DualSense (in GUI); the XBOX PAD too.
    PortsViewChip dualsense = preview_chip(2, "DUALSENSE", true);
    dualsense.gui = true;
    PortsViewChip xbox = preview_chip(4, "XBOX PAD", false);
    xbox.gui = true;
    view->ports[0].chips.push_back(dualsense);
    view->ports[0].chips.push_back(keyboard);
    view->ports[1].chips.push_back(phone);
    view->ports[2].chips.push_back(dualsense);
    view->ports[2].chips.push_back(preview_chip(3, "SN30 PRO", true));
    view->ports[2].chips.push_back(xbox);
    view->ports[3].chips.push_back(preview_chip(3, "SN30 PRO", true));
    view->ports[3].chips.push_back(preview_chip(6, "DUALSENSE 2", false));
    widget->open = true;
    ports_view_open_board(view);
    ports_view_pick(view, 2, 2);
    view->gui_lit = true;      // touch's GUI button: the pick is in GUI, another one stays
    view->gui_usable = true;
    // The line a pad not in GUI gets when it presses a menu button.
    widget->gui_note_name = "DUALSENSE 2";
    widget->gui_note_ms = SDL_GetTicks() == 0 ? 1 : SDL_GetTicks();
}

// DEVICES and its link cable variants (the same board).
static bool is_devices(DebugPreview which)
{
    return which == DebugPreview::devices || which == DebugPreview::devices_link_start ||
           which == DebugPreview::devices_link_running;
}

// The link cable on DEVICES, its console cards' row: GBA 1 over PORT 1 (no
// chip), START over PORT 2 (`running`: GBA 2 runs there, STOP half held, and
// GBA 3 offers START over PORT 3; else GBA 3's START is dimmed), nothing over
// PORT 4 (DISABLED). The cursor on GBA 2's card.
static void show_devices_link(DebugPreviews* previews, bool running)
{
    PortsWidget* widget = &previews->devices;
    *widget = PortsWidget{};
    PortsView* view = &widget->view;
    view->port_count = 4;
    view->chip_height = 18.0f;   // the touch size
    PortsViewChip keyboard = preview_chip(1, "KEYBOARD", false);
    keyboard.adds = true;
    view->ports[0].chips.push_back(keyboard);
    view->ports[1].chips.push_back(preview_chip(3, "SN30 PRO", false));
    view->ports[2].chips.push_back(preview_chip(4, "DUALSENSE", false));
    ports_widget_set_console(widget, 0, PortsViewConsole::main, "GBA 1");
    ports_widget_set_console(widget, 1, running ? PortsViewConsole::owned : PortsViewConsole::start, "GBA 2");
    ports_widget_set_console(widget, 2, running ? PortsViewConsole::start : PortsViewConsole::waiting, "GBA 3");
    widget->console_held[1] = running ? 0.5f : 0.0f;
    widget->open = true;
    ports_view_open_board(view);
    ports_view_pick(view, 3, 1);
    ports_view_cursor_updown(view, -1);   // (UP from the chip: GBA 2's card)
}

static bool is_replace(DebugPreview which)
{
    return which == DebugPreview::dvr_replace;
}

// The NO / YES questions drawn on their own (RESET ALL, FORGET).
static bool is_question(DebugPreview which)
{
    return which == DebugPreview::core_options_reset_all || which == DebugPreview::net_forget;
}

static bool is_phone_dvr(DebugPreview which)
{
    return which == DebugPreview::phone_dvr || which == DebugPreview::phone_dvr_held;
}

// The DVR's phone panel, 27 s back, five pictures (not made: empty cards),
// another timeline leaving between the third and the fourth; `held`: FORK
// FROM HERE part of the way.
static void show_phone_dvr(DebugPreviews* previews, bool held)
{
    DvrView* view = &previews->phone_dvr;
    *view = DvrView{};
    const char* labels[5] = {"-0:40", "-0:35", "-0:30", "-0:25", "-0:20"};
    view->count = 5;
    view->selected = 2;
    view->between = 0.45f;
    view->touch = true;
    for (uint32_t i = 0; i < view->count; i++)
    {
        std::snprintf(view->thumbs[i].label, sizeof(view->thumbs[i].label), "%s", labels[i]);
        view->thumbs[i].after = i > view->selected;
    }
    view->timelines = true;
    view->fork_at = 2.8f;
    view->fork_fill = held ? 0.6f : 0.0f;
}

// CORE MANAGER's CAN'T BE USED: one fake file per reason the catalog gives
// (its words: host-libretro's peek and core_catalog's crash marker).
// One per reason (each in piccolo's words), then a newer version's reason
// (the catalog's text) and one with neither (NOT A USABLE CORE).
static const CoreUnusable PREVIEW_UNUSABLE[] = {
    {"longpath_libretro.so", "path too long", LibretroCoreError::path_too_long},
    {"running_libretro.so", "already loaded", LibretroCoreError::already_loaded},
    {"broken_libretro.so", "not a library", LibretroCoreError::cant_load},
    {"partial_libretro.so", "retro_run missing", LibretroCoreError::missing_symbol},
    {"future_libretro.so", "libretro API version 2, we support 1", LibretroCoreError::api_version},
    {"crashy_libretro.so", "crashed the app while it was being inspected", LibretroCoreError::crashed},
    {"newer_libretro.so", "a reason from a newer piccolo's cache", LibretroCoreError::unknown},
    {"silent_libretro.so", "", LibretroCoreError::unknown},
};

// Its list above: one core installed, one not (nothing on disk: both read
// as not installed, which is fine for a look).
static void show_cores(DebugPreviews* previews)
{
    previews->cores = {};
    previews->cores.open = true;
    previews->cores_updater.index.entries.clear();
    CoreIndexEntry entry;
    entry.name = "SameBoy";
    entry.file = "sameboy_libretro.so";
    entry.systems = "Game Boy|Game Boy Color";
    entry.version = "v1.0.5";
    entry.license = "MIT";
    previews->cores_updater.index.entries.push_back(entry);
    entry.name = "Snes9x";
    entry.file = "snes9x_libretro.so";
    entry.systems = "Super Nintendo";
    entry.version = "1.63";
    entry.license = "Non-commercial";
    entry.free = false;
    previews->cores_updater.index.entries.push_back(entry);
}

static bool is_guest(DebugPreview preview)
{
    return preview >= DebugPreview::remote_network_off && preview <= DebugPreview::remote_guests;
}

// ---------------------------------------------------------------------------
// State

// The refused card's reasons in turn: each one PAIR A DEVICE can be told
// (not the guest's, a guest never pairs), then round again.
static NetClientRefusal next_refusal(NetClientRefusal refusal)
{
    static const NetClientRefusal REASONS[] = {
        NetClientRefusal::refused,      NetClientRefusal::wrong_code,         NetClientRefusal::pairing_closed,
        NetClientRefusal::not_paired,   NetClientRefusal::unknown_host,       NetClientRefusal::connection,
        NetClientRefusal::host_offline, NetClientRefusal::beacon_unreachable, NetClientRefusal::no_route,
    };
    const size_t count = sizeof(REASONS) / sizeof(REASONS[0]);
    for (size_t i = 0; i < count; i++)
    {
        if (REASONS[i] == refusal)
        {
            return REASONS[(i + 1) % count];
        }
    }
    return REASONS[0];
}

// PAIR A DEVICE's notice, as the try leaves it (the library's clock is seconds).
static void show_try_notice(Pairing* pairing, NetPairNotice notice, NetClientRefusal refusal, uint64_t now_ms)
{
    pairing->try_.notice = notice;
    pairing->try_.refusal = refusal;
    pairing->try_.notice_at = static_cast<double>(now_ms) / 1000.0;
}

void debug_preview_show_card(DebugPreviews* previews, DebugCard card, uint64_t now_ms)
{
    switch (card)
    {
    case DebugCard::link_copied:
        previews->card_guest.copied_ms = now_ms;
        break;
    case DebugCard::pair_timed_out:
        show_try_notice(&previews->card_pairing, NetPairNotice::timed_out, NetClientRefusal::none, now_ms);
        break;
    case DebugCard::pair_failed:
        show_try_notice(&previews->card_pairing, NetPairNotice::failed, NetClientRefusal::none, now_ms);
        break;
    case DebugCard::pair_refused:
        previews->card_refusal = next_refusal(previews->card_refusal);
        show_try_notice(&previews->card_pairing, NetPairNotice::refused, previews->card_refusal, now_ms);
        break;
    case DebugCard::forget_here_only:
        previews->card_pairing.forget_notice_ms = now_ms;
        break;
    case DebugCard::pair_too_many:
        // The showing side's (a device typed too many wrong codes for ours).
        previews->card_pairing.offer.notice = NetPairNotice::too_many_wrong;
        previews->card_pairing.offer.notice_at = static_cast<double>(now_ms) / 1000.0;
        break;
    }
}

void debug_preview_request_card(DebugPreviews* previews, bool shown, uint64_t now_ms)
{
    if (shown == previews->request_card)
    {
        return;
    }
    previews->request_card = shown;
    PairWindow* window = &previews->card_pair;
    Pairing* pairing = &previews->card_pairing;
    window->open = false;
    net_pair_offer_refuse(&pairing->offer, nullptr);   // (no NetAccess: only the state)
    input_hold_reset(&window->accept_hold);
    if (shown)
    {
        pairing->offer.request = true;
        pairing->offer.request_since = static_cast<double>(now_ms) / 1000.0;   // the card slides in from now
        std::snprintf(pairing->offer.request_info.name, sizeof(pairing->offer.request_info.name), "%s", PREVIEW_DEVICE);
    }
}

void debug_preview_hold_request(DebugPreviews* previews, bool in_game, bool held, uint64_t now_ms)
{
    if (!previews->request_card)
    {
        return;
    }
    // The real hold, on the fake window: it "opens" it (only the fake
    // window's flag), which takes the card down.
    if (pair_window_hold_accept(&previews->card_pair, &previews->card_pairing, in_game, held, now_ms))
    {
        debug_preview_request_card(previews, false, now_ms);
    }
}

// PAIR at one step: two devices found on this network (one paired before),
// a code, a device asking.
static void show_pair(DebugPreviews* previews, DebugPreview which)
{
    NetShareLinkStatus* link = &previews->pair_link;
    *link = {};
    link->state = NetShareLinkState::idle;
    NetShareLinkFound found;
    found.name = PREVIEW_DEVICE;
    found.kind = NetAppKind::piccolo;
    found.offers = NET_CAPS_ALL;
    found.offers_known = true;
    net_address_from_text("192.168.1.20", 55420, &found.address);   // a pick is by address: each its own
    link->found.push_back(found);
    found.name = PREVIEW_DEVICE_PAIRED;
    found.paired = true;   // listed with PAIRED
    net_address_from_text("192.168.1.21", 55420, &found.address);
    link->found.push_back(found);
    link->paired.push_back(PREVIEW_DEVICE_PAIRED);

    PairWindow* window = &previews->pair;
    Pairing* pairing = &previews->pairing;
    *window = {};
    *pairing = {};
    window->open = true;
    window->select_mode = true;   // the tabs follow `mode`
    window->raise = true;         // over the debug window
    window->mode = which >= DebugPreview::pair_code_shown ? PairMode::code : PairMode::device;
    NetPairTry* attempt = &pairing->try_;
    NetPairOffer* offer = &pairing->offer;
    switch (which)
    {
    case DebugPreview::pair_device_list:
        pairing_pick(pairing, &link->found[0]);
        break;
    case DebugPreview::pair_device_paired:
        pairing_pick(pairing, &link->found[1]);   // PAIR greyed: ALREADY PAIRED
        break;
    case DebugPreview::pair_device_empty:
        link->found.clear();
        break;
    case DebugPreview::pair_device_refused:
        attempt->notice = NetPairNotice::refused;
        attempt->refusal = NetClientRefusal::host_offline;   // a long one: it wraps
        break;
    case DebugPreview::pair_device_type:
        attempt->step = NetPairStep::typing;
        std::snprintf(attempt->host.name, sizeof(attempt->host.name), "%s", PREVIEW_DEVICE);
        attempt->code_asked = true;   // its code is up: PAIR works once nine digits are in
        link->state = NetShareLinkState::connecting;
        std::snprintf(window->typed, sizeof(window->typed), "%s", "482");
        break;
    case DebugPreview::pair_device_internet:
        attempt->step = NetPairStep::typing;
        attempt->internet = true;
        window->enter_selected = true;
        break;
    case DebugPreview::pair_device_done:
        attempt->step = NetPairStep::done;
        std::snprintf(attempt->host.name, sizeof(attempt->host.name), "%s", PREVIEW_DEVICE);
        attempt->host.kind = NetAppKind::piccolo;
        attempt->host_signed = false;   // its UNSIGNED BUILD chip; FILE TRANSFER and SETTINGS not ticked
        attempt->host.uses = NET_CAP_SHARE | NET_CAP_SETTINGS;
        attempt->caps = NET_CAP_SHARE;
        attempt->newly_paired = true;
        pairing->ticks = 0;
        break;
    case DebugPreview::pair_code_shown:
    case DebugPreview::pair_code_no_internet:
        offer->shown = true;
        offer->shown_grants = 0;   // as the window opens: nothing ticked
        std::snprintf(offer->shown_code, sizeof(offer->shown_code), "%s", PREVIEW_CODE);
        break;
    case DebugPreview::pair_code_timed_out:
        pairing->shown_gone = NetPairNotice::timed_out;
        break;
    case DebugPreview::pair_code_request:
    case DebugPreview::pair_code_unsigned:
        offer->request = true;
        std::snprintf(offer->request_info.name, sizeof(offer->request_info.name), "%s", PREVIEW_DEVICE_PAIRED);
        offer->request_info.kind = NetAppKind::piccoletto;
        offer->request_signed = false;
        offer->request_info.uses = net_app_kind_uses(NetAppKind::piccoletto) | NET_CAP_SHARE;
        offer->request_grants = NET_CAP_GAMEPAD | NET_CAP_STREAM;   // the default ticks for an unsigned build
        std::snprintf(offer->request_code, sizeof(offer->request_code), "%s", PREVIEW_CODE);
        if (which == DebugPreview::pair_code_unsigned)
        {
            window->ask.cap = NET_CAP_SHARE;   // as if FILE TRANSFER was just ticked
            window->ask.name = offer->request_info.name;
            window->ask.target = 1;            // (pair_window.cpp's ASK_REQUEST)
        }
        break;
    case DebugPreview::pair_code_done:
        offer->done = true;
        pairing->done_name = PREVIEW_DEVICE;
        offer->done_info.kind = NetAppKind::piccolo;
        offer->done_signed = true;
        offer->done_here = NET_CAP_SHARE | NET_CAP_SETTINGS;
        offer->done_there = NET_CAP_SHARE;
        offer->done_there_known = true;
        break;
    case DebugPreview::pair_code_done_piccoletto:
        offer->done = true;
        pairing->done_name = PREVIEW_DEVICE_PAIRED;
        offer->done_info.kind = NetAppKind::piccoletto;
        offer->done_signed = false;   // its UNSIGNED BUILD chip, as PAIR A DEVICE's PAIRED screen shows it
        offer->done_here = NET_CAP_GAMEPAD | NET_CAP_STREAM;
        offer->done_there_known = false;   // a piccoletto never says: no PERMISSIONS GRANTED ON at all
        break;
    default:
        break;
    }
}

// REMOTE PLAY for a game, one PLAYER seat and two SPECTATOR seats; the link (or not).
static void show_guest(DebugPreviews* previews, DebugPreview which)
{
    previews->guest.open = true;
    GuestSession* session = &previews->guest_session;
    std::snprintf(session->title, sizeof(session->title), "%s (JAPAN, USA)", PREVIEW_GAME);
    session->players = 1;
    session->spectators = 2;
    session->live = which != DebugPreview::remote_no_link && which != DebugPreview::remote_network_off &&
                    which != DebugPreview::remote_no_internet;
    if (session->live)
    {
        std::snprintf(session->link_text, sizeof(session->link_text), "%s", PREVIEW_LINK);
    }
}

static bool is_quick(DebugPreview which)
{
    return which == DebugPreview::quick_menu || which == DebugPreview::quick_menu_states ||
           which == DebugPreview::quick_menu_unreadable || which == DebugPreview::quick_menu_remote ||
           which == DebugPreview::quick_menu_invite || which == DebugPreview::quick_menu_touch || which == DebugPreview::quick_menu_tabs ||
           which == DebugPreview::quick_menu_picture;
}

// QUICK MENU with a fake game's slots: the quick slot and 1, 3, 5 used (3
// saved last; 5 an older day), 4 unreadable, no pictures. UNDO SAVE: slot 1
// has an undo; UNDO LOAD is on. Each preview opens on its page.
static void show_quick(DebugPreviews* previews, DebugPreview which)
{
    QuickMenu* menu = &previews->quick;
    quick_menu_open(menu, 1);
    menu->refresh = false;   // nothing on disk to read: these slots stay
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    const SDL_Time day = static_cast<SDL_Time>(24) * 3600 * 1000000000;   // SDL_Time: nanoseconds
    const SDL_Time minute = static_cast<SDL_Time>(60) * 1000000000;
    const uint32_t used[4] = {QUICK_SLOT, 1, 3, 5};
    const SDL_Time when[4] = {now - 30 * minute, now - 2 * day, now - 5 * minute, now - 40 * day};
    for (uint32_t i = 0; i < 4; i++)
    {
        menu->slots[used[i]].used = true;
        menu->slots[used[i]].modified = when[i];
    }
    menu->slots[4].unreadable = true;
    menu->undo[1] = true;
    previews->quick_touch = which == DebugPreview::quick_menu_touch;
    menu->focus_tabs = which == DebugPreview::quick_menu_tabs;
    if (menu->focus_tabs)
    {
        menu->page = QuickMenuPage::options;   // the last one: a short window scrolls to it
    }
    if (which == DebugPreview::quick_menu_states)
    {
        menu->page = QuickMenuPage::states;
        menu->slot = 3;   // the slot saved last, as SAVE STATES opens
    }
    else if (which == DebugPreview::quick_menu_unreadable)
    {
        menu->page = QuickMenuPage::states;
        menu->slot = 4;
    }
    else if (which == DebugPreview::quick_menu_remote || which == DebugPreview::quick_menu_invite)
    {
        menu->page = QuickMenuPage::remote;
        menu->invite_tab = which == DebugPreview::quick_menu_invite;
        if (menu->invite_tab)
        {
            quick_menu_open_sub(menu, QuickMenuSub::invite);   // the panel's INVITE page (the window shows its tab)
        }
    }
    else if (which == DebugPreview::quick_menu_picture)
    {
        menu->page = QuickMenuPage::picture;
    }
}

// CORE OPTIONS' preview: a fake core's, in two sections.
static void preview_quick_options(DebugPreviewView* view)
{
    static char video_key[] = "video";
    static char video_label[] = "Video";
    static char sound_key[] = "sound";
    static char sound_label[] = "Sound";
    static char on[] = "ON";
    static char off[] = "OFF";
    static char* switch_values[] = {on, off};
    static char* no_labels[] = {nullptr, nullptr};
    static char names[4][32] = {"Show the overscan", "NTSC filter", "Widescreen", "Interpolation"};
    static char keys[4][16] = {"overscan", "ntsc", "wide", "interp"};
    static char info[] = "The lines an old TV hid behind its edges.";
    static LibretroOptionCategory categories[2];
    static LibretroOption options[4];
    static LibretroOptions all;
    static const CoreOptionsStore store;
    categories[0].key = video_key;
    categories[0].label = video_label;
    categories[1].key = sound_key;
    categories[1].label = sound_label;
    for (uint32_t i = 0; i < 4; i++)
    {
        options[i].key = keys[i];
        options[i].label = names[i];
        options[i].info = info;
        options[i].category_key = i < 3 ? video_key : sound_key;
        options[i].values = switch_values;
        options[i].value_labels = no_labels;
        options[i].value_count = 2;
    }
    all.options = options;
    all.count = 4;
    all.categories = categories;
    all.category_count = 2;
    view->quick_config.strings = view->quick.strings;
    view->quick_config.options.strings = view->quick.strings;
    view->quick_config.options.options = &all;
    view->quick_config.options.store = &store;
    view->quick_config.options.running_core = PREVIEW_CORE;
    // PICTURE: its settings, a preset for this game.
    static Settings settings;
    if (settings.descriptors == nullptr)
    {
        settings_init(&settings, piccolo_settings_table(), piccolo_settings_count());
        settings_set_context(&settings, PREVIEW_CORE, PREVIEW_GAME, "Super Nintendo");
        settings_set(&settings, SettingLayer::game, PICCOLO_VIDEO_SHADER_PRESET, "crt/crt-easymode.slangp");
    }
    static SettingLayer scope = SettingLayer::game;   // the preview's own SCOPE (the app's isn't touched)
    view->quick_config.settings = &settings;
    view->quick_config.scope = &scope;
    view->quick_config.core_name = PREVIEW_CORE;
    view->quick_config.game_name = PREVIEW_GAME;
    view->quick_config.shaders_available = true;
    static std::vector<ShaderParam> params;
    static const std::string shader = "crt/crt-easymode";
    if (params.empty())
    {
        params = {
            {"MASK_STRENGTH", "Mask Strength", 0.3f, 0.0f, 1.0f, 0.01f},
            {"SCANLINE", "Scanline Strength", 1.0f, 0.0f, 1.0f, 0.05f},
            {"GAMMA_INPUT", "Gamma Input", 2.0f, 0.1f, 5.0f, 0.1f},
            {"GAMMA_OUTPUT", "Gamma Output", 1.8f, 0.1f, 5.0f, 0.1f},
            {"BRIGHT_BOOST", "Brightness Boost", 1.2f, 1.0f, 2.0f, 0.01f},
            {"MASK_DOT_WIDTH", "Mask Dot Width", 1.0f, 1.0f, 100.0f, 1.0f},
        };
    }
    view->quick.params = &params;
    view->params.strings = view->quick.strings;
    view->params.params = &params;
    view->params.shader = &shader;
    view->params.scope = scope;
    view->params.has_core = true;
    view->params.has_folder = true;
    view->params.has_game = true;
    view->quick.config = &view->quick_config;
}

// REMOTE PLAY's preview: PAIRING with two devices, INVITE with a live link, a player on port 2 and a spectator.
static void preview_quick_remote(DebugPreviewView* view, const DebugPreviews* previews)
{
    QuickMenuState* state = &view->quick;
    static GuestSession session;
    session.live = true;
    std::snprintf(session.link_text, sizeof(session.link_text), "%s", "https://beacon.get-piccolo.app/join/K3X9Q2");
    state->session = &session;
    state->guest.strings = state->strings;
    state->guest.network = true;
    state->guest.network_enabled = true;
    state->guest.game = true;
    state->guest.internet = true;
    state->guest.guests[0].present = true;
    std::snprintf(state->guest.guests[0].name, sizeof(state->guest.guests[0].name), "%s", "KITCHEN PC");
    state->guest.guests[0].port = 1;
    state->guest.guests[1].present = true;
    std::snprintf(state->guest.guests[1].name, sizeof(state->guest.guests[1].name), "%s", "PHONE");
    state->guest.guests[1].port = INPUT_NO_PORT;
    static NetWindowState net;
    if (net.devices.empty())
    {
        NetWindowDevice device;
        device.record.name = "PIXEL 8";
        device.record.kind = NetAppKind::piccoletto;
        device.record.signed_build = true;
        device.record.grants = NET_CAP_GAMEPAD | NET_CAP_STREAM;
        device.connected = true;
        net.devices.push_back(device);
        device.record.name = "STEAM DECK";
        device.record.key[0] = 1;
        device.connected = false;
        device.online = 0;
        net.devices.push_back(device);
        // A piccolo with a long old name ("(piccolo)" kept), granted only
        // SETTINGS here and nothing known there: all four boxes, two greyed.
        device.record.name = "PC-ANDRES3 (piccolo)";
        device.record.kind = NetAppKind::piccolo;
        device.record.key[0] = 2;
        device.record.signed_build = false;
        device.record.grants = NET_CAP_SETTINGS;
        device.record.granted = 0;
        net.devices.push_back(device);
    }
    net.offers = NET_CAPS_ALL;
    state->net = &net;
    state->pair = &view->pair;
    state->pair_window = &previews->pair;
    state->pairing = &previews->pairing;
}

// --- FILE MANAGER's previews --------------------------------------------------

static bool is_file_manager(DebugPreview which)
{
    return which == DebugPreview::file_manager || which == DebugPreview::file_manager_denied ||
           which == DebugPreview::file_manager_delete || which == DebugPreview::file_manager_rename ||
           which == DebugPreview::file_manager_new_folder || which == DebugPreview::file_manager_actions;
}

static NetShareEntry preview_entry(NetShareKind kind, const char* name, uint64_t size)
{
    NetShareEntry entry;
    entry.kind = kind;
    entry.name = name;
    entry.size = size;
    entry.mtime = 1764000000;
    return entry;
}

static void preview_picks(SharePane* pane, int32_t first, int32_t second)
{
    pane->picked.assign(pane->entries.size(), 0);
    pane->picked[static_cast<size_t>(first)] = 1;
    if (second >= 0)
    {
        pane->picked[static_cast<size_t>(second)] = 1;
    }
    pane->selected = first;
}

// The mockup's folders (piccolo-agents notes/piccolo-files/mockup): ROMS/gba
// on the left, ROMS 2/gba on the right, Metroid Fusion with a save and two
// states. Nothing is listed from disk: the panes are never stale.
static void show_file_manager(DebugPreviews* previews, DebugPreview which)
{
    constexpr uint64_t MIB = 1024 * 1024;
    previews->file_manager = FileManagerWindow();
    previews->file_manager.open = true;
    previews->file_link = NetShareLinkStatus();
    previews->file_line = ShareTransferLine();
    ShareBrowser* browser = &previews->file_browser;
    *browser = ShareBrowser();
    browser->local_roots.push_back(preview_entry(NetShareKind::games, "ROMS", 0));
    browser->local_roots.push_back(preview_entry(NetShareKind::games, "ROMS 2", 0));
    browser->local_roots.push_back(preview_entry(NetShareKind::saves, "SAVES", 0));
    browser->local_roots.push_back(preview_entry(NetShareKind::states, "STATES", 0));
    browser->remote_roots = browser->local_roots;
    browser->right_here = true;
    browser->same_stale = false;
    browser->local.path = "ROMS/gba";
    browser->local.stale = false;
    browser->local.entries.push_back(preview_entry(NetShareKind::folder, "hacks", 0));
    browser->local.entries.push_back(preview_entry(NetShareKind::file, "Advance Wars.gba", 8 * MIB));
    browser->local.entries.push_back(preview_entry(NetShareKind::file, "Golden Sun.gba", 16 * MIB));
    browser->local.entries.push_back(preview_entry(NetShareKind::file, "Metroid Fusion.gba", 8 * MIB));
    browser->remote.path = "ROMS 2/gba";
    browser->remote.stale = false;
    browser->remote.entries.push_back(preview_entry(NetShareKind::file, "Mother 3.gba", 32 * MIB));
    browser->remote.picked.assign(1, 0);
    ShareCompanions* companions = &browser->companions;
    companions->game = "ROMS/gba/Metroid Fusion.gba";
    companions->stem = "Metroid Fusion";
    const char* files[] = {"SAVES/mGBA/Metroid Fusion.srm", "STATES/mGBA/Metroid Fusion.state1",
                           "STATES/mGBA/Metroid Fusion.state2"};
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
    {
        ShareCompanion companion;
        companion.path = files[i];
        companions->files.push_back(companion);
    }
    companions->saves = 1;
    companions->states = 2;
    preview_picks(&browser->local, 3,
                  which == DebugPreview::file_manager || which == DebugPreview::file_manager_actions ? 2 : -1);

    if (which == DebugPreview::file_manager_denied)
    {
        // OFFICE PC, paired, online, whose last word was GAMEPAD only.
        browser->right_here = false;
        browser->remote = SharePane();
        NetShareLinkStatus* link = &previews->file_link;
        link->state = NetShareLinkState::idle;
        NetTrustedDevice office;
        std::memset(office.key, 0x42, sizeof(office.key));
        office.name = "OFFICE PC";
        office.granted = NET_CAP_GAMEPAD;
        link->paired.push_back(office.name);
        link->paired_devices.push_back(office);
        link->paired_online.push_back(1);
        previews->file_manager.pick = device_pick_paired(link, 0);
    }
    else if (which == DebugPreview::file_manager_delete)
    {
        const char* gone[] = {"ROMS/gba/Metroid Fusion.gba", files[0], files[1], files[2]};
        for (size_t i = 0; i < sizeof(gone) / sizeof(gone[0]); i++)
        {
            ShareOp op;
            op.kind = LocalOpKind::remove;
            op.path = gone[i];
            browser->delete_asked.push_back(op);
        }
    }
    else if (which == DebugPreview::file_manager_rename)
    {
        previews->file_manager.name_mode = FileManagerNameMode::rename;
        std::snprintf(previews->file_manager.name, sizeof(previews->file_manager.name), "Metroid Fusion (USA).gba");
        previews->file_manager.name_focus = true;
    }
    else if (which == DebugPreview::file_manager_new_folder)
    {
        previews->file_manager.name_mode = FileManagerNameMode::new_folder;
        previews->file_manager.name_focus = true;
    }
    else if (which == DebugPreview::file_manager_actions)
    {
        previews->file_manager.actions_open = true;   // two games marked (preview_picks)
    }
}

static bool is_map(DebugPreview which)
{
    return which >= DebugPreview::map_waiting && which <= DebugPreview::map_question;
}

static bool is_image(DebugPreview which)
{
    return which == DebugPreview::image_settings || which == DebugPreview::image_settings_off;
}

bool debug_preview_shows_image(const DebugPreviews* previews)
{
    return is_image(previews->shown);
}

bool debug_preview_shows_panel(const DebugPreviews* previews)
{
    return is_image(previews->shown) || previews->shown == DebugPreview::shader_params;
}

static bool is_load(DebugPreview which)
{
    return which >= DebugPreview::load_game && which <= DebugPreview::choose_folder_places;
}

// STEP 2 asking for the left button; the bottom and right ones taken (b0, b1).
static void show_map(DebugPreviews* previews, DebugPreview which)
{
    MapWindow* window = &previews->map;
    window->name = "8BITDO SN30 PRO";
    window->take_focus = true;
    window->stage = which == DebugPreview::map_question ? MapStage::extras_guide : MapStage::mapping;
    window->page_started_ms = SDL_GetTicks();
    window->drawn_stage = window->stage;
    InputSdlMapper* mapper = &window->mapper;
    mapper->active = true;
    mapper->role_count = 1;
    mapper->wanted[static_cast<uint32_t>(InputMapControl::south)] = true;
    mapper->wanted[static_cast<uint32_t>(InputMapControl::east)] = true;
    mapper->wanted[static_cast<uint32_t>(InputMapControl::west)] = true;
    mapper->elements[static_cast<uint32_t>(InputMapControl::south)] = "b0";
    mapper->elements[static_cast<uint32_t>(InputMapControl::east)] = "b1";
    mapper->step = static_cast<uint32_t>(InputMapControl::west);
    if (which == DebugPreview::map_role)
    {
        mapper->role_count = MAP_RESULT_ROLE_COUNT;
        mapper->step = INPUT_MAP_CONTROL_COUNT + MAP_RESULT_ROLE_COUNT - 1;   // HOTKEY ENABLE, the last
        window->interface_intro_done = true;
    }
    if (which == DebugPreview::map_taken)
    {
        mapper->taken_by = static_cast<int32_t>(InputMapControl::east);
        mapper->taken = "b1";
    }
}

static void add_core(CoreCatalog* catalog, const char* name, const char* version, const char* extensions, bool alone)
{
    LibretroCoreInfo* info = &catalog->entries[catalog->count].info;
    *info = LibretroCoreInfo{};
    info->usable = true;
    info->supports_no_game = alone;
    std::snprintf(info->name, sizeof(info->name), "%s", name);
    std::snprintf(info->version, sizeof(info->version), "%s", version);
    std::snprintf(info->extensions, sizeof(info->extensions), "%s", extensions);
    catalog->count++;
}

// A fake folder, a zip in it picked; nothing is read from disk.
static void show_load(DebugPreviews* previews, DebugPreview which)
{
    CoreCatalog* catalog = &previews->load_catalog;
    catalog->count = 0;
    add_core(catalog, "Gambatte", "v0.5.0", "gb|gbc", false);
    add_core(catalog, "mGBA", "0.11", "gb|gbc|gba", false);
    add_core(catalog, "SameBoy", "1.0", "gb|gbc", false);
    add_core(catalog, "2048", "v1.0", "2048", true);
    add_core(catalog, "Mr.Boom", "5.2", "mrboom", true);
    add_core(catalog, "FinalBurn Neo", "v1.0.0.03", "zip|7z", false);
    add_core(catalog, "piccobots", "0.3", "bots", true);
    add_core(catalog, "DOSBox-pure", "0.9.9", "zip|dosz|exe|com|bat", true);   // starts alone and loads games
    FilePicker* picker = &previews->load;
    *picker = FilePicker{};
    file_picker_on_page(picker);
    picker->open = true;
    picker->listing_stale = false;
    std::snprintf(picker->directory, sizeof(picker->directory), "/roms");
    const char* folders[] = {"demos", "homebrew"};
    const char* files[] = {"2048.gb", "adjustris.gb", "compo.zip", "libbet.zip", "tobu tobu girl deluxe (world).gbc", "ucity.gbc"};
    for (uint32_t i = 0; i < 2; i++)
    {
        picker->folders.push_back(folders[i]);
        picker->shown_folders.push_back(i);
    }
    for (uint32_t i = 0; i < 6; i++)
    {
        picker->files.push_back(files[i]);
        picker->shown_files.push_back(i);
    }
    picker->game_folders.push_back("/roms");
    picker->selected_file = 3;
    picker->archive_readable = true;
    picker->peek_loadable = 1;
    picker->peek_single = "libbet.gb";
    if (which == DebugPreview::choose_folder || which == DebugPreview::choose_folder_places)
    {
        picker->mode = FilePickerMode::folder;
        picker->files.clear();
        picker->shown_files.clear();
        picker->selected_file = -1;
        std::snprintf(picker->directory, sizeof(picker->directory), "/storage/emulated/0/piccolo/games");
        picker->game_folders[0] = picker->directory;
        picker->volumes = {"/storage/emulated/0", "/storage/3E1A-0F42"};
        picker->page = which == DebugPreview::choose_folder ? FilePickerPage::files : FilePickerPage::places;
    }
    if (which == DebugPreview::load_game_long)
    {
        picker->selected_file = 4;
    }
    if (which == DebugPreview::load_game_cores)
    {
        picker->page = FilePickerPage::cores;
        picker->cores = {0, 1, 2};
        picker->core_file = "libbet.zip#libbet.gb";
    }
    else if (which == DebugPreview::load_game_archive)
    {
        picker->page = FilePickerPage::cores;
        picker->cores = {5};
        picker->core_file = "compo.zip";
        picker->browse_offered = true;
    }
    else if (which == DebugPreview::load_game_standalone)
    {
        picker->page = FilePickerPage::standalone;
        picker->cores = {3, 4, 6};
    }
    else if (which == DebugPreview::start_core)
    {
        // The desktop's window, not a page: the cores that start alone, the first selected.
        picker->on_page = false;
        picker->mode = FilePickerMode::start_core;
        picker->cores = {3, 4, 6, 7};
        picker->core_index = 3;
    }
    else if (which == DebugPreview::load_game_locked)
    {
        // START A DIFFERENT GAME for GBA 2: the game's core (mGBA), read-only.
        picker->core_index = 1;
        picker->core_locked = true;
        picker->title = "LOAD GAME \xC2\xB7 GAME BOY ADVANCE 2";
    }
}

void debug_preview_show(DebugPreviews* previews, DebugPreview which)
{
    continue_order_reset(&previews->phone_order, sizeof(PREVIEW_GAMES) / sizeof(PREVIEW_GAMES[0]));
    previews->image_open = is_image(which);
    previews->image = AdjustPanel{};
    previews->params = ParamsWindow{};
    previews->params.open = which == DebugPreview::shader_params;
    debug_preview_end(previews);
    previews->shown = which;
    if (is_pair(which))
    {
        show_pair(previews, which);
    }
    else if (is_guest(which))
    {
        show_guest(previews, which);
    }
    else if (which == DebugPreview::about)
    {
        previews->about.open = true;
    }
    else if (which == DebugPreview::screen_manager)
    {
        previews->screen_mode = ScreenLayoutMode::automatic;
        previews->screen_opening = true;
    }
    else if (which == DebugPreview::link_cable)
    {
        previews->link_opening = true;
        previews->link_count = 2;
        previews->link_game = 0;
        previews->link_copy = false;
    }
    else if (is_quick(which))
    {
        show_quick(previews, which);
    }
    else if (is_phone_dvr(which))
    {
        show_phone_dvr(previews, which == DebugPreview::phone_dvr_held);
    }
    else if (is_phone(which))
    {
        // The one panel's level.
        PanelLevel level = which == DebugPreview::phone_tools      ? PanelLevel::tools
                           : which == DebugPreview::phone_settings ? PanelLevel::settings
                                                                   : PanelLevel::main_menu;
        mobile_home_show_level(&previews->phone, level);
    }
    else if (is_overlay(which))
    {
        show_overlay(previews, which);
    }
    else if (which == DebugPreview::devices)
    {
        show_devices(previews);
    }
    else if (which == DebugPreview::devices_link_start || which == DebugPreview::devices_link_running)
    {
        show_devices_link(previews, which == DebugPreview::devices_link_running);
    }
    else if (which == DebugPreview::cores_unusable)
    {
        show_cores(previews);
    }
    else if (is_file_manager(which))
    {
        show_file_manager(previews, which);
    }
    else if (is_map(which))
    {
        show_map(previews, which);
    }
    else if (is_load(which))
    {
        show_load(previews, which);
    }
}

void debug_preview_end(DebugPreviews* previews)
{
    previews->shown = DebugPreview::none;
    previews->pair = {};
    previews->pairing = {};
    previews->about = {};
    previews->guest = {};
    previews->guest_session = {};
    previews->quick = {};
    previews->phone = {};
    previews->devices.open = false;
    previews->cores.open = false;
    previews->map = MapWindow{};
    previews->load = FilePicker{};
    previews->file_manager = FileManagerWindow();
    previews->file_browser = ShareBrowser();
}

bool debug_preview_shows_quick(const DebugPreviews* previews)
{
    return is_quick(previews->shown);
}

bool debug_preview_shown(const DebugPreviews* previews)
{
    return previews->shown != DebugPreview::none;
}

bool debug_preview_covers_screen(const DebugPreviews* previews)
{
    return is_phone(previews->shown) || is_phone_dvr(previews->shown) || previews->shown == DebugPreview::loading;
}

void debug_preview_update(DebugPreviews* previews, bool pair_open, bool about_open, bool guest_open, bool quick_open,
                          bool settings_error_open, bool devices_open, bool dvr_open, bool cores_open,
                          bool file_manager_open, bool link_cable_open, bool screen_manager_open)
{
    DebugPreview shown = previews->shown;
    if ((pair_open && is_pair(shown)) || (about_open && shown == DebugPreview::about) ||
        (link_cable_open && shown == DebugPreview::link_cable) ||
        (screen_manager_open && shown == DebugPreview::screen_manager) ||
        (file_manager_open && is_file_manager(shown)) ||
        (guest_open && is_guest(shown)) || (quick_open && is_quick(shown)) ||
        (settings_error_open && shown == DebugPreview::settings_error) ||
        (devices_open && is_devices(shown)) || (dvr_open && is_phone_dvr(shown)) ||
        (cores_open && shown == DebugPreview::cores_unusable))
    {
        debug_preview_end(previews);
    }
}

// REMOTE PLAY's guests: one plays on port 2, one watches (no port).
static void guest_state(GuestWindowState* state, const Localization* strings, DebugPreview shown)
{
    *state = {};
    state->strings = strings;
    state->network = shown != DebugPreview::remote_network_off;
    state->network_enabled = state->network;
    state->game = true;
    state->internet = state->network && shown != DebugPreview::remote_no_internet;
    state->clipboard = shown != DebugPreview::remote_no_clipboard;
    if (shown != DebugPreview::remote_guests)
    {
        return;
    }
    GuestWindowGuest* player = &state->guests[0];
    player->present = true;
    std::snprintf(player->name, sizeof(player->name), "%s", "KITCHEN PC");
    player->port = 1;
    player->ping_known = true;
    player->round_trip_ms = 24;
    player->key[0] = 1;
    GuestWindowGuest* spectator = &state->guests[1];
    spectator->present = true;
    std::snprintf(spectator->name, sizeof(spectator->name), "%s", "PHONE");
    spectator->port = INPUT_NO_PORT;
    spectator->ping_known = true;
    spectator->round_trip_ms = 61;
    spectator->key[0] = 2;
}

// CORE MANAGER with a downloader (its list drawn), every SHOW switch on (the
// non-free core listed), the fake unusable files.
static void cores_state(CoresWindowState* state, const DebugPreviews* previews, const Localization* strings)
{
    CoresWindowState fresh;   // (GCC won't take `= {}` for it: the array of structs with defaults)
    *state = fresh;
    state->strings = strings;
    state->updater = &previews->cores_updater;
    state->available = true;
    state->show.non_free = true;
    state->show.legacy = true;
    state->show.experimental = true;
    int32_t count = static_cast<int32_t>(sizeof(PREVIEW_UNUSABLE) / sizeof(PREVIEW_UNUSABLE[0]));
    for (int32_t i = 0; i < count; i++)
    {
        state->unusable[i] = PREVIEW_UNUSABLE[i];
    }
    state->unusable_count = count;
}

// Two fake DS screens (4:3), laid out in the window as SCREEN MANAGER's
// preview picked (AUTO for the labels'), with their labels.
static void preview_screens(DebugPreviewView* view, const DebugPreviews* previews, const Localization* strings)
{
    const ImGuiIO& io = ImGui::GetIO();
    ScreenLayoutInput input = {};
    input.area.width = io.DisplaySize.x;
    input.area.height = io.DisplaySize.y;
    input.view_count = 2;
    input.aspect[0] = 4.0f / 3.0f;
    input.aspect[1] = 4.0f / 3.0f;
    input.mode = previews->shown == DebugPreview::screen_manager ? previews->screen_mode : ScreenLayoutMode::automatic;
    ScreenLayoutResult result = {};
    screen_layout_compute(&input, &result);
    ScreenLabelsView* labels = &view->screen_labels;
    *labels = {};
    labels->count = 2;
    for (uint32_t i = 0; i < 2; i++)
    {
        view->screen_rects[i] = result.shown[i] ? result.rect[i] : ScreenRect{};
        labels->rect[i] = view->screen_rects[i];
        labels->view_alpha[i] = result.shown[i] ? 1.0f : 0.0f;
        std::snprintf(labels->name[i], sizeof(labels->name[i]), "%s", piccolo_text(strings, i == 0 ? Str::view_top : Str::view_bottom));
    }
    labels->alpha = 1.0f;
    labels->touch = 1;
    std::snprintf(labels->touch_text, sizeof(labels->touch_text), "%s", piccolo_text(strings, Str::view_touch));
    labels->touch_alpha = 1.0f;
    ScreenManagerWindowState* state = &view->screen_manager;
    *state = {};
    state->strings = strings;
    state->preview = true;
    state->mode = previews->screen_mode;
    state->view_count = 2;
    state->aspect[0] = 4.0f / 3.0f;
    state->aspect[1] = 4.0f / 3.0f;
    state->screen_aspect = io.DisplaySize.y > 0.0f ? io.DisplaySize.x / io.DisplaySize.y : 16.0f / 9.0f;
    std::snprintf(state->switch_keys, sizeof(state->switch_keys), "PG UP / PG DN");
    state->headless = true;   // EXPERIMENTAL FEATURES' HEADLESS card (pressing it here does nothing)
    state->now_ms = SDL_GetTicks();
    view->screen_opening = previews->screen_opening;
}

// LINK CABLE with fake data (the mockup's first widget): a GBA game, 2
// picked, GBA 1 has a save and GBA 2 one of its own (COPY's warning).
static void preview_link_cable(DebugPreviewView* view, const DebugPreviews* previews, const Localization* strings)
{
    LinkCableWindowState* state = &view->link_cable;
    *state = {};
    state->strings = strings;
    std::snprintf(state->long_name, sizeof(state->long_name), "GAME BOY ADVANCE");
    for (uint32_t n = 1; n <= LINK_CABLE_CONSOLES; n++)
    {
        std::snprintf(state->names[n], sizeof(state->names[n]), "GBA %u", n);
    }
    std::snprintf(state->game_name, sizeof(state->game_name), "PICCOBOTS");
    std::snprintf(state->lead, sizeof(state->lead), "%s", piccolo_text(strings, Str::link_cable_lead));
    state->running = 1;
    state->most = 4;
    state->copy_offered = true;
    state->own_save[2] = true;
    state->asked = true;
    state->count = previews->link_count;
    state->game = previews->link_game;
    state->copy = previews->link_copy;
    state->preview = true;
    state->now_ms = SDL_GetTicks();
    view->link_opening = previews->link_opening;
}

// The fake screens: black, a grey band across each, and their labels.
static void draw_screens(const DebugPreviewView* view, RetroUiFont* pixel_font, int32_t scale)
{
    retro_ui_begin_layer("##preview_screens", pixel_font, scale, false);
    for (uint32_t i = 0; i < 2; i++)
    {
        const ScreenRect* rect = &view->screen_rects[i];
        if (rect->width > 0.0f)
        {
            retro_ui_layer_rect(rect->x, rect->y, rect->width, rect->height, 0xFF101018u);
            retro_ui_layer_rect(rect->x, rect->y + rect->height * 0.4f, rect->width, rect->height * 0.2f, i == 0 ? 0xFF3A4A6Au : 0xFF4A6A3Au);
        }
    }
    retro_ui_end_layer();
    screen_labels_draw(&view->screen_labels, pixel_font, scale);
}

void debug_preview_state(DebugPreviewView* view, const DebugPreviews* previews, const Localization* strings,
                         const char* version, const RetroUiMenu* menus, int32_t menu_count, bool phone_ui,
                         bool phone_upright, const OnscreenPadState* pad)
{
    if (previews->shown == DebugPreview::menu_button || is_overlay(previews->shown))
    {
        view->pad_look = pad->look;
    }
    if (previews->shown == DebugPreview::loading)
    {
        // 120 files over 3 s, then 2 s of not knowing (the cores), again and again.
        uint64_t now_ms = SDL_GetTicks();
        uint64_t at = now_ms % 5000;
        int32_t total = at < 3000 ? 120 : 0;
        int32_t done = at < 3000 ? static_cast<int32_t>(at * 120 / 3000) : 0;
        loading_screen_state(strings, done, total, now_ms, &view->loading);
    }
    if (previews->shown == DebugPreview::rotate)
    {
        view->rotate_now_ms = SDL_GetTicks();
        hud_chip_show(&view->rotate, view->rotate_now_ms, 0);   // until tapped or Escape: no fading here
    }
    if (is_devices(previews->shown))
    {
        ports_widget_state(&view->devices, strings, false, phone_upright, phone_ui, SDL_GetTicks());
    }
    view->shown = previews->shown;
    view->strings = strings;
    if (is_phone_dvr(previews->shown))
    {
        DvrViewText* text = &view->dvr_text;
        std::snprintf(view->dvr_words[0], sizeof(view->dvr_words[0]), piccolo_text(strings, Str::dvr_recorded), "4:12");
        text->title = piccolo_text(strings, Str::dvr_title);
        text->state = piccolo_text(strings, Str::dvr_state_paused);
        text->mode = piccolo_text(strings, Str::dvr_mode_scrub);
        text->readout = "-0:27.8";
        text->recorded = view->dvr_words[0];
        text->timeline = piccolo_text(strings, Str::dvr_current);
        text->fork_tag = piccolo_text(strings, Str::dvr_tag_previous);
        text->legend = piccolo_text(strings, Str::dvr_legend);
        DvrView* dvr = &view->dvr_view;
        *dvr = previews->phone_dvr;
        dvr->legend_touch = true;
        dvr->legend_moves[0].label = "\xE2\x97\x80";   // ◀
        dvr->legend_moves[1].label = piccolo_text(strings, Str::dvr_jump_back);
        dvr->legend_moves[2].label = piccolo_text(strings, Str::dvr_jump_forward);
        dvr->legend_moves[3].label = "\xE2\x96\xB6";   // ▶
        dvr->legend_moves[4].label = piccolo_text(strings, Str::dvr_to_previous);
        dvr->legend_moves[4].action = DvrViewAction::switch_timeline;
        dvr->legend_move_count = 5;
        dvr->legend_holds[0] = {.key = "", .label = piccolo_text(strings, Str::dvr_watch), .hold = true, .action = DvrViewAction::watch};
        dvr->legend_holds[1] = {.key = "", .label = piccolo_text(strings, Str::dvr_fork_here), .hold = true,
                                .fill = dvr->fork_fill, .action = DvrViewAction::fork_here};
        dvr->legend_holds[2] = {.key = "", .label = piccolo_text(strings, Str::dvr_resume_game), .hold = true,
                                .action = DvrViewAction::resume_game};
    }
    if (is_phone(previews->shown))
    {
        MobileHomeState* phone = &view->phone;
        phone->strings = strings;
        bool over_game = previews->shown == DebugPreview::phone_menu || previews->shown == DebugPreview::phone_tools ||
                         previews->shown == DebugPreview::phone_settings;
        bool games = previews->shown == DebugPreview::phone_home || previews->shown == DebugPreview::phone_panel_home;
        phone->home_shown = !over_game;
        phone->menu_in_game = over_game;
        phone->menu_shown = over_game || previews->shown == DebugPreview::phone_panel_home;
        phone->panel_back = over_game;   // as if the QUICK MENU were under it
        phone->games = games ? PREVIEW_GAMES : nullptr;
        phone->game_count = games
                                ? static_cast<int32_t>(sizeof(PREVIEW_GAMES) / sizeof(PREVIEW_GAMES[0]))
                                : 0;
        if (phone->game_count > 0)
        {
            // The last one has no state: START and why. The second's save is newer: RESUME, held.
            uint32_t game = previews->phone_order[0];
            bool start = game + 1 == static_cast<uint32_t>(phone->game_count);
            ContinueViewCard* card = &view->phone_card;
            card->game = PREVIEW_GAMES[game].name;
            card->core = PREVIEW_GAMES[game].core;
            bool newer = game == 1;
            card->reason = start ? piccolo_text(strings, Str::continue_why_off) : "";
            if (newer)
            {
                std::snprintf(view->phone_reason, sizeof(view->phone_reason), "%s",
                              piccolo_text(strings, Str::continue_why_newer_save));   // (RESUME's ring says it's held)
                card->reason = view->phone_reason;
            }
            card->first_hold_seconds = newer ? static_cast<float>(INPUT_LONG_PRESS_MS) / 1000.0f : 0.0f;
            card->first_label = piccolo_text(strings, start ? Str::continue_start : Str::continue_resume);
            card->second_label = start ? "" : piccolo_text(strings, Str::continue_restart);
            card->first = start ? ContinueViewButton::start : ContinueViewButton::resume;
            card->second = start ? ContinueViewButton::none : ContinueViewButton::start;
            phone->order = previews->phone_order.data();
            phone->card = card;
            phone->keys = true;
            phone->front = true;
        }
        phone->menus = menus;
        phone->menu_count = menu_count;
    }
    if (is_pair(previews->shown))
    {
        // The network runs (GENERATE PAIRING CODE works), the beacon too,
        // but in the previews of their absence.
        const NetShareLinkStatus* link = previews->shown == DebugPreview::pair_device_no_network ? nullptr : &previews->pair_link;
        bool network = previews->shown != DebugPreview::pair_code_network_off;
        bool internet = previews->shown != DebugPreview::pair_code_no_internet;
        pair_window_state(&view->pair, strings, link, network, network, NET_DEFAULT_PORT, internet,
                          previews->devices_unreadable);
    }
    else if (is_guest(previews->shown))
    {
        guest_state(&view->guest, strings, previews->shown);
    }
    else if (previews->shown == DebugPreview::about)
    {
        about_window_state(&view->about, strings, version);
    }
    else if (previews->shown == DebugPreview::link_cable)
    {
        preview_link_cable(view, previews, strings);
    }
    else if (previews->shown == DebugPreview::screen_manager || previews->shown == DebugPreview::screen_labels)
    {
        preview_screens(view, previews, strings);
    }
    else if (previews->shown == DebugPreview::settings_error)
    {
        settings_error_window_state(&view->settings_error, strings);
        view->settings_error.files = "piccolo.cfg, input.cfg";   // a fake list
    }
    else if (previews->shown == DebugPreview::safe_start)
    {
        safe_start_window_state(&view->safe_start, strings, PREVIEW_CORE, false);
    }
    else if (previews->shown == DebugPreview::shader_check)
    {
        view->shader_text.title = piccolo_text(strings, Str::shader_slow_title);
        view->shader_text.speed = piccolo_text(strings, Str::shader_slow_text);
        view->shader_text.question = piccolo_text(strings, Str::shader_slow_question);
        view->shader_text.keep = piccolo_text(strings, Str::shader_slow_keep);
        view->shader_text.revert = piccolo_text(strings, Str::shader_slow_revert_n);
    }
    else if (is_map(previews->shown))
    {
        map_window_state(&view->map, &previews->map, strings, &previews->map_layouts, SDL_GetTicks());
    }
    else if (is_load(previews->shown))
    {
        file_picker_state(&view->load, &previews->load, &previews->load_catalog, strings);
    }
    else if (previews->shown == DebugPreview::cores_unusable)
    {
        cores_state(&view->cores, previews, strings);
    }
    else if (is_file_manager(previews->shown))
    {
        const NetShareLinkStatus* link =
            previews->shown == DebugPreview::file_manager_denied ? &previews->file_link : nullptr;
        file_manager_window_state(&view->file_manager, strings, "MY-PC", link, &previews->file_line, false, false);
    }
    else if (previews->shown == DebugPreview::shader_params)
    {
        view->quick.strings = strings;
        preview_quick_options(view);
    }
    else if (is_quick(previews->shown))
    {
        quick_menu_state(&view->quick, &previews->quick, strings, PREVIEW_CORE, PREVIEW_GAME, previews->quick_touch || phone_ui, true);
        view->quick.foot = previews->quick_touch || phone_ui;   // the one panel's foot, as on a phone
        preview_quick_options(view);
        // GAME's widgets, all three: a fake game with ports and two screens
        // (not on PICTURE, whose SCREEN LAYOUT rows would read real settings).
        view->quick.ports = true;
        view->quick.views = previews->shown != DebugPreview::quick_menu_picture;
        if (previews->shown == DebugPreview::quick_menu_remote || previews->shown == DebugPreview::quick_menu_invite)
        {
            preview_quick_remote(view, previews);
        }
    }
}

void debug_preview_add_hud(const DebugPreviews* previews, const Localization* strings, HudStack* stack,
                           uint64_t now_ms)
{
    guest_window_add_hud(&previews->card_guest, strings, stack, now_ms);
    pair_window_add_hud(&previews->card_pair, &previews->card_pairing, strings, true, false, stack, now_ms);
}

// ---------------------------------------------------------------------------
// Drawing

static bool is_settings_level(DebugPreview which)
{
    return which == DebugPreview::settings_level || which == DebugPreview::settings_choice;
}

// A page of SETTINGS as a phone shows it (Andrés, 2026-12-21, one panel
// version 3), on its own fake rows: VIDEO, opened from SETTINGS' list, the
// strip with the QUICK MENU's tabs, its PAGE combo (PICTURE / DISPLAY, the
// page's own pages), then cards with and without the C F G squares.
// `choice`: THEME's page opens as the preview starts.
static void draw_settings_level(DebugPreviews* previews, const DebugPreviewView* view, RetroUiFont* pixel_font,
                                int32_t scale, DebugPreviewActions* actions)
{
    const Localization* strings = view->strings;
    bool was_page = retro_ui_page_mode();
    retro_ui_set_page_mode(true);
    retro_ui_push_theme(pixel_font, scale);
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    RetroUiWindow frame = {};
    frame.id = "debug_settings_level";
    frame.title = piccolo_text(strings, Str::menu_video);
    frame.page_width = settings_rail_page_width(screen_width, screen_height, block, true, true);
    frame.page_backdrop = true;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        PanelStrip strip;
        strip.foot = true;
        quick_menu_strip_tabs(&strip);
        PanelLevel foot = PanelLevel::none;
        settings_rail_begin(&strip, &foot);
        const char* names[2] = {piccolo_text(strings, Str::tab_picture), piccolo_text(strings, Str::tab_display)};
        int32_t current = previews->settings_page == 1 ? 1 : 0;
        int32_t picked = settings_rail_sub_page_row(strings, names, 2, current);
        int target = retro_ui_tab_switch(current, 2);
        picked = target >= 0 ? target : picked;
        if (picked >= 0)
        {
            previews->settings_page = picked;
        }
        // A card with the C F G squares: GAME holds THEME's value. (Fake rows: their text isn't translated.)
        static const char* const THEMES[] = {"BLUE", "AMBER", "GREEN", "PAPER"};
        RetroUiRow theme = {};
        theme.id = "debug_theme";
        theme.label = "THEME";
        theme.help = "A FAKE CHOICE. THE GAME HOLDS ITS VALUE: ITS SQUARE IS FILLED.";
        theme.marker_boxes = true;
        static const uint32_t COLORS[3] = {0xFFF0C040u, 0xFF60B0F0u, 0xFF60E080u};
        for (int i = 0; i < 3; i++)
        {
            theme.box_color[i] = COLORS[i];
        }
        theme.box_letter[2] = previews->settings_game_set ? "G" : nullptr;
        theme.end_button = piccolo_text(strings, Str::reset);
        theme.end_button_hidden = !previews->settings_game_set;
        retro_ui_row_begin(&theme);
        if (retro_ui_row_box_clicked() == 2)
        {
            previews->settings_game_set = false;
        }
        if (view->shown == DebugPreview::settings_choice && retro_ui_window_appearing())
        {
            retro_ui_next_choice_open();
        }
        if (retro_ui_begin_choice("value", THEMES[previews->settings_theme]))
        {
            for (uint32_t i = 0; i < 4; i++)
            {
                if (retro_ui_choice_item(i, THEMES[i], i == previews->settings_theme))
                {
                    previews->settings_theme = i;
                    previews->settings_game_set = true;
                }
            }
            retro_ui_end_choice();
        }
        if (retro_ui_row_end(&theme))
        {
            previews->settings_game_set = false;
        }
        // Cards without them: a switch, a slider.
        RetroUiRow toggle = {};
        toggle.id = "debug_switch";
        toggle.label = "SHOW THE CLOCK";
        toggle.help = "A FAKE SWITCH, ON NO LAYER.";
        retro_ui_row_begin(&toggle);
        retro_ui_switch("value", piccolo_text(strings, previews->settings_switch ? Str::switch_on : Str::switch_off),
                        &previews->settings_switch);
        retro_ui_row_end(&toggle);
        RetroUiRow slider = {};
        slider.id = "debug_slider";
        slider.label = "VOLUME";
        slider.help = "A FAKE SLIDER. DRAGGING THE LIST SCROLLS IT, NOT THE SLIDER.";
        retro_ui_row_begin(&slider);
        retro_ui_slider("value", &previews->settings_slider, 0.0f, 1.0f, "%.2f");
        retro_ui_row_end(&slider);
        settings_rail_end();
    }
    actions->settings_closed = closed || retro_ui_window_closed_all();
    retro_ui_window_end();
    retro_ui_pop_theme();
    retro_ui_set_page_mode(was_page);
}

void debug_preview_draw(DebugPreviews* previews, const DebugPreviewView* view, RetroUiFont* pixel_font,
                        int32_t scale, DebugPreviewActions* actions)
{
    *actions = {};
    if (is_pair(view->shown))
    {
        pair_window_draw(&previews->pair, &previews->pairing, &view->pair, pixel_font, scale, &actions->pair);
    }
    else if (is_guest(view->shown))
    {
        guest_window_draw(&previews->guest, &previews->guest_session, &view->guest, pixel_font, scale, &actions->guest);
    }
    else if (view->shown == DebugPreview::about)
    {
        about_window_draw(&previews->about, &view->about, pixel_font, scale, &actions->about);
    }
    else if (is_replace(view->shown))
    {
        actions->dvr_answer = dvr_widget_draw_question(view->strings, pixel_font, scale);
    }
    else if (is_question(view->shown))
    {
        // Their own ids: never the real question's.
        retro_ui_push_theme(pixel_font, scale);
        actions->question_answer =
            view->shown == DebugPreview::core_options_reset_all
                ? core_options_reset_all_question(view->strings, "debug_core_options_reset_all", "snes9x", true)
                : net_window_forget_question(view->strings, "debug_net_forget", "KITCHEN PC", true);
        retro_ui_pop_theme();
    }
    else if (view->shown == DebugPreview::settings_error)
    {
        settings_error_window_draw(&view->settings_error, pixel_font, scale, &actions->settings_error);
    }
    else if (is_settings_level(view->shown))
    {
        draw_settings_level(previews, view, pixel_font, scale, actions);
    }
    else if (view->shown == DebugPreview::remapper_portrait)
    {
        actions->remap_closed = remapper_widget_draw_sample(view->strings, &previews->remap_tab, pixel_font, scale);
    }
    else if (view->shown == DebugPreview::safe_start)
    {
        safe_start_window_draw(&view->safe_start, pixel_font, scale, &actions->safe_start);
    }
    else if (view->shown == DebugPreview::shader_check)
    {
        // Its countdown stands still: nothing reverts by itself.
        actions->shader_check = shader_check_view_draw_window(pixel_font, scale, &view->shader_text, "crt-geom", 38.0, 60.0, 0, 5000);
    }
    else if (is_map(view->shown))
    {
        MapWindow* window = &previews->map;
        window->page_started_ms = view->map.now_ms;   // its countdown stands still
        map_window_draw(window, &view->map, pixel_font, scale, &actions->map);
    }
    else if (is_image(view->shown))
    {
        image_window_draw(&previews->image_open, &previews->image, &view->image, pixel_font, scale, &actions->image);
    }
    else if (view->shown == DebugPreview::shader_params)
    {
        // (What is moved isn't kept.)
        params_window_update(&previews->params, &view->params, view->quick_config.settings);
        params_window_draw(&previews->params, &view->params, pixel_font, scale, &actions->params);
    }
    else if (is_load(view->shown))
    {
        file_picker_draw(&previews->load, &view->load, pixel_font, scale, &actions->load);
    }
    else if (is_file_manager(view->shown))
    {
        file_manager_window_draw(&previews->file_manager, &previews->file_browser, &view->file_manager, pixel_font,
                                 scale, &actions->file_manager);
    }
    else if (is_quick(view->shown))
    {
        if (previews->quick.window)
        {
            quick_menu_window_draw(&previews->quick, &previews->quick_options, &view->quick, pixel_font, scale, &actions->quick);
        }
        else
        {
            quick_menu_draw(&previews->quick, &previews->quick_options, &view->quick, pixel_font, scale, &actions->quick);
        }
        quick_menu_apply_page(&previews->quick, &actions->quick);   // ◀ and the pages work; the actions are ignored
    }
    else if (view->shown == DebugPreview::cores_unusable)
    {
        cores_window_draw(&previews->cores, &view->cores, pixel_font, scale, &actions->cores);
    }
    else if (is_overlay(view->shown))
    {
        draw_overlay(previews, view, pixel_font, scale, actions);
    }
    else if (view->shown == DebugPreview::rotate)
    {
        HudChip rotate = view->rotate;
        ImGuiIO& io = ImGui::GetIO();
        int32_t phone_scale = touch_ui_scale_for(io.DisplaySize.x, io.DisplaySize.y);
        actions->rotate = rotate_widget_draw(&rotate, pixel_font, phone_scale, "##rotate_preview", view->rotate_now_ms);
    }
    else if (view->shown == DebugPreview::loading)
    {
        loading_screen_draw(&view->loading, pixel_font);
        actions->loading_tapped = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    }
    else if (view->shown == DebugPreview::menu_button)
    {
        // At its corner (no pad here to step around); a tap on it ends it.
        ImGuiIO& io = ImGui::GetIO();
        float block = static_cast<float>(touch_ui_scale_for(io.DisplaySize.x, io.DisplaySize.y));
        MenuButton menu_button = {};
        menu_button.shown = true;
        menu_button.size = STATS_HUD_SQUARE * block;
        menu_button.x = io.DisplaySize.x - STATS_HUD_SQUARE_MARGIN * block - menu_button.size;
        menu_button.y = STATS_HUD_SQUARE_MARGIN * block;
        bool on_it = menu_button_has(&menu_button, io.MousePos.x, io.MousePos.y);
        menu_button.held = on_it && ImGui::IsMouseDown(ImGuiMouseButton_Left);
        actions->menu_button = on_it && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        menu_button_draw(&menu_button, &view->pad_look, pixel_font);
    }
    else if (view->shown == DebugPreview::link_cable)
    {
        link_cable_window_draw(&view->link_cable, &previews->link_memory, pixel_font, scale, view->link_opening, &actions->link_cable);
        previews->link_opening = false;
    }
    else if (view->shown == DebugPreview::screen_manager || view->shown == DebugPreview::screen_labels)
    {
        draw_screens(view, pixel_font, scale);
        if (view->shown == DebugPreview::screen_manager)
        {
            screen_manager_window_draw(&view->screen_manager, &previews->screen_sheet, pixel_font, scale, view->screen_opening,
                                       &actions->screen_manager);
            previews->screen_opening = false;
        }
        else
        {
            actions->screen_labels_tapped = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        }
    }
    else if (is_devices(view->shown))
    {
        ports_widget_draw_board(&previews->devices, &view->devices, pixel_font, scale, &actions->devices);
    }
    else if (is_phone_dvr(view->shown))
    {
        // At the phone's touch scale; the game's room is left empty.
        const ImGuiIO& io = ImGui::GetIO();
        int32_t phone_scale = touch_ui_scale_for(io.DisplaySize.x, io.DisplaySize.y);
        float block = static_cast<float>(phone_scale);
        DvrPhoneAreas areas;
        dvr_view_phone_areas(&view->dvr_view, io.DisplaySize.x / block, io.DisplaySize.y / block, 4.0f / 3.0f, &areas);
        dvr_view_draw_phone(&view->dvr_view, pixel_font, phone_scale, &view->dvr_text, &areas, &actions->dvr);
    }
    else if (is_phone(view->shown))
    {
        // At the phone's touch scale whatever the screen (the desktop's is smaller).
        const ImGuiIO& io = ImGui::GetIO();
        int32_t phone_scale = touch_ui_scale_for(io.DisplaySize.x, io.DisplaySize.y);
        mobile_home_draw(&previews->phone, &view->phone, pixel_font, phone_scale, &actions->phone);
    }
}

// ---------------------------------------------------------------------------
// Apply

void debug_preview_apply(DebugPreviews* previews, const DebugPreviewActions* actions)
{
    // PAIR's ticks stick on the fake state (the drawing doesn't write it).
    if (is_pair(previews->shown))
    {
        if (actions->pair.ticks_changed)
        {
            pairing_set_ticks(&previews->pairing, actions->pair.ticks);
        }
        if (actions->pair.request_grants)
        {
            pairing_set_request_grants(&previews->pairing, nullptr, actions->pair.request_peer,
                                       actions->pair.request_grants_value);
        }
        if (actions->pair.shown_grants)
        {
            pairing_set_shown_grants(&previews->pairing, nullptr, actions->pair.shown_grants_value);
        }
    }
    // PAIR closes on its X, CLOSE, CANCEL and DONE.
    PairWindowPress pair = actions->pair.press;
    bool closed = is_pair(previews->shown) && (pair == PairWindowPress::close || pair == PairWindowPress::cancel ||
                                               pair == PairWindowPress::done);
    // REMOTE PLAY closes itself (its X, CLOSE); STOP REMOTE PLAY is ignored.
    closed = closed || (is_guest(previews->shown) && !previews->guest.open);
    closed = closed || (previews->shown == DebugPreview::about && actions->about.closed);
    closed = closed || (is_settings_level(previews->shown) && actions->settings_closed);
    closed = closed || (previews->shown == DebugPreview::remapper_portrait && actions->remap_closed);
    closed = closed || (is_quick(previews->shown) && actions->quick.closed);
    // CORE MANAGER closes itself (its X); its buttons and switches are ignored.
    closed = closed || (previews->shown == DebugPreview::cores_unusable && !previews->cores.open);
    // SETTINGS COULD NOT BE READ: OK ends it (the real one's answer isn't applied).
    closed = closed || (is_replace(previews->shown) && actions->dvr_answer != RetroUiAnswer::none);
    // RESET ALL / FORGET: NO or YES ends it (nothing is deleted or unpaired).
    closed = closed || (is_question(previews->shown) && actions->question_answer != RetroUiAnswer::none);
    closed = closed || (previews->shown == DebugPreview::settings_error &&
                        settings_error_window_apply(&actions->settings_error));
    closed = closed || (previews->shown == DebugPreview::safe_start && actions->safe_start.choice != SafeStartChoice::none);
    closed = closed || (previews->shown == DebugPreview::shader_check && actions->shader_check != ShaderCheckChoice::none);
    closed = closed || (is_map(previews->shown) && actions->map.press != MapWindowPress::none);
    closed = closed || (is_image(previews->shown) && !previews->image_open);
    closed = closed || (previews->shown == DebugPreview::shader_params && !previews->params.open);
    closed = closed || (is_load(previews->shown) && (actions->load.closed || actions->load.press == FilePickerPress::page_back ||
                                               actions->load.press == FilePickerPress::use_folder));
    // FILE MANAGER: its X; DELETE's YES / NO and the name window's OK /
    // CANCEL end theirs. Nothing is deleted, renamed or made.
    const FileManagerWindowAction* file_action = &actions->file_manager;
    closed = closed || (is_file_manager(previews->shown) && !previews->file_manager.open);
    closed = closed || (previews->shown == DebugPreview::file_manager_delete &&
                        (file_action->delete_yes || file_action->delete_no));
    closed = closed || ((previews->shown == DebugPreview::file_manager_rename ||
                         previews->shown == DebugPreview::file_manager_new_folder) &&
                        (file_action->name_ok || file_action->name_cancel));
    closed = closed || (previews->shown == DebugPreview::file_manager_actions && file_action->actions_close);
    // The phone's: ☰ on HOME moves on to the sidebar, a menu's name opens
    // its items, ◀ goes back; any other tap ends it.
    if (is_phone(previews->shown))
    {
        mobile_home_apply(&previews->phone, &actions->phone);
        if (actions->phone.chosen >= 0)
        {
            continue_order_select(&previews->phone_order, static_cast<size_t>(actions->phone.chosen));
        }
    }
    if (is_phone(previews->shown) && actions->phone.open_menu)
    {
        previews->shown = DebugPreview::phone_panel_home;
    }
    // The panel's foot: MAIN MENU, TOOLS and SETTINGS switch in the preview.
    if (is_phone(previews->shown) && (actions->phone.foot == PanelLevel::main_menu || actions->phone.foot == PanelLevel::tools ||
                                      actions->phone.foot == PanelLevel::settings))
    {
        mobile_home_show_level(&previews->phone, actions->phone.foot);
    }
    closed = closed || (previews->shown == DebugPreview::menu_button && actions->menu_button);
    closed = closed || (is_overlay(previews->shown) && (actions->overlay.close || actions->overlay_tapped));
    closed = closed || (previews->shown == DebugPreview::rotate && actions->rotate);
    closed = closed || (previews->shown == DebugPreview::loading && actions->loading_tapped);
    // DEVICES: DONE ends it; a move is ignored (the pick still shows).
    closed = closed || (is_devices(previews->shown) && actions->devices.done);
    // LINK CABLE: the picks stay in it; START or CANCEL ends it (nothing starts).
    if (previews->shown == DebugPreview::link_cable)
    {
        previews->link_count = actions->link_cable.count;
        previews->link_game = actions->link_cable.game;
        previews->link_copy = actions->link_cable.copy;
    }
    closed = closed || (previews->shown == DebugPreview::link_cable && (actions->link_cable.start || actions->link_cable.cancel));
    // SCREEN MANAGER: the focus picks the layout (the fake screens move); ACCEPT or X ends it. The labels: a tap.
    if (previews->shown == DebugPreview::screen_manager && actions->screen_manager.focused)
    {
        previews->screen_mode = actions->screen_manager.mode;
    }
    closed = closed || (previews->shown == DebugPreview::screen_manager && actions->screen_manager.close);
    closed = closed || (previews->shown == DebugPreview::screen_labels && actions->screen_labels_tapped);
    // The DVR's: RESUME GAME or FORK FROM HERE touched ends it; the rest is ignored.
    closed = closed || (is_phone_dvr(previews->shown) && actions->dvr.held != DvrViewAction::none);
    closed = closed || (is_phone(previews->shown) &&
                        (actions->phone.close_menu || actions->phone.picked != RETRO_UI_MENU_NONE || actions->phone.rotate ||
                         actions->phone.panel_back ||
                         actions->phone.continue_pressed != ContinueViewButton::none));
    if (closed)
    {
        debug_preview_end(previews);
    }
}

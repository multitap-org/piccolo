#include "pair_window.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "hud_action.h"
#include "hud_view.h"
#include "net_access.h"
#include "net_window.h"
#include "pairing.h"
#include "piccolo_text.h"
#include "remap_prompt.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"

// Whose ticks the red question is for (NetCapsUnsignedAsk::target).
constexpr uint32_t ASK_REQUEST = 1;   // a request's (GENERATE PAIRING CODE)
constexpr uint32_t ASK_DEVICE = 2;    // the device just paired (PAIR A DEVICE's last screen)

// --- State: the window -----------------------------------------------------

// A step of one mode is in progress: the other mode is greyed out.
static bool device_in_progress(const Pairing* pairing)
{
    return pairing->try_.step != NetPairStep::list;
}

static bool code_in_progress(const Pairing* pairing)
{
    return pairing->offer.request || pairing->offer.done;
}

// What PAIR A DEVICE's list keeps in the window: ENTER A CODE picked, the
// code typed. (A device's pick is the Pairing's: pairing_reset_device.)
static void reset_window_device(PairWindow* window)
{
    window->enter_selected = false;
    std::memset(window->typed, 0, sizeof(window->typed));
}

// The window on GENERATE PAIRING CODE, over every other one, for the request.
static void open_on_request(PairWindow* window, Pairing* pairing)
{
    if (!window->open)
    {
        pairing_reset_device(pairing);
        reset_window_device(window);
    }
    window->open = true;
    window->panel = false;   // the window takes it from the panel
    window->mode = PairMode::code;
    window->select_mode = true;
    window->raise = true;
    pairing_end_done(pairing);
}

void pair_window_open(PairWindow* window, Pairing* pairing)
{
    if (window->open)
    {
        return;   // a step may be going on: it stays
    }
    pairing_reset_for_window(pairing);
    *window = {};
    window->open = true;
    window->mode = PairMode::device;
    window->select_mode = true;
}

bool pair_window_open_panel(PairWindow* window, Pairing* pairing, PairMode mode)
{
    if (window->open)
    {
        return false;
    }
    pairing_reset_for_window(pairing);
    *window = {};
    window->panel = true;
    window->mode = mode;
    return true;
}

// --- State: following the connection and the requests -----------------------

// What the network's events asked of the window (Pairing::news), once each.
static void apply_news(PairWindow* window, Pairing* pairing)
{
    uint32_t news = pairing->news;
    pairing->news = 0;
    if ((news & PAIRING_NEWS_PAIRED) != 0)
    {
        // PAIRED WITH, on GENERATE PAIRING CODE.
        if (!window->open && !window->panel)
        {
            pairing_reset_device(pairing);
            reset_window_device(window);
            window->open = true;
        }
        window->mode = PairMode::code;
        window->select_mode = true;
    }
}

void pair_window_update(PairWindow* window, Pairing* pairing, NetShareLink* connection,
                        const NetShareLinkStatus* link, bool in_game, uint64_t now_ms)
{
    // PAIR A DEVICE's connection, the window open or not: its events in
    // order, so a refusal within one frame ends the try too. (On the list: a
    // picked device that left it is dropped.)
    NetPairTryNews followed = pairing_follow(pairing, connection, link, now_ms);
    if (followed == NetPairTryNews::code_wrong)
    {
        std::memset(window->typed, 0, sizeof(window->typed));
        window->focus = true;
    }
    else if (followed == NetPairTryNews::ended)
    {
        reset_window_device(window);
    }
    apply_news(window, pairing);
    // FORGET's result (SETTINGS > NETWORK > DEVICES), its card whichever window is open.
    pairing_note_forget(pairing, link, now_ms);
    // A device asks to pair: the window opens on GENERATE PAIRING CODE,
    // unless PAIR A DEVICE is halfway through a step (it waits until that
    // ends), or the player is in the game with the window closed (a card
    // asks: pair_window_hold_accept opens it). A new request also replaces
    // PAIRED WITH, and raises the window even when it waits behind a step.
    bool device_busy = (window->open || window->panel) && device_in_progress(pairing);
    bool as_card = in_game && !window->open;
    bool fresh = pairing->offer.request && pairing->offer.request_fresh;
    pairing->offer.request_fresh = false;
    if (pairing->offer.request && !device_busy && !as_card &&
        (!window->open || window->mode != PairMode::code || (fresh && pairing->offer.done)))
    {
        open_on_request(window, pairing);
    }
    if (fresh && window->open)
    {
        window->raise = true;
    }
}

void pair_window_state(PairWindowState* state, const Localization* strings, const NetShareLinkStatus* link,
                       bool network, bool network_enabled, uint16_t port, bool internet, bool devices_unreadable)
{
    state->strings = strings;
    state->link = link;
    state->network = network;
    state->network_enabled = network_enabled;
    state->port = port;
    state->internet = internet;
    state->devices_unreadable = devices_unreadable;
}

// --- Drawing ----------------------------------------------------------------

// The buttons under the panel (they split the window's full width), and the
// blinking line above them (WAITING FOR ...), if any.
constexpr uint32_t PAIR_BUTTONS_MAX = 2;
struct PairButtons
{
    RetroUiRowButton buttons[PAIR_BUTTONS_MAX];
    PairWindowPress  presses[PAIR_BUTTONS_MAX] = {};
    uint32_t         count = 0;
    char             waiting[256] = {};   // "" = no waiting line
    PairWindowPress  enter = PairWindowPress::none;   // Enter in the code boxes
};

static void add_button(PairButtons* row, const char* id, const char* label, PairWindowPress press, bool enabled,
                       const char* help)
{
    if (row->count >= PAIR_BUTTONS_MAX)
    {
        return;
    }
    RetroUiRowButton* button = &row->buttons[row->count];
    button->id = id;
    button->label = label;
    button->enabled = enabled;
    button->help = help;
    row->presses[row->count] = press;
    row->count++;
}

// The buttons, side by side while each label fits whole in its column, else
// one under the other at full width, in the same order (a narrow portrait
// phone, or a longer translation: ENABLE INTERNET DISCOVERY showed as "LE
// INTERNET DISCOV..."). The width needed comes from the translated labels.
// Returns the index of the one pressed, or -1.
static int32_t draw_button_row(const PairButtons* row)
{
    if (row->count < 2 || retro_ui_equal_buttons_width(row->buttons, row->count, row->count) <= retro_ui_width_left())
    {
        return retro_ui_equal_buttons(row->buttons, row->count, 0.0f);
    }
    int32_t pressed = -1;
    for (uint32_t i = 0; i < row->count; i++)
    {
        if (retro_ui_equal_buttons(&row->buttons[i], 1, 0.0f) == 0)
        {
            pressed = static_cast<int32_t>(i);
        }
    }
    return pressed;
}

// "<PREFIX> <NAME>", cut to the panel's width with "..." (all of it in the tooltip).
static void draw_prefixed(const char* prefix, const char* name)
{
    char line[512];
    std::snprintf(line, sizeof(line), "%s %s", prefix, name);
    retro_ui_text_fit(line, retro_ui_width_left());
}

// A label line (section-colored), as the mockups' PERMISSIONS headings.
static void draw_heading(const char* text)
{
    retro_ui_push_section_text();
    retro_ui_text_fit(text, retro_ui_width_left());
    retro_ui_pop_section_text();
}

// PAIR A DEVICE's list (this window and the quick menu's): devices with
// something we use (an old one, offers unknown, too), or that use something
// we offer by their kind: a piccoletto offers nothing, but is paired from
// here too (Andrés, 2026-12-17: every flow works both ways; it pops its code
// up for us to type, and we tick what it may use here).
bool pair_window_lists(const PairWindowState* state, const NetFoundDevice* found)
{
    bool offers_ours = !found->offers_known || (found->offers & state->uses) != 0;
    bool uses_ours = (net_app_kind_uses(found->kind) & state->offers) != 0;
    return offers_ours || uses_ours;
}

// The device's chips after its name line: its kind, UNSIGNED BUILD.
static void draw_chips(const Localization* strings, NetAppKind kind, bool signed_build)
{
    retro_ui_dim_text(net_caps_ui_kind(strings, kind), nullptr);
    if (!signed_build)
    {
        retro_ui_same_line();
        retro_ui_text_colored(0xFFF0A8B4u, piccolo_text(strings, Str::unsigned_build));   // the red chip's text
    }
}

// The device just paired grants us something back. A piccoletto offers
// nothing and never sends `granted` (Andrés, 2026-12-17, bug 11): no
// PERMISSIONS GRANTED ON <it> at all, in every flow. Between two piccolos (or
// with a piccolino) it shows.
static bool grants_back(NetAppKind kind)
{
    return kind != NetAppKind::piccoletto;
}

// PERMISSIONS GRANTED ON <NAME>: a list (or WAITING FOR <NAME> until it says).
// Nothing for a device that grants nothing back.
static void draw_granted_there(const Localization* strings, const char* name, NetAppKind kind, NetCaps caps, bool known)
{
    if (!grants_back(kind))
    {
        return;
    }
    draw_prefixed(piccolo_text(strings, Str::pair_granted_on), name);
    if (!known)
    {
        draw_prefixed(piccolo_text(strings, Str::pair_waiting_for), name);
        return;
    }
    char list[256];
    net_caps_ui_list(strings, caps, list, sizeof(list));
    retro_ui_text_fit(list, retro_ui_width_left());
}

// PAIR A DEVICE's panel, and its buttons.
static void draw_device(PairWindow* window, const Pairing* pairing, const PairWindowState* state,
                        PairButtons* buttons, PairWindowAction* action)
{
    const Localization* strings = state->strings;
    const NetShareLinkStatus* link = state->link;
    if (link == nullptr)
    {
        // FILE TRANSFER's connection couldn't start (it is tried again every
        // frame while PAIR is open: no TRY AGAIN needed).
        retro_ui_dim_text(piccolo_text(strings, Str::pair_network_error), nullptr);
        add_button(buttons, "pair", piccolo_text(strings, Str::pair_button), PairWindowPress::pair, false, nullptr);
        add_button(buttons, "close", piccolo_text(strings, Str::pair_close), PairWindowPress::close, true, nullptr);
        return;
    }
    const NetPairTry* attempt = &pairing->try_;
    if (attempt->step == NetPairStep::list)
    {
        draw_heading(piccolo_text(strings, Str::pair_discover));
        // Why the last try was refused, until the next one (its card goes in seconds).
        if (attempt->notice == NetPairNotice::refused)
        {
            retro_ui_dim_text_wrapped_at(piccolo_text(strings, pairing_try_notice_text(pairing)), 0.0f);
        }
        uint32_t row = 0;
        for (size_t i = 0; i < link->found.size(); i++)
        {
            const NetShareLinkFound* found = &link->found[i];
            if (!pair_window_lists(state, found))
            {
                continue;
            }
            const std::string* name = &found->name;
            // By key (the library's answer), never by name: every install is called PICCOLO.
            const char* note = found->paired ? piccolo_text(strings, Str::pair_paired)
                                             : net_caps_ui_kind(strings, found->kind);
            bool selected = !window->enter_selected && pairing->picked &&
                            net_address_equal(found->address, pairing->picked_address);
            if (retro_ui_list_item(row, name->c_str(), selected, note))
            {
                action->pick = true;   // the Pairing keeps it (pair_window_apply_device)
                action->picked = *found;
                window->enter_selected = false;
            }
            row++;
        }
        // Nobody answered on this network: said, so ENTER A CODE alone isn't
        // read as the list (piccoletto says it too).
        if (row == 0)
        {
            retro_ui_dim_text(piccolo_text(strings, Str::pair_no_local_devices), nullptr);
        }
        // Last: ENTER A CODE (a device elsewhere shows one: GENERATE PAIRING CODE).
        // Picking it (mouse, touch, pad, keyboard) opens the code entry at
        // once, as PAIR would: there is nothing else to choose first (bug 10;
        // the QUICK MENU's row and piccoletto's do the same).
        if (retro_ui_list_item(row, piccolo_text(strings, Str::pair_enter_code), window->enter_selected, nullptr))
        {
            window->enter_selected = true;
            action->press = PairWindowPress::pair;
        }
        // A device we're already paired with is listed (PAIRED) but not
        // paired again: its PAIR is greyed, ALREADY PAIRED in its tooltip.
        const NetShareLinkFound* picked_device = window->enter_selected ? nullptr : pairing_picked(pairing, link);
        bool already = picked_device != nullptr && picked_device->paired;
        bool picked = window->enter_selected || (picked_device != nullptr && !already);
        const char* help = already ? piccolo_text(strings, Str::pair_already_paired)
                         : picked  ? nullptr
                                   : piccolo_text(strings, Str::pair_select_help);
        add_button(buttons, "pair", piccolo_text(strings, Str::pair_button), PairWindowPress::pair, picked, help);
        add_button(buttons, "close", piccolo_text(strings, Str::pair_close), PairWindowPress::close, true, nullptr);
        return;
    }
    if (attempt->step == NetPairStep::typing || attempt->step == NetPairStep::checking)
    {
        const char* who = attempt->internet && attempt->host.name[0] == '\0' ? piccolo_text(strings, Str::pair_other_device)
                                                                             : attempt->host.name;
        draw_prefixed(piccolo_text(strings, Str::pair_type_shown_on), who);
        if (attempt->wrong)
        {
            retro_ui_dim_text(piccolo_text(strings, pairing_wrong_code_text()), nullptr);
        }
        RetroUiCodeBoxes boxes = {};
        boxes.editable = attempt->step == NetPairStep::typing;
        boxes.focus = window->focus;
        window->focus = false;
        bool enter = retro_ui_code_boxes("typed", window->typed, sizeof(window->typed), &boxes);
        // On this network the device must have popped its code up first.
        bool ready = attempt->internet || attempt->code_asked;
        bool complete = net_pair_code_valid(window->typed) && ready && attempt->step == NetPairStep::typing;
        if (enter && complete)
        {
            buttons->enter = PairWindowPress::submit;
        }
        add_button(buttons, "submit", piccolo_text(strings, Str::pair_button), PairWindowPress::submit, complete,
                   nullptr);
        add_button(buttons, "cancel", piccolo_text(strings, Str::pair_cancel), PairWindowPress::cancel, true, nullptr);
        if (attempt->step == NetPairStep::checking || !ready)
        {
            std::snprintf(buttons->waiting, sizeof(buttons->waiting), "%s %s", piccolo_text(strings, Str::pair_waiting_for),
                          who);
        }
        return;
    }
    // Paired: the last screen's ticks (the side that typed ticks last).
    draw_prefixed(piccolo_text(strings, Str::pair_done), attempt->host.name);
    draw_chips(strings, attempt->host.kind, attempt->host_signed);
    draw_heading(piccolo_text(strings, Str::pair_granted_here));
    NetCaps choices = attempt->host.uses & state->offers;
    if (choices == 0)
    {
        retro_ui_text(piccolo_text(strings, Str::cap_none));
    }
    else
    {
        NetCaps asked = 0;
        NetCaps ticks = pairing->ticks;
        if (net_caps_ui_checkboxes("device_ticks", strings, choices, attempt->host_signed, &ticks, &asked))
        {
            action->ticks_changed = true;
            action->ticks = ticks;
        }
        if (asked != 0)
        {
            window->ask.cap = asked;
            window->ask.name = attempt->host.name;
            window->ask.target = ASK_DEVICE;
            std::memcpy(window->ask.key, attempt->host_key, NET_KEY_SIZE);
        }
    }
    draw_granted_there(strings, attempt->host.name, attempt->host.kind, attempt->caps, true);
    add_button(buttons, "done", piccolo_text(strings, Str::pair_done_button), PairWindowPress::done, true, nullptr);
}

// GENERATE PAIRING CODE's panel, and its buttons.
static void draw_code(PairWindow* window, const Pairing* pairing, const PairWindowState* state,
                      PairButtons* buttons, PairWindowAction* action)
{
    const Localization* strings = state->strings;
    const NetPairOffer* offer = &pairing->offer;
    if (!state->network)
    {
        action->on_request = offer->request;
        action->request_peer = offer->request_peer;
        // Off: ENABLE NETWORK, for this run only (the setting stays as saved).
        // On but not running: the port couldn't be opened.
        char off[128];
        net_window_off_text(strings, state->network_enabled, state->port, off, sizeof(off));
        retro_ui_dim_text(off, nullptr);
        if (!state->network_enabled)
        {
            add_button(buttons, "enable_network", piccolo_text(strings, Str::net_enable_network),
                       PairWindowPress::enable_network, true, nullptr);
        }
        add_button(buttons, "close", piccolo_text(strings, Str::pair_close), PairWindowPress::close, true, nullptr);
        return;
    }
    if (offer->request)
    {
        action->on_request = true;
        action->request_peer = offer->request_peer;
        draw_prefixed(piccolo_text(strings, Str::pair_type_this_on), offer->request_info.name);
        draw_chips(strings, offer->request_info.kind, offer->request_signed);
        // Shown only: the boxes get a copy, the pairing is never written.
        char code[NET_PAIR_CODE_DIGITS + 1];
        std::snprintf(code, sizeof(code), "%s", offer->request_code);
        RetroUiCodeBoxes boxes = {};
        retro_ui_code_boxes("request_code", code, sizeof(code), &boxes);
        draw_heading(piccolo_text(strings, Str::pair_permissions));
        NetCaps choices = offer->request_info.uses & state->offers;
        if (choices == 0)
        {
            retro_ui_text(piccolo_text(strings, Str::cap_none));
        }
        else
        {
            NetCaps asked = 0;
            NetCaps grants = offer->request_grants;
            if (net_caps_ui_checkboxes("request_ticks", strings, choices, offer->request_signed, &grants, &asked))
            {
                action->request_grants = true;
                action->request_grants_value = grants;
            }
            if (asked != 0)
            {
                window->ask.cap = asked;
                window->ask.name = offer->request_info.name;
                window->ask.target = ASK_REQUEST;
                window->ask_peer = offer->request_peer;
            }
        }
        add_button(buttons, "cancel", piccolo_text(strings, Str::pair_cancel), PairWindowPress::cancel, true, nullptr);
        std::snprintf(buttons->waiting, sizeof(buttons->waiting), "%s %s", piccolo_text(strings, Str::pair_waiting_for),
                      offer->request_info.name);
        return;
    }
    if (offer->done)
    {
        draw_prefixed(piccolo_text(strings, Str::pair_done), pairing->done_name.c_str());
        // Its build proof as the NetAccess checked it (PAIR A DEVICE's PAIRED
        // shows the same chip: one device, one answer).
        draw_chips(strings, offer->done_info.kind, offer->done_signed);
        draw_heading(piccolo_text(strings, Str::pair_granted_here));
        char list[256];
        net_caps_ui_list(strings, offer->done_here, list, sizeof(list));
        retro_ui_text_fit(list, retro_ui_width_left());
        draw_granted_there(strings, pairing->done_name.c_str(), offer->done_info.kind, offer->done_there,
                           offer->done_there_known);
        add_button(buttons, "close", piccolo_text(strings, Str::pair_close), PairWindowPress::close, true, nullptr);
        return;
    }
    if (!offer->shown && pairing->shown_gone != NetPairNotice::none)
    {
        // The last code ran out (or was guessed at too often): said, and a
        // new one only when asked (c16: the window no longer just closes).
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, pairing_shown_gone_text(pairing)), 0.0f);
        add_button(buttons, "new_code", piccolo_text(strings, Str::pair_new_code), PairWindowPress::new_code, true,
                   nullptr);
        add_button(buttons, "close", piccolo_text(strings, Str::pair_close), PairWindowPress::close, true, nullptr);
        return;
    }
    if (!offer->shown)
    {
        action->press = PairWindowPress::show;   // a code for this mode (pair_window_apply_code)
    }
    draw_prefixed(piccolo_text(strings, Str::pair_type_this_on), piccolo_text(strings, Str::pair_other_device));
    char code[NET_PAIR_CODE_DIGITS + 1];
    std::snprintf(code, sizeof(code), "%s", offer->shown_code);
    RetroUiCodeBoxes boxes = {};
    retro_ui_code_boxes("shown_code", code, sizeof(code), &boxes);
    draw_heading(piccolo_text(strings, Str::pair_permissions));
    NetCaps asked = 0;
    // Nobody yet, so nothing to warn about: the ticks are kept to what the
    // device uses, and an unsigned one doesn't get FILE TRANSFER or SETTINGS
    // (net_access_show_code).
    NetCaps grants = offer->shown_grants;
    if (net_caps_ui_checkboxes("shown_ticks", strings, state->offers, true, &grants, &asked))
    {
        action->shown_grants = true;
        action->shown_grants_value = grants;
    }
    // Without the beacon the code waits on this network only: a device
    // elsewhere can't reach it. ENABLE INTERNET DISCOVERY, for this run only.
    if (!state->internet)
    {
        add_button(buttons, "enable_internet", piccolo_text(strings, Str::net_enable_internet),
                   PairWindowPress::enable_internet, true, nullptr);
    }
    add_button(buttons, "cancel", piccolo_text(strings, Str::pair_cancel), PairWindowPress::cancel, true, nullptr);
    std::snprintf(buttons->waiting, sizeof(buttons->waiting), "%s %s · %s", piccolo_text(strings, Str::pair_waiting_for),
                  piccolo_text(strings, Str::pair_other_device), piccolo_text(strings, Str::pair_wait_minutes));
}

// The two modes, splitting the full width; the one not in use is greyed out
// while a step of the other is in progress.
static void draw_modes(PairWindow* window, const Pairing* pairing, const Localization* strings)
{
    if (!retro_ui_begin_tabs("pair_modes"))
    {
        return;
    }
    bool select = window->select_mode;
    window->select_mode = false;
    PairMode shown = window->mode;
    retro_ui_begin_disabled(code_in_progress(pairing) && window->mode != PairMode::device);
    if (retro_ui_begin_tab("device", piccolo_text(strings, Str::pair_mode_device),
                           select && window->mode == PairMode::device))
    {
        shown = PairMode::device;
        retro_ui_end_tab();
    }
    retro_ui_end_disabled();
    retro_ui_begin_disabled(device_in_progress(pairing) && window->mode != PairMode::code);
    if (retro_ui_begin_tab("code", piccolo_text(strings, Str::pair_mode_code), select && window->mode == PairMode::code))
    {
        shown = PairMode::code;
        retro_ui_end_tab();
    }
    retro_ui_end_disabled();
    retro_ui_end_tabs();
    if (select)
    {
        // Switched from code: the tab bar takes it on the next frame, and
        // reports the old tab on this one. The panel follows `mode`, not that.
        return;
    }
    window->mode = shown;
}

// The window's width, the same at every step: room for the longest fixed
// line (the language decides), never less than 40 characters.
static float content_width(const Localization* strings)
{
    float font = retro_ui_font_size();
    float width = font * 40.0f;
    const Str lines[] = {pairing_wrong_code_text(), Str::pair_granted_here};
    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++)
    {
        float line = retro_ui_text_width(piccolo_text(strings, lines[i])) + font * 2.0f;
        width = line > width ? line : width;
    }
    // Two buttons side by side, the longest of them (ENABLE INTERNET DISCOVERY) whole.
    float buttons = (retro_ui_button_width(piccolo_text(strings, Str::net_enable_internet)) + font) * 2.0f;
    width = buttons > width ? buttons : width;
    float device = retro_ui_text_width(piccolo_text(strings, Str::pair_mode_device));
    float code = retro_ui_text_width(piccolo_text(strings, Str::pair_mode_code));
    float tabs = ((device > code ? device : code) + font * 2.0f) * 2.0f;
    return tabs > width ? tabs : width;
}

// The panel's height, the same at every step: the tallest one (a request:
// its line, the chips, the code, PERMISSIONS and two rows of ticks) and its
// padding.
static float panel_height()
{
    return retro_ui_text_line_step() * 3.0f + retro_ui_code_boxes_height() + retro_ui_line_step() * 2.0f +
           retro_ui_font_size();
}

void pair_window_draw(PairWindow* window, const Pairing* pairing, const PairWindowState* state,
                      RetroUiFont* pixel_font, int32_t scale, PairWindowAction* action)
{
    *action = {};
    if (!window->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    retro_ui_push_theme(pixel_font, scale);
    float chrome_width = 0.0f;
    float chrome_height = 0.0f;
    retro_ui_window_chrome(&chrome_width, &chrome_height);
    float width = content_width(strings);
    RetroUiWindow frame = {};
    frame.id = "pair_window";
    frame.title = piccolo_text(strings, Str::pair_title);
    frame.centered_on_open = true;
    frame.width = std::floor(width + chrome_width);
    frame.scrolls = false;
    bool closed = false;
    // A device asking to pair: over every other window.
    bool raise = window->raise;
    window->raise = false;
    PairButtons buttons;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        if (raise)
        {
            retro_ui_bring_window_to_front();
        }
        draw_modes(window, pairing, strings);
        action->mode = window->mode;
        if (retro_ui_begin_list("pair_panel", 0.0f, panel_height()))
        {
            if (window->mode == PairMode::device)
            {
                draw_device(window, pairing, state, &buttons, action);
            }
            else
            {
                draw_code(window, pairing, state, &buttons, action);
            }
        }
        retro_ui_end_list();
        // Under the panel, both modes: a pairing done now would look fine and
        // be gone on restart. (It doesn't change between steps, so the
        // window's skeleton still stays the same while pairing.)
        if (state->devices_unreadable)
        {
            retro_ui_text_wrapped(piccolo_text(strings, Str::net_devices_unreadable));
        }
        // The only status line: WAITING FOR ..., blinking (on 0.6 s, off
        // 0.6 s); its line is kept when it's off or not shown.
        bool lit = std::fmod(retro_ui_seconds(), 1.2) < 0.6;
        if (buttons.waiting[0] != '\0' && lit)
        {
            retro_ui_text_fit(buttons.waiting, retro_ui_width_left());
        }
        else
        {
            retro_ui_space(1.0f, retro_ui_font_size());
        }
        int32_t pressed = draw_button_row(&buttons);
        if (pressed >= 0)
        {
            action->press = buttons.presses[pressed];
        }
        else if (buttons.enter != PairWindowPress::none)
        {
            action->press = buttons.enter;
        }
    }
    retro_ui_window_end();
    // The red question, over the window (FILE TRANSFER / SETTINGS for an
    // unsigned build): ticked only on GRANT ANYWAY.
    // It belongs to the request it was asked about: if that one is gone (or
    // another device sits on its peer now) it is dropped, never ticked on
    // someone else.
    // Except when that request just paired (its device typed the code while
    // the question was up): the answer goes to the device's record then.
    // Dropped, the second right ticked was lost and the device stored with the
    // first only (Andrés, 2026-12-04: FILE TRANSFER ticked, SETTINGS only).
    const NetPairOffer* asked_offer = &pairing->offer;
    bool request_paired = !asked_offer->request && asked_offer->done && asked_offer->done_peer == window->ask_peer &&
                          window->ask.name == asked_offer->done_info.name;
    if (window->ask.cap != 0 && window->ask.target == ASK_REQUEST && !request_paired &&
        (!asked_offer->request || asked_offer->request_peer != window->ask_peer ||
         window->ask.name != asked_offer->request_info.name))
    {
        window->ask.cap = 0;
    }
    // The same for the device just paired: asked about one key, dropped if
    // the screen shows another (or none) now.
    if (window->ask.cap != 0 && window->ask.target == ASK_DEVICE &&
        (pairing->try_.step != NetPairStep::done ||
         std::memcmp(window->ask.key, pairing->try_.host_key, NET_KEY_SIZE) != 0))
    {
        window->ask.cap = 0;
    }
    uint32_t target = window->ask.target;
    NetCaps granted = net_caps_ui_unsigned(&window->ask, strings);
    if (granted != 0 && target == ASK_REQUEST && pairing->offer.request)
    {
        // On top of the ticks the checkboxes just changed, if they did.
        NetCaps grants = action->request_grants ? action->request_grants_value : pairing->offer.request_grants;
        action->request_grants = true;
        action->request_grants_value = grants | granted;
        action->on_request = true;
        action->request_peer = pairing->offer.request_peer;
    }
    else if (granted != 0 && target == ASK_REQUEST && request_paired)
    {
        action->done_grants = true;
        action->done_grants_value = pairing->offer.done_here | granted;
    }
    else if (granted != 0 && target == ASK_DEVICE && pairing->try_.step == NetPairStep::done)
    {
        NetCaps ticks = action->ticks_changed ? action->ticks : pairing->ticks;
        action->ticks_changed = true;
        action->ticks = ticks | granted;
    }
    retro_ui_pop_theme();
    if (closed)
    {
        action->press = PairWindowPress::close;
    }
}

// --- Apply: PAIR A DEVICE's presses -----------------------------------------

void pair_window_apply_device(PairWindow* window, Pairing* pairing, const PairWindowAction* action,
                              NetShareLink* link, const NetShareLinkStatus* status, const char* beacon,
                              bool share_open, uint64_t now_ms)
{
    if (action->ticks_changed)
    {
        pairing_set_ticks(pairing, action->ticks);
    }
    if (action->pick)
    {
        pairing_pick(pairing, &action->picked);
    }
    if (action->press == PairWindowPress::close)
    {
        pairing_leave_device(pairing, link, share_open);
        reset_window_device(window);
        window->open = false;
        window->panel = false;
        return;
    }
    if (action->mode != PairMode::device)
    {
        return;
    }
    switch (action->press)
    {
    case PairWindowPress::pair:
        if (window->enter_selected)
        {
            pairing_start_with_code(pairing, now_ms);
            window->focus = true;
        }
        else if (pairing_picked(pairing, status) != nullptr && !pairing_picked(pairing, status)->paired)
        {
            // (A connect that can't start ends at once, on the list, saying so.)
            window->focus = pairing_start_with_device(pairing, pairing_picked(pairing, status), link, now_ms);
        }
        break;
    case PairWindowPress::submit:
        pairing_submit_code(pairing, window->typed, link, beacon);
        break;
    case PairWindowPress::cancel:
        pairing_leave_device(pairing, link, share_open);
        reset_window_device(window);
        break;
    case PairWindowPress::done:
        pairing_apply_ticks(pairing, link, status);
        pairing_leave_device(pairing, link, share_open);
        reset_window_device(window);
        window->open = false;
        window->panel = false;
        break;
    default:
        break;
    }
}

// --- Apply: GENERATE PAIRING CODE's presses ---------------------------------

// The request drawn is still the one showing (the network thread may have
// replaced it since).
static bool same_request(const Pairing* pairing, const PairWindowAction* action)
{
    return action->on_request && pairing->offer.request && pairing->offer.request_peer == action->request_peer;
}

void pair_window_apply_code(PairWindow* window, Pairing* pairing, const PairWindowAction* action, NetAccess* access,
                            uint64_t now_ms)
{
    // Leaving GENERATE PAIRING CODE (the other tab, or closed): its code goes
    // (or why the last one went).
    if ((pairing->offer.shown || pairing->shown_gone != NetPairNotice::none) &&
        (action->mode != PairMode::code || action->press == PairWindowPress::close || (!window->open && !window->panel)))
    {
        pairing_end_shown(pairing, access);
    }
    if (action->request_grants && same_request(pairing, action))
    {
        pairing_set_request_grants(pairing, access, action->request_peer, action->request_grants_value);
    }
    if (action->shown_grants)
    {
        pairing_set_shown_grants(pairing, access, action->shown_grants_value);
    }
    if (action->done_grants && pairing->offer.done && access != nullptr)
    {
        int32_t device = net_trust_find(&access->trust, pairing->offer.done_key);
        if (device >= 0)
        {
            net_access_set_grants(access, static_cast<uint32_t>(device), action->done_grants_value);   // told at once
            pairing->offer.done_here = action->done_grants_value;   // PAIRED WITH shows it
        }
    }
    if (action->mode != PairMode::code && action->press != PairWindowPress::close)
    {
        return;
    }
    switch (action->press)
    {
    case PairWindowPress::show:
        pairing_show_code(pairing, access, now_ms);
        break;
    case PairWindowPress::new_code:
        pairing_new_code(pairing, access, now_ms);
        break;
    case PairWindowPress::cancel:
        if (same_request(pairing, action))
        {
            pairing_refuse_request(pairing, access);
        }
        else
        {
            pairing_end_shown(pairing, access);
            window->open = false;
        window->panel = false;
        }
        break;
    case PairWindowPress::close:
        if (same_request(pairing, action))
        {
            pairing_refuse_request(pairing, access);   // closing a request refuses it
        }
        pairing_end_shown(pairing, access);
        pairing_end_done(pairing);
        window->open = false;
        window->panel = false;
        break;
    default:
        break;
    }
}

// --- Apply: back ------------------------------------------------------------

void pair_window_back_action(const PairWindow* window, const Pairing* pairing, PairWindowAction* action)
{
    *action = {};
    action->press = PairWindowPress::close;
    action->mode = window->mode;
    // As drawn: GENERATE PAIRING CODE showing a request (networking on or off).
    action->on_request = window->mode == PairMode::code && pairing->offer.request;
    action->request_peer = pairing->offer.request_peer;
}

// --- Apply: waiting steps that time out -------------------------------------

void pair_window_expire(PairWindow* window, Pairing* pairing, NetShareLink* link, uint64_t now_ms)
{
    if (pairing_expire(pairing, link, now_ms))
    {
        reset_window_device(window);
    }
}

bool pair_window_hold_accept(PairWindow* window, Pairing* pairing, bool in_game, bool held, uint64_t now_ms)
{
    if (!pairing->offer.request || window->open || !in_game)
    {
        input_hold_reset(&window->accept_hold);   // no card: nothing to hold for
        return false;
    }
    // As long as HOLD START TO REMAP's hold.
    if (!input_hold_update(&window->accept_hold, held, now_ms, REMAP_PROMPT_HOLD_MS))
    {
        return false;
    }
    input_hold_reset(&window->accept_hold);
    open_on_request(window, pairing);
    return true;
}

// --- Notification cards -----------------------------------------------------

constexpr uint64_t NOTICE_CARD_MS = 2500;      // PAIRING TIMED OUT / FAILED / a refusal stays this long (as the DVR's)...
constexpr uint64_t NOTICE_CARD_FADE_MS = 500;  // ...then fades out

static void add_notice_card(const Pairing* pairing, const Localization* strings, HudStack* stack, uint64_t now_ms)
{
    uint64_t since = 0;
    if (!pairing_notice_card(pairing, nullptr, &since) || since == 0 || now_ms < since ||
        now_ms - since >= NOTICE_CARD_MS + NOTICE_CARD_FADE_MS)
    {
        return;
    }
    Str text = Str::net_pair_failed;
    pairing_notice_card(pairing, &text, &since);
    HudCard card = {};
    hud_view_card_text(&card, piccolo_text(strings, text));
    card.since_ms = since;
    if (now_ms - since > NOTICE_CARD_MS)
    {
        card.alpha = 1.0f - static_cast<float>(now_ms - since - NOTICE_CARD_MS) / static_cast<float>(NOTICE_CARD_FADE_MS);
    }
    hud_view_add_card(stack, &card);
}

void pair_window_add_hud(const PairWindow* window, const Pairing* pairing, const Localization* strings, bool in_game,
                         bool touch, HudStack* stack, uint64_t now_ms)
{
    add_notice_card(pairing, strings, stack, now_ms);
    const NetPairOffer* offer = &pairing->offer;
    if (!offer->request || window->open || !in_game)
    {
        return;
    }
    // <NAME> WANTS TO PAIR / o [START] ACCEPT, the ring filling as it's held (hud_action.h).
    HudCard card = {};
    // (A long name is cut: the card clips its title at its edge anyway.)
    int written = std::snprintf(card.title, sizeof(card.title), "%s %s", offer->request_info.name,
                                piccolo_text(strings, Str::pair_wants));
    if (written < 0)
    {
        card.title[0] = '\0';
    }
    const InputHold* hold = &window->accept_hold;
    float fill = 0.0f;
    if (hold->since_ms != 0 && now_ms >= hold->since_ms)
    {
        fill = static_cast<float>(now_ms - hold->since_ms) / static_cast<float>(REMAP_PROMPT_HOLD_MS);
    }
    hud_action_line(&card, strings, HudAction::accept, piccolo_text(strings, Str::input_action_pad_start), touch, fill,
                    HUD_PRESS_PAIR);
    uint64_t since_ms = static_cast<uint64_t>(std::llround(offer->request_since * 1000.0));   // (the library's clock is seconds)
    card.since_ms = since_ms != 0 ? since_ms : now_ms;
    hud_view_add_card(stack, &card);
}

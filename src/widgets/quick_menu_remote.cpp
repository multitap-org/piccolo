// QUICK MENU > NETPLAY: PAIRING (one's own devices) and INVITE (a guest
// link). The panel's drawing of what TOOLS > PAIR, SETTINGS > NETWORK >
// DEVICES and TOOLS > NETPLAY do: their states, actions and applies
// (mockup: piccolo-agents docs/mockups/x1-quick-menu, 1).

#include <cmath>
#include <cstdio>
#include <cstring>

#include "android_activity.h"
#include "guest_session.h"
#include "net_caps_ui.h"
#include "net_window.h"
#include "piccolo_text.h"
#include "pixel_font.h"
#include "quick_menu_parts.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

constexpr float STEP = SIDE_PANEL_ROW + SIDE_PANEL_GAP;
constexpr float CHECK_BOX = 11.0f;          // a permission's box
constexpr float CODE_HEIGHT = 22.0f;        // a code's boxes
constexpr uint32_t CODE_GROUPS = 3;         // ... three digits each
constexpr uint32_t ONLINE_LIGHT = 0xFF3AD46Au;

static bool upright(const TouchUi* ui)
{
    return touch_ui_height(ui) > touch_ui_width(ui);
}

static float dim(const TouchUi* ui, const char* text, float x, float width, float y)
{
    return quick_text(ui, text, ui->palette.text_disabled, x, width, y);
}

static float plain(const TouchUi* ui, const char* text, float x, float width, float y)
{
    return quick_text(ui, text, ui->palette.text, x, width, y);
}

// "<prefix> <name>"
static float prefixed(const TouchUi* ui, QuickMenu* menu, const char* prefix, const char* name, float x, float width, float y)
{
    char* text = quick_frame_text(menu);
    std::snprintf(text, QUICK_MENU_TEXT_MAX, "%s %s", prefix, name);
    return plain(ui, text, x, width, y);
}

// A button across the panel.
static bool button(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const char* id, const char* label,
                   const char* help, bool enabled, bool first, TouchButton style, float x, float width, float* y)
{
    SidePanelItem entry;
    entry.label = label;
    entry.help = help;
    entry.enabled = enabled;
    entry.focus_now = first;
    entry.style = style;
    bool pressed = quick_item(ui, menu, frame, id, x, *y, width, &entry);
    *y += STEP;
    return pressed;
}

// Two, side by side when they fit. 1 the first, 2 the second, 0 neither.
static int32_t two_buttons(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const SidePanelItem* a,
                           const SidePanelItem* b, float x, float width, float* y)
{
    float half = std::floor((width - SIDE_PANEL_GAP) * 0.5f);
    bool beside = quick_pair_fits(ui, a->label, b->label, half);
    float each = beside ? half : width;
    int32_t pressed = 0;
    if (quick_item(ui, menu, frame, "##two_a", x, *y, each, a))
    {
        pressed = 1;
    }
    if (!beside)
    {
        *y += STEP;
    }
    if (quick_item(ui, menu, frame, "##two_b", beside ? x + width - half : x, *y, each, b))
    {
        pressed = 2;
    }
    *y += STEP;
    return pressed;
}

// The permissions, a box each; two to a row but upright. `*value` changes;
// `*asked`: one that needs the UNSIGNED BUILD question first (net_caps_ui.h).
static bool draw_caps(const TouchUi* ui, QuickMenu* menu, SidePanelFrame* frame, const Localization* strings, NetCaps choices,
                      bool signed_build, bool first, NetCaps* value, NetCaps* asked, float x, float width, float* y)
{
    if (choices == 0)
    {
        *y = plain(ui, piccolo_text(strings, Str::cap_none), x, width, *y);
        return false;
    }
    bool changed = false;
    uint32_t columns = upright(ui) ? 1 : 2;
    float each = columns == 1 ? width : std::floor((width - SIDE_PANEL_GAP) * 0.5f);
    uint32_t shown = 0;
    for (uint32_t i = 0; i < NET_CAP_COUNT; i++)
    {
        NetCaps bit = 1u << i;
        if ((choices & bit) == 0)
        {
            continue;
        }
        float left = shown % columns == 1 ? x + width - each : x;
        bool ticked = (*value & bit) != 0;
        const char* name = net_caps_ui_label(strings, bit);
        char id[16];
        std::snprintf(id, sizeof(id), "##cap%u", i);
        SidePanelItem entry;
        entry.name = name;
        entry.help = piccolo_text(strings, Str::net_device_grants_help);
        entry.style = TouchButton::plain;
        entry.focus_now = first && shown == 0;
        bool pressed = quick_item(ui, menu, frame, id, left, *y, each, &entry);
        float box_y = *y + std::floor((SIDE_PANEL_ROW - CHECK_BOX) * 0.5f);
        touch_ui_rect(ui, left + 2.0f, box_y, CHECK_BOX, CHECK_BOX, ui->palette.field_face);
        if (ticked)
        {
            touch_ui_text(ui, left + 5.0f, touch_ui_centered_text_y(ui, box_y, CHECK_BOX, TouchText::normal), "\xE2\x9C\x94",
                          ui->palette.text_highlight, TouchText::normal);
        }
        touch_ui_text_fit(ui, left + CHECK_BOX + 8.0f, touch_ui_centered_text_y(ui, *y, SIDE_PANEL_ROW, TouchText::normal),
                          each - CHECK_BOX - 8.0f, name, ui->palette.text, TouchText::normal);
        if (pressed && !ticked && !signed_build && (bit & (NET_CAP_SHARE | NET_CAP_SETTINGS)) != 0)
        {
            *asked = bit;
        }
        else if (pressed)
        {
            *value ^= bit;
            changed = true;
        }
        shown++;
        *y += shown % columns == 0 ? SIDE_PANEL_ROW : 0.0f;
    }
    *y += (shown % columns != 0 ? SIDE_PANEL_ROW : 0.0f) + SIDE_PANEL_GAP;
    return changed;
}

// A code, or what of it is typed, in three boxes.
static float draw_code(const TouchUi* ui, const char* code, float x, float width, float y)
{
    float each = std::floor((width - SIDE_PANEL_GAP * 2.0f) / static_cast<float>(CODE_GROUPS));
    size_t length = std::strlen(code);
    for (uint32_t g = 0; g < CODE_GROUPS; g++)
    {
        float left = x + static_cast<float>(g) * (each + SIDE_PANEL_GAP);
        touch_ui_rect(ui, left, y, each, CODE_HEIGHT, ui->palette.field_face);
        char digits[8] = {};
        size_t count = 0;
        for (size_t i = g * 3; i < length && i < (g + 1) * 3; i++)
        {
            digits[count] = code[i];
            digits[count + 1] = ' ';
            count += 2;
        }
        digits[count > 0 ? count - 1 : 0] = '\0';
        float text = touch_ui_text_width(ui, digits, TouchText::normal);
        touch_ui_text(ui, std::floor(left + (each - text) * 0.5f), touch_ui_centered_text_y(ui, y, CODE_HEIGHT, TouchText::normal),
                      digits, ui->palette.text_highlight, TouchText::normal);
    }
    return y + CODE_HEIGHT + SIDE_PANEL_GAP;
}

// The UNSIGNED BUILD question, about `name` (by `key`), coming back to the page it's on.
static void ask_unsigned(QuickMenu* menu, NetCaps cap, const char* name, const uint8_t* key)
{
    menu->ask_cap = cap;
    menu->ask_from = menu->sub;
    std::snprintf(menu->ask_name, sizeof(menu->ask_name), "%s", name);
    std::memcpy(menu->ask_key, key, NET_KEY_SIZE);
    quick_menu_open_sub(menu, QuickMenuSub::unsigned_build);
}

// ---------------------------------------------------------------------------
// PAIRING

static float draw_hub(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                      float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    SidePanelItem pairing;
    pairing.label = piccolo_text(strings, Str::quick_menu_pairing);
    pairing.help = piccolo_text(strings, Str::quick_menu_pairing_help);
    quick_sub_row(ui, menu, frame, QuickMenuSub::pairing, 0, &pairing, true, x, width, &y);
    SidePanelItem invite;
    invite.label = piccolo_text(strings, Str::quick_menu_invite);
    invite.help = piccolo_text(strings, Str::quick_menu_invite_help);
    if (quick_sub_row(ui, menu, frame, QuickMenuSub::invite, 0, &invite, false, x, width, &y))
    {
        action->press = QuickMenuPress::invite;   // (the game's title and picture for the link)
    }
    return y;
}

// "ONLINE" or "OFFLINE" ("": not known).
static const char* device_status(const Localization* strings, const NetWindowDevice* device)
{
    if (device->connected || device->online == 1)
    {
        return piccolo_text(strings, Str::net_online);
    }
    return device->online == 0 ? piccolo_text(strings, Str::net_offline) : "";
}

// GENERATE PAIRING CODE, PAIR A DEVICE, the devices.
static float draw_pairing(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                          float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    bool free = state->pair_window != nullptr && !state->pair_window->open;   // (else TOOLS > PAIR has it)
    const char* busy = piccolo_text(strings, Str::quick_menu_pair_busy);
    const Str labels[2] = {Str::pair_mode_code, Str::pair_mode_device};
    const Str helps[2] = {Str::quick_menu_code_help, Str::quick_menu_pair_help};
    const QuickMenuSub subs[2] = {QuickMenuSub::code, QuickMenuSub::discover};
    const QuickMenuPress presses[2] = {QuickMenuPress::pair_code, QuickMenuPress::pair_device};
    for (uint32_t i = 0; i < 2; i++)
    {
        SidePanelItem entry;
        entry.label = piccolo_text(strings, labels[i]);
        entry.help = free ? piccolo_text(strings, helps[i]) : busy;
        entry.enabled = free;
        if (quick_sub_row(ui, menu, frame, subs[i], 0, &entry, i == 0, x, width, &y))
        {
            action->press = presses[i];
        }
    }
    y = dim(ui, piccolo_text(strings, Str::net_section_devices), x, width, y);
    const NetWindowState* net = state->net;
    if (net == nullptr || net->devices.empty())
    {
        return dim(ui, piccolo_text(strings, Str::net_no_devices), x, width, y);
    }
    if (net->devices_unreadable)
    {
        y = plain(ui, piccolo_text(strings, Str::net_devices_unreadable), x, width, y);
    }
    for (size_t i = 0; i < net->devices.size(); i++)
    {
        const NetWindowDevice* device = &net->devices[i];
        bool online = device->connected || device->online == 1;
        char* name = quick_frame_text(menu);
        std::snprintf(name, QUICK_MENU_TEXT_MAX, "   %s", device->record.name.c_str());   // (room for the light)
        SidePanelItem entry;
        entry.label = name;
        entry.name = device->record.name.c_str();
        entry.detail = device_status(strings, device);
        entry.help = piccolo_text(strings, Str::quick_menu_device_row_help);
        float row_y = y;
        bool opened = quick_sub_row(ui, menu, frame, QuickMenuSub::device, static_cast<uint32_t>(i), &entry, false, x, width, &y);
        touch_ui_rect(ui, x + 7.0f, row_y + 6.0f, 5.0f, 5.0f, online ? ONLINE_LIGHT : ui->palette.field_face);
        if (opened)
        {
            std::memcpy(menu->device_key, device->record.key, NET_KEY_SIZE);
            std::snprintf(menu->title, sizeof(menu->title), "%s", device->record.name.c_str());
        }
    }
    return y;
}

// A paired device: what it may use here, DISCONNECT, FORGET.
static float draw_device(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                         float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const NetWindowState* net = state->net;
    const NetWindowDevice* device = nullptr;
    for (size_t i = 0; net != nullptr && i < net->devices.size(); i++)
    {
        device = std::memcmp(net->devices[i].record.key, menu->device_key, NET_KEY_SIZE) == 0 ? &net->devices[i] : device;
    }
    if (device == nullptr)
    {
        quick_menu_back(menu);   // it's gone
        return y;
    }
    const NetTrustedDevice* record = &device->record;
    const char* status = device_status(strings, device);
    char* line = quick_frame_text(menu);
    std::snprintf(line, QUICK_MENU_TEXT_MAX, "%s%s%s", net_caps_ui_kind(strings, record->kind),
                  status[0] != '\0' ? " \xC2\xB7 " : "", status);
    y = plain(ui, line, x, width, y);
    if (!record->signed_build)
    {
        y = quick_text(ui, piccolo_text(strings, Str::unsigned_build), NET_CAPS_UI_UNSIGNED_TEXT, x, width, y);
    }
    y = dim(ui, piccolo_text(strings, Str::pair_granted_here), x, width, y);
    // What it uses and we offer, and all it's granted now (net_window.cpp).
    NetCaps choices = (net_app_kind_uses(record->kind) & net->offers) | record->grants;
    NetCaps value = record->grants & choices;
    NetCaps asked = 0;
    if (draw_caps(ui, menu, frame, strings, choices, record->signed_build, true, &value, &asked, x, width, &y))
    {
        action->net.set_grants = true;
        action->net.grants = value;
        std::memcpy(action->net.key, record->key, NET_KEY_SIZE);
    }
    if (asked != 0)
    {
        ask_unsigned(menu, asked, record->name.c_str(), record->key);
        return y;
    }
    uint32_t peer = NET_MAX_PEERS;
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        peer = net->peers[i].connected && std::memcmp(net->peers[i].key, record->key, NET_KEY_SIZE) == 0 ? i : peer;
    }
    SidePanelItem disconnect;
    disconnect.label = piccolo_text(strings, Str::net_device_disconnect);
    disconnect.help = piccolo_text(strings, Str::net_device_disconnect_help);
    disconnect.enabled = peer < NET_MAX_PEERS;
    disconnect.centered = true;
    SidePanelItem forget;
    forget.label = piccolo_text(strings, Str::net_device_forget);
    forget.help = piccolo_text(strings, Str::net_device_forget_help);
    forget.centered = true;
    int32_t pressed = two_buttons(ui, menu, frame, &disconnect, &forget, x, width, &y);
    if (pressed == 1)
    {
        action->net.disconnect = true;
        action->net.disconnect_peer = peer;
        std::memcpy(action->net.disconnect_key, record->key, NET_KEY_SIZE);
    }
    else if (pressed == 2)
    {
        action->net.forget = true;
        std::memcpy(action->net.key, record->key, NET_KEY_SIZE);
    }
    return y;
}

// GENERATE PAIRING CODE (and PAIRED WITH after it).
static float draw_generate(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                           float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const PairWindowState* pair = state->pair;
    const NetPairOffer* offer = &state->pairing->offer;
    PairWindowAction* press = &action->pair;
    if (!pair->network)
    {
        char off[128];
        net_window_off_text(strings, pair->network_enabled, pair->port, off, sizeof(off));   // LISTEN FAILED ON PORT n
        y = dim(ui, off, x, width, y);
        if (!pair->network_enabled && button(ui, menu, frame, "##enable", piccolo_text(strings, Str::net_enable_network), nullptr,
                                             true, true, TouchButton::normal, x, width, &y))
        {
            press->press = PairWindowPress::enable_network;
        }
        return y;
    }
    if (offer->done)
    {
        y = prefixed(ui, menu, piccolo_text(strings, Str::pair_done), state->pairing->done_name.c_str(), x, width, y);
        // UNSIGNED BUILD as draw_paired says it: one device, one answer in every flow.
        if (!offer->done_signed)
        {
            y = quick_text(ui, piccolo_text(strings, Str::unsigned_build), NET_CAPS_UI_UNSIGNED_TEXT, x, width, y);
        }
        y = dim(ui, piccolo_text(strings, Str::pair_granted_here), x, width, y);
        char* here = quick_frame_text(menu);
        net_caps_ui_list(strings, offer->done_here, here, QUICK_MENU_TEXT_MAX);
        y = plain(ui, here, x, width, y);
        if (button(ui, menu, frame, "##close", piccolo_text(strings, Str::pair_close), nullptr, true, true, TouchButton::normal, x,
                   width, &y))
        {
            press->press = PairWindowPress::close;
        }
        return y;
    }
    if (!offer->shown && state->pairing->shown_gone != NetPairNotice::none)
    {
        y = dim(ui, piccolo_text(strings, pairing_shown_gone_text(state->pairing)), x, width, y);
        if (button(ui, menu, frame, "##new_code", piccolo_text(strings, Str::pair_new_code), nullptr, true, true,
                   TouchButton::normal, x, width, &y))
        {
            press->press = PairWindowPress::new_code;
        }
        return y;
    }
    if (!offer->shown)
    {
        press->press = PairWindowPress::show;
    }
    y = prefixed(ui, menu, piccolo_text(strings, Str::pair_type_this_on), piccolo_text(strings, Str::pair_other_device), x, width, y);
    y = draw_code(ui, offer->shown_code, x, width, y);
    y = dim(ui, piccolo_text(strings, Str::pair_permissions), x, width, y);
    // Nobody yet, so nothing to warn about (pair_window.cpp).
    NetCaps grants = offer->shown_grants;
    NetCaps asked = 0;
    if (draw_caps(ui, menu, frame, strings, pair->offers, true, true, &grants, &asked, x, width, &y))
    {
        press->shown_grants = true;
        press->shown_grants_value = grants;
    }
    char* waiting = quick_frame_text(menu);
    std::snprintf(waiting, QUICK_MENU_TEXT_MAX, "%s %s \xC2\xB7 %s", piccolo_text(strings, Str::pair_waiting_for),
                  piccolo_text(strings, Str::pair_other_device), piccolo_text(strings, Str::pair_wait_minutes));
    y = dim(ui, waiting, x, width, y);
    if (!pair->internet && button(ui, menu, frame, "##internet", piccolo_text(strings, Str::net_enable_internet), nullptr, true,
                                  false, TouchButton::normal, x, width, &y))
    {
        press->press = PairWindowPress::enable_internet;
    }
    if (button(ui, menu, frame, "##cancel", piccolo_text(strings, Str::pair_cancel), nullptr, true, false, TouchButton::ghost, x,
               width, &y))
    {
        press->press = PairWindowPress::cancel;
    }
    return y;
}

// PAIR A DEVICE: the devices on this network, then ENTER A CODE. A press pairs.
static float draw_discover(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                           float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const PairWindowState* pair = state->pair;
    if (pair->link == nullptr)
    {
        return dim(ui, piccolo_text(strings, Str::pair_network_error), x, width, y);
    }
    y = dim(ui, piccolo_text(strings, Str::pair_discover), x, width, y);
    if (state->pairing->try_.notice == NetPairNotice::refused)
    {
        y = dim(ui, piccolo_text(strings, pairing_try_notice_text(state->pairing)), x, width, y);   // why the last try was refused
    }
    uint32_t shown = 0;
    for (size_t i = 0; i < pair->link->found.size(); i++)
    {
        const NetFoundDevice* found = &pair->link->found[i];
        if (!pair_window_lists(pair, found))
        {
            continue;   // nothing we use, nor uses what we offer
        }
        char id[24];
        std::snprintf(id, sizeof(id), "##found%u", static_cast<uint32_t>(i));
        char* name = quick_frame_text(menu);
        std::snprintf(name, QUICK_MENU_TEXT_MAX, "%s", found->name.c_str());
        SidePanelItem entry;
        entry.label = name;
        entry.detail = found->paired ? piccolo_text(strings, Str::pair_paired) : net_caps_ui_kind(strings, found->kind);
        entry.enabled = !found->paired;
        entry.help = piccolo_text(strings, found->paired ? Str::pair_already_paired : Str::quick_menu_pair_with_help);
        entry.focus_now = shown == 0;
        if (quick_item(ui, menu, frame, id, x, y, width, &entry))
        {
            action->pair.pick = true;
            action->pair.picked = *found;
            action->pair.press = PairWindowPress::pair;
        }
        y += STEP;
        shown++;
    }
    if (shown == 0)
    {
        y = dim(ui, piccolo_text(strings, Str::pair_no_local_devices), x, width, y);
    }
    SidePanelItem enter;
    enter.label = piccolo_text(strings, Str::pair_enter_code);
    enter.help = piccolo_text(strings, Str::quick_menu_enter_code_help);
    enter.opens = true;
    enter.focus_now = shown == 0;
    if (quick_item(ui, menu, frame, "##enter_code", x, y, width, &enter))
    {
        action->pair_with_code = true;
        action->pair.press = PairWindowPress::pair;
    }
    return y + STEP;
}

// The keyboard's digits, BACKSPACE and Enter.
static void typing_keys(QuickMenuAction* action)
{
    if (ui_toolkit_wants_text())
    {
        return;
    }
    for (uint32_t digit = 0; digit <= 9; digit++)
    {
        RetroUiKey key = static_cast<RetroUiKey>(static_cast<int32_t>(RetroUiKey::digit_0) + static_cast<int32_t>(digit));
        if (retro_ui_key_pressed(key, false))
        {
            action->type_digit = static_cast<int32_t>(digit);
        }
    }
    action->type_delete = action->type_delete || retro_ui_key_pressed(RetroUiKey::backspace, true);
}

// The code shown on the other device: the numbers to press are in the panel.
static float draw_typing(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                         float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const NetPairTry* attempt = &state->pairing->try_;
    const char* who = attempt->internet && attempt->host.name[0] == '\0' ? piccolo_text(strings, Str::pair_other_device)
                                                                         : attempt->host.name;
    y = prefixed(ui, menu, piccolo_text(strings, Str::pair_type_shown_on), who, x, width, y);
    if (attempt->wrong)
    {
        y = dim(ui, piccolo_text(strings, pairing_wrong_code_text()), x, width, y);
    }
    const char* typed = state->pair_window->typed;
    y = draw_code(ui, typed, x, width, y);
    bool editable = attempt->step == NetPairStep::typing;
    bool ready = attempt->internet || attempt->code_asked;   // on this network the device must have popped its code up
    const uint32_t columns = 5;
    float each = std::floor((width - SIDE_PANEL_GAP * static_cast<float>(columns - 1)) / static_cast<float>(columns));
    for (uint32_t i = 0; i < 10; i++)
    {
        uint32_t digit = (i + 1) % 10;
        char id[24];
        std::snprintf(id, sizeof(id), "##digit%u", digit);
        char* label = quick_frame_text(menu);
        std::snprintf(label, QUICK_MENU_TEXT_MAX, "%u", digit);
        SidePanelItem key;
        key.label = label;
        key.help = piccolo_text(strings, Str::quick_menu_digit_help);
        key.enabled = editable;
        key.centered = true;
        key.first_tap_acts = true;
        key.focus_now = i == 0;
        float key_x = x + static_cast<float>(i % columns) * (each + SIDE_PANEL_GAP);
        if (quick_item(ui, menu, frame, id, key_x, y + STEP * static_cast<float>(i / columns), each, &key))
        {
            action->type_digit = static_cast<int32_t>(digit);
        }
    }
    y += STEP * 2.0f;
    SidePanelItem erase;
    erase.label = piccolo_text(strings, Str::quick_menu_delete_digit);
    erase.help = piccolo_text(strings, Str::quick_menu_delete_digit_help);
    erase.enabled = editable && typed[0] != '\0';
    erase.centered = true;
    erase.first_tap_acts = true;
    SidePanelItem submit;
    submit.label = piccolo_text(strings, Str::pair_button);
    submit.enabled = editable && ready && net_pair_code_valid(typed);
    submit.centered = true;
    submit.first_tap_acts = true;
    int32_t pressed = two_buttons(ui, menu, frame, &erase, &submit, x, width, &y);
    action->type_delete = pressed == 1;
    if (pressed == 2)
    {
        action->pair.press = PairWindowPress::submit;
    }
    if (editable)
    {
        typing_keys(action);
    }
    if (!editable || !ready)
    {
        y = prefixed(ui, menu, piccolo_text(strings, Str::pair_waiting_for), who, x, width, y);
    }
    return y;
}

// PAIRED WITH, after the code typed here: what the device may use.
static float draw_paired(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                         float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const NetPairTry* attempt = &state->pairing->try_;
    y = prefixed(ui, menu, piccolo_text(strings, Str::pair_done), attempt->host.name, x, width, y);
    if (!attempt->host_signed)
    {
        y = quick_text(ui, piccolo_text(strings, Str::unsigned_build), NET_CAPS_UI_UNSIGNED_TEXT, x, width, y);
    }
    y = dim(ui, piccolo_text(strings, Str::pair_granted_here), x, width, y);
    NetCaps ticks = state->pairing->ticks;
    NetCaps asked = 0;
    if (draw_caps(ui, menu, frame, strings, attempt->host.uses & state->pair->offers, attempt->host_signed, true, &ticks, &asked, x,
                  width, &y))
    {
        action->pair.ticks_changed = true;
        action->pair.ticks = ticks;
    }
    if (asked != 0)
    {
        ask_unsigned(menu, asked, attempt->host.name, attempt->host_key);
        return y;
    }
    if (button(ui, menu, frame, "##done", piccolo_text(strings, Str::pair_done_button), nullptr, true, false, TouchButton::primary, x,
               width, &y))
    {
        action->pair.press = PairWindowPress::done;
    }
    return y;
}

// UNSIGNED BUILD: granted only on GRANT ANYWAY, to the device asked about.
static float draw_unsigned(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                           float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    char* runs = quick_frame_text(menu);
    std::snprintf(runs, QUICK_MENU_TEXT_MAX, "%.200s %s", menu->ask_name, piccolo_text(strings, Str::unsigned_runs));
    y = quick_text(ui, runs, NET_CAPS_UI_UNSIGNED_TEXT, x, width, y);
    y = plain(ui, piccolo_text(strings, menu->ask_cap == NET_CAP_SETTINGS ? Str::unsigned_settings : Str::unsigned_share), x, width, y);
    y = quick_text(ui, piccolo_text(strings, Str::unsigned_trust), NET_CAPS_UI_UNSIGNED_TEXT, x, width, y);
    if (button(ui, menu, frame, "##unsigned_no", piccolo_text(strings, Str::unsigned_cancel), nullptr, true, true,
               TouchButton::normal, x, width, &y))
    {
        quick_menu_back(menu);
        return y;
    }
    if (!button(ui, menu, frame, "##unsigned_yes", piccolo_text(strings, Str::unsigned_grant), nullptr, true, false,
                TouchButton::ghost, x, width, &y))
    {
        return y;
    }
    const NetPairTry* attempt = &state->pairing->try_;
    if (menu->ask_from == QuickMenuSub::paired && attempt->step == NetPairStep::done &&
        std::memcmp(menu->ask_key, attempt->host_key, NET_KEY_SIZE) == 0)
    {
        action->pair.ticks_changed = true;
        action->pair.ticks = state->pairing->ticks | menu->ask_cap;
    }
    for (size_t i = 0; menu->ask_from == QuickMenuSub::device && state->net != nullptr && i < state->net->devices.size(); i++)
    {
        const NetTrustedDevice* record = &state->net->devices[i].record;
        if (std::memcmp(menu->ask_key, record->key, NET_KEY_SIZE) == 0)
        {
            action->net.set_grants = true;
            action->net.grants = record->grants | menu->ask_cap;
            std::memcpy(action->net.key, record->key, NET_KEY_SIZE);
        }
    }
    quick_menu_back(menu);
    return y;
}

// ---------------------------------------------------------------------------
// INVITE

// "PLAYER, PORT 2" or "SPECTATOR"; in a netplay room "GBA 2 · PLAYING", as in the window.
static const char* guest_role(QuickMenu* menu, const QuickMenuState* state, const NetplayRoomGuest* guest)
{
    const Localization* strings = state->strings;
    if (netplay_room_has_seats(state->session, &state->guest))
    {
        char* text = quick_frame_text(menu);
        netplay_room_role(&state->guest, guest, text, QUICK_MENU_TEXT_MAX);
        return text;
    }
    if (guest->port == INPUT_NO_PORT)
    {
        return piccolo_text(strings, Str::guests_watch);
    }
    char* text = quick_frame_text(menu);
    std::snprintf(text, QUICK_MENU_TEXT_MAX, "%s %d", piccolo_text(strings, Str::guests_player_port), guest->port + 1);
    return text;
}

// PLAYERS' and SPECTATORS' lists: 0 to NET_GUEST_MAX_SEATS (the session
// keeps them to eight together and at least one seat).
static float draw_invite_list(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                              float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const GuestSession* session = state->session;
    bool players = menu->picker == QuickMenuPicker::players;
    y = quick_picker_title(ui, piccolo_text(strings, players ? Str::guests_players : Str::guests_spectators), x, width, y);
    const char* help = piccolo_text(strings, players ? Str::quick_menu_players_help : Str::quick_menu_spectators_help);
    int32_t now = players ? session->players : session->spectators;
    for (int32_t count = 0; count <= static_cast<int32_t>(NET_GUEST_MAX_SEATS); count++)
    {
        char* label = quick_frame_text(menu);
        std::snprintf(label, QUICK_MENU_TEXT_MAX, "%d", count);
        if (quick_choice_item(ui, menu, frame, static_cast<uint32_t>(count), label, help, count == now, x, width, &y))
        {
            action->guest.seats_changed = true;
            action->guest.players = players ? count : session->players;
            action->guest.spectators = players ? session->spectators : count;
            quick_menu_close_picker(menu);
        }
    }
    return y;
}

// MODE's list: the modes that work now. Picking another one with a room live
// closes it and creates a new one (guest_apply).
static float draw_mode_list(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                            float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    y = quick_picker_title(ui, piccolo_text(strings, Str::guests_mode), x, width, y);
    GuestSessionMode now = netplay_room_mode(state->session, &state->guest);
    for (uint32_t i = 0; i < NETPLAY_ROOM_MODES; i++)
    {
        GuestSessionMode mode = NETPLAY_ROOM_MODE_ORDER[i];
        if (!netplay_room_mode_offered(state->session, &state->guest, mode))
        {
            continue;
        }
        if (quick_choice_item(ui, menu, frame, i, piccolo_text(strings, netplay_room_mode_name(mode)),
                              piccolo_text(strings, netplay_room_mode_text(mode)), mode == now, x, width, &y))
        {
            if (mode != now)
            {
                action->guest.mode_changed = true;
                action->guest.mode = mode;
            }
            quick_menu_close_picker(menu);
        }
    }
    return y;
}

// ROOM's list, before the room is made.
static float draw_room_list(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                            float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    y = quick_picker_title(ui, piccolo_text(strings, Str::guests_room), x, width, y);
    for (uint32_t i = 0; i < 2; i++)
    {
        bool is_public = i == 1;
        if (quick_choice_item(ui, menu, frame, i, piccolo_text(strings, is_public ? Str::guests_public : Str::guests_private),
                              piccolo_text(strings, is_public ? Str::guests_public_help : Str::guests_private_help),
                              is_public == state->session->want_public, x, width, &y))
        {
            action->guest.public_changed = true;
            action->guest.is_public = is_public;
            quick_menu_close_picker(menu);
        }
    }
    return y;
}

// The link as a QR, its end under it (the beginning is always the same).
// Pressed, or the west button tapped on it: Android's share sheet, elsewhere
// the clipboard (Andrés, 2026-12-04). Android TV usually has nothing that takes
// a shared text: the clipboard there too, and the help doesn't offer SHARE.
static float draw_link(const TouchUi* ui, QuickMenu* menu, const Localization* strings, SidePanelFrame* frame,
                       const char* link_text, bool clipboard, bool fresh, float x, float width, float y, QuickMenuAction* action)
{
    qr_view_set_text(&menu->link_qr, link_text);
    int32_t modules = qr_view_size(&menu->link_qr);
    const int32_t quiet = 4;   // the quiet zone scanners want
    float inner = width - 2.0f * SIDE_PANEL_MARGIN;
    float module = modules > 0 ? std::floor(inner / static_cast<float>(modules + 2 * quiet)) : 0.0f;
    module = module > 4.0f ? 4.0f : module;   // a phone reads it from across a table
    float side = module * static_cast<float>(modules + 2 * quiet);
    const float name_height = 13.0f;
    const float text_height = 13.0f;
    float row = name_height + side + text_height + 6.0f;

    SidePanelItem link;
    link.name = piccolo_text(strings, Str::guests_link);
    link.help = piccolo_text(strings, !clipboard                    ? Str::guests_no_clipboard
                                      : android_activity_can_share() ? Str::quick_menu_link_help_share
                                                                   : Str::quick_menu_link_help);
    link.focus_now = fresh;
    bool pressed = side_panel_item(ui, &menu->panel, frame, "##link", x, y, width, row, &link);
    if (pressed || (frame->item_focused && menu->pad_alternate))
    {
        action->guest.share_link = true;
    }
    touch_ui_text(ui, x + SIDE_PANEL_MARGIN, y + 4.0f, link.name, ui->palette.text, TouchText::normal);
    if (module > 0.0f)
    {
        float left = std::floor(x + (width - side) * 0.5f);
        float top = y + name_height + 2.0f;
        touch_ui_rect(ui, left, top, side, side, 0xFFFFFFFFu);
        for (int32_t my = 0; my < modules; my++)
        {
            for (int32_t mx = 0; mx < modules; mx++)
            {
                int32_t start = mx;
                while (mx < modules && qr_view_dark(&menu->link_qr, mx, my))
                {
                    mx++;
                }
                if (mx > start)   // a run of dark modules as one rectangle
                {
                    touch_ui_rect(ui, left + static_cast<float>(start + quiet) * module, top + static_cast<float>(my + quiet) * module,
                                  static_cast<float>(mx - start) * module, module, 0xFF000000u);
                }
            }
        }
    }
    // No link text under it (Andrés, 2026-12-17): the QR, or a press to copy.
    return y + row + SIDE_PANEL_GAP;
}

// MODE (while there is one to choose), the link, PLAYERS and SPECTATORS (a
// netplay room has its seats instead), who is in.
static float draw_invite(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                         float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const GuestSession* session = state->session;
    const NetplayRoomState* guest = &state->guest;
    if (menu->picker == QuickMenuPicker::players || menu->picker == QuickMenuPicker::spectators)
    {
        return draw_invite_list(ui, menu, state, frame, x, width, y, action);
    }
    if (menu->picker == QuickMenuPicker::mode)
    {
        return draw_mode_list(ui, menu, state, frame, x, width, y, action);
    }
    if (menu->picker == QuickMenuPicker::room)
    {
        return draw_room_list(ui, menu, state, frame, x, width, y, action);
    }
    bool link_room = netplay_room_has_seats(session, guest);
    bool one_line = !upright(ui);
    if (netplay_room_has_modes(session, guest))
    {
        GuestSessionMode mode = netplay_room_mode(session, guest);
        char* help = quick_frame_text(menu);
        netplay_room_mode_help(session, guest, mode, help, QUICK_MENU_TEXT_MAX);
        y = quick_choice_row(ui, menu, frame, QuickMenuPicker::mode, 0, piccolo_text(strings, Str::guests_mode),
                             piccolo_text(strings, netplay_room_mode_name(mode)),
                             help, false, one_line, x, width, y);
    }
    if (session->live)
    {
        char* listed = quick_frame_text(menu);
        netplay_room_listed(session, guest, listed, QUICK_MENU_TEXT_MAX);
        y = prefixed(ui, menu, piccolo_text(strings, Str::guests_room), listed, x, width, y);
    }
    else
    {
        Str room = session->want_public ? Str::guests_public : Str::guests_private;
        Str room_help = session->want_public ? Str::guests_public_help : Str::guests_private_help;
        y = quick_choice_row(ui, menu, frame, QuickMenuPicker::room, 0, piccolo_text(strings, Str::guests_room),
                             piccolo_text(strings, room), piccolo_text(strings, room_help), false, one_line, x, width, y);
    }
    bool ready = netplay_room_has_link(session);
    bool fresh = menu->back_to == QuickMenuPicker::none && menu->sub_from == QuickMenuSub::none;
    if (ready)
    {
        y = draw_link(ui, menu, strings, frame, session->link_text, guest->clipboard, fresh, x, width, y, action);
    }
    else
    {
        const char* none = session->live ? netplay_room_link_help(session, guest) : piccolo_text(strings, Str::guests_no_link);
        y = dim(ui, none, x, width, y);
    }
    if (!link_room)
    {
        char* players = quick_frame_text(menu);
        std::snprintf(players, QUICK_MENU_TEXT_MAX, "%d", session->players);
        char* spectators = quick_frame_text(menu);
        std::snprintf(spectators, QUICK_MENU_TEXT_MAX, "%d", session->spectators);
        y = quick_choice_row(ui, menu, frame, QuickMenuPicker::players, 0, piccolo_text(strings, Str::guests_players), players,
                             piccolo_text(strings, Str::quick_menu_players_help), false, one_line, x, width, y);
        y = quick_choice_row(ui, menu, frame, QuickMenuPicker::spectators, 0, piccolo_text(strings, Str::guests_spectators),
                             spectators, piccolo_text(strings, Str::quick_menu_spectators_help), false, one_line, x, width, y);
    }
    if (session->live)
    {
        char* count = quick_frame_text(menu);
        if (link_room)
        {
            netplay_room_seat_count(guest, count, QUICK_MENU_TEXT_MAX);
        }
        else
        {
            netplay_room_count(guest, session->players, session->spectators, count, QUICK_MENU_TEXT_MAX);
        }
        y = dim(ui, count, x, width, y);
    }
    // Who asks to join comes first: it waits for an answer.
    for (uint32_t i = 0; session->live && i < guest->ask_count; i++)
    {
        const NetplayRoomAsk* ask = &guest->asks[i];
        SidePanelItem row;
        char* name = quick_frame_text(menu);
        std::snprintf(name, QUICK_MENU_TEXT_MAX, "%s", ask->name[0] != '\0' ? ask->name : "?");
        row.label = name;
        row.detail = piccolo_text(strings, Str::guests_ask_wants);
        row.help = piccolo_text(strings, Str::quick_menu_ask_help);
        if (quick_sub_row(ui, menu, frame, QuickMenuSub::ask, ask->peer, &row, false, x, width, &y))
        {
            menu->guest_peer = ask->peer;
            std::memcpy(menu->guest_key, ask->key, NET_KEY_SIZE);
            std::snprintf(menu->title, sizeof(menu->title), "%s", row.label);
        }
    }
    uint32_t present = 0;
    for (uint32_t i = 0; session->live && i < NET_MAX_PEERS; i++)
    {
        const NetplayRoomGuest* entry = &guest->guests[i];
        if (!entry->present)
        {
            continue;
        }
        present++;
        SidePanelItem row;
        char* name = quick_frame_text(menu);
        std::snprintf(name, QUICK_MENU_TEXT_MAX, "%s", entry->name[0] != '\0' ? entry->name : "?");
        row.label = name;
        row.detail = guest_role(menu, state, entry);
        row.help = piccolo_text(strings, Str::quick_menu_guest_help);
        if (quick_sub_row(ui, menu, frame, QuickMenuSub::guest, i, &row, false, x, width, &y))
        {
            menu->guest_peer = i;
            std::memcpy(menu->guest_key, entry->key, NET_KEY_SIZE);
            std::snprintf(menu->title, sizeof(menu->title), "%s", row.label);
        }
    }
    if (session->live && present == 0 && guest->ask_count == 0)
    {
        y = dim(ui, piccolo_text(strings, Str::guests_none), x, width, y);
    }
    if (guest->failures > 0)
    {
        char* line = quick_frame_text(menu);
        std::snprintf(line, QUICK_MENU_TEXT_MAX, "%s %u", piccolo_text(strings, Str::guests_failures), guest->failures);
        y = dim(ui, line, x, width, y);
    }
    NetplayRoomPress enable = netplay_room_enable(session, guest);
    if (enable == NetplayRoomPress::enable_network &&
        button(ui, menu, frame, "##enable_network", piccolo_text(strings, Str::net_enable_network), nullptr, true, false,
               TouchButton::normal, x, width, &y))
    {
        action->guest.press = enable;
    }
    if (enable == NetplayRoomPress::enable_internet &&
        button(ui, menu, frame, "##enable_internet", piccolo_text(strings, Str::net_enable_internet), nullptr, true, false,
               TouchButton::normal, x, width, &y))
    {
        action->guest.press = enable;
    }
    // CREATE ROOM, or REFRESH LINK while the room has one.
    const char* make_help = netplay_room_create_help(session, guest);
    bool may_make = netplay_room_create_blocked(session, guest) == nullptr;
    if (session->live)
    {
        make_help = ready ? piccolo_text(strings, Str::guests_new_tip) : netplay_room_link_help(session, guest);
        may_make = ready;
    }
    if (button(ui, menu, frame, "##make_link", piccolo_text(strings, session->live ? Str::guests_new : Str::guests_make), make_help,
               may_make, fresh && !ready, TouchButton::normal, x, width, &y))
    {
        action->guest.press = session->live ? NetplayRoomPress::new_link : NetplayRoomPress::create;
    }
    if (session->live && button(ui, menu, frame, "##stop", piccolo_text(strings, Str::guests_end),
                                piccolo_text(strings, Str::guests_end_help), true, false, TouchButton::ghost, x, width, &y))
    {
        action->guest.press = NetplayRoomPress::close;
    }
    return y;
}

// A guest: KICK and BAN.
static float draw_guest(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                        float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const NetplayRoomGuest* guest = menu->guest_peer < NET_MAX_PEERS ? &state->guest.guests[menu->guest_peer] : nullptr;
    if (guest == nullptr || !guest->present || std::memcmp(guest->key, menu->guest_key, NET_KEY_SIZE) != 0)
    {
        quick_menu_back(menu);   // gone
        return y;
    }
    y = plain(ui, guest_role(menu, state, guest), x, width, y);
    SidePanelItem kick;
    kick.label = piccolo_text(strings, Str::guests_kick);
    kick.help = piccolo_text(strings, Str::guests_kick_tip);
    kick.centered = true;
    kick.focus_now = true;
    SidePanelItem ban;
    ban.label = piccolo_text(strings, Str::guests_ban);
    ban.help = piccolo_text(strings, Str::guests_ban_tip);
    ban.centered = true;
    int32_t pressed = two_buttons(ui, menu, frame, &kick, &ban, x, width, &y);
    if (pressed != 0)
    {
        action->guest.kick = pressed == 1;
        action->guest.ban = pressed == 2;
        action->guest.kick_peer = menu->guest_peer;
        std::memcpy(action->guest.kick_key, menu->guest_key, NET_KEY_SIZE);
    }
    return y;
}

// A device asking to join: ACCEPT and REFUSE.
static float draw_ask(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                      float width, float y, QuickMenuAction* action)
{
    const Localization* strings = state->strings;
    const NetplayRoomAsk* ask = nullptr;
    for (uint32_t i = 0; i < state->guest.ask_count && ask == nullptr; i++)
    {
        const NetplayRoomAsk* one = &state->guest.asks[i];
        ask = one->peer == menu->guest_peer && std::memcmp(one->key, menu->guest_key, NET_KEY_SIZE) == 0 ? one : nullptr;
    }
    if (ask == nullptr)
    {
        quick_menu_back(menu);   // answered, or gone
        return y;
    }
    if (ask->game[0] != '\0')
    {
        char* with = quick_frame_text(menu);
        std::snprintf(with, QUICK_MENU_TEXT_MAX, piccolo_text(strings, Str::guests_ask_joins_with), ask->game);
        y = plain(ui, with, x, width, y);
    }
    else
    {
        y = plain(ui, piccolo_text(strings, Str::guests_ask_wants), x, width, y);
    }
    char* accept_help = quick_frame_text(menu);
    std::snprintf(accept_help, QUICK_MENU_TEXT_MAX, piccolo_text(strings, Str::guests_ask_accept_tip),
                  ask->name[0] != '\0' ? ask->name : "?");
    SidePanelItem accept;
    accept.label = piccolo_text(strings, Str::guests_ask_accept);
    accept.help = accept_help;
    accept.centered = true;
    accept.focus_now = true;
    SidePanelItem refuse;
    refuse.label = piccolo_text(strings, Str::guests_ask_refuse);
    refuse.help = piccolo_text(strings, Str::guests_ask_refuse_tip);
    refuse.centered = true;
    int32_t pressed = two_buttons(ui, menu, frame, &accept, &refuse, x, width, &y);
    if (pressed != 0)
    {
        action->guest.answer = true;
        action->guest.answer_accept = pressed == 1;
        action->guest.answer_peer = ask->peer;
        std::memcpy(action->guest.answer_key, ask->key, NET_KEY_SIZE);
        quick_menu_back(menu);
    }
    return y;
}

// ---------------------------------------------------------------------------

float quick_menu_draw_remote(const TouchUi* ui, QuickMenu* menu, const QuickMenuState* state, SidePanelFrame* frame, float x,
                             float width, float y, QuickMenuAction* action)
{
    bool pairing = state->pairing != nullptr && state->pair != nullptr && state->pair_window != nullptr;
    switch (menu->sub)
    {
    case QuickMenuSub::pairing:
        return draw_pairing(ui, menu, state, frame, x, width, y, action);
    case QuickMenuSub::device:
        return draw_device(ui, menu, state, frame, x, width, y, action);
    case QuickMenuSub::code:
        return pairing ? draw_generate(ui, menu, state, frame, x, width, y, action) : y;
    case QuickMenuSub::discover:
        return pairing ? draw_discover(ui, menu, state, frame, x, width, y, action) : y;
    case QuickMenuSub::typing:
        return pairing ? draw_typing(ui, menu, state, frame, x, width, y, action) : y;
    case QuickMenuSub::paired:
        return pairing ? draw_paired(ui, menu, state, frame, x, width, y, action) : y;
    case QuickMenuSub::unsigned_build:
        return pairing ? draw_unsigned(ui, menu, state, frame, x, width, y, action) : y;
    case QuickMenuSub::invite:
        return state->session != nullptr ? draw_invite(ui, menu, state, frame, x, width, y, action) : y;
    case QuickMenuSub::guest:
        return draw_guest(ui, menu, state, frame, x, width, y, action);
    case QuickMenuSub::ask:
        return state->session != nullptr ? draw_ask(ui, menu, state, frame, x, width, y, action) : y;
    case QuickMenuSub::none:
    case QuickMenuSub::settings:
    case QuickMenuSub::shaders:
    case QuickMenuSub::count:
        break;
    }
    return draw_hub(ui, menu, state, frame, x, width, y, action);
}

#include "web_network.h"

#include <cstdio>
#include <cstring>

#include "net_caps_ui.h"
#include "piccolo_text.h"

static std::string spaced(const char* first, const char* second)
{
    return std::string(first) + " " + second;
}

// A permission's checkbox: `key` and its number. An unsigned build's asks first,
// as the window's red question.
static void permission_row(const Localization* strings, WebPageSection* section, const char* key, uint32_t cap,
                           NetCaps choices, NetCaps value, const char* name, NetAppKind kind, bool signed_build)
{
    NetCaps bit = 1u << cap;
    WebPageRow* row = web_page_row(section, WebRowType::boolean, (key + std::to_string(cap)).c_str(),
                                   net_caps_ui_label(strings, bit), "");
    row->value = (value & bit) != 0 ? "true" : "false";
    row->enabled = (choices & bit) != 0;
    if (!row->enabled)
    {
        char help[160];
        std::snprintf(help, sizeof(help), piccolo_text(strings, Str::net_cap_not_used), net_caps_ui_kind(strings, kind));
        row->help = help;
    }
    else if (!signed_build && (bit & NET_CAPS_UNSIGNED_OFF) != 0)
    {
        char question[1024];
        net_caps_ui_unsigned_text(strings, name, bit, question, sizeof(question));
        row->confirm = question;
    }
}

// "pair:shown:2" -> 2, when `key` starts with "pair:shown:".
static bool permission_of(const char* key, const char* start, NetCaps* bit)
{
    uint32_t cap = 0;
    char after = '\0';
    if (std::strncmp(key, start, std::strlen(start)) != 0 ||
        std::sscanf(key + std::strlen(start), "%u%c", &cap, &after) != 1 || cap >= NET_CAP_COUNT)
    {
        return false;
    }
    *bit = 1u << cap;
    return true;
}

static NetCaps with(NetCaps caps, NetCaps bit, const char* text)
{
    return std::strcmp(text, "true") == 0 ? caps | bit : caps & ~bit;
}

static std::string kind_line(const Localization* strings, NetAppKind kind, bool signed_build)
{
    std::string line = net_caps_ui_kind(strings, kind);
    return signed_build ? line : line + " \xC2\xB7 " + piccolo_text(strings, Str::unsigned_build);
}

static std::string caps_line(const Localization* strings, NetCaps caps)
{
    char list[256];
    net_caps_ui_list(strings, caps, list, sizeof(list));
    return list;
}

static void add_line(std::string* note, const char* line)
{
    *note += note->empty() || line[0] == '\0' ? "" : " ";
    *note += line;
}

// --- DEVICES --------------------------------------------------------------------

static std::string fingerprint_of(const uint8_t* key)
{
    char shown[32];
    net_key_fingerprint(key, shown, sizeof(shown));
    return shown;
}

static void connection_row(const Localization* strings, WebPageSection* section, const char* id, const char* name,
                           NetCaps caps, const NetWindowPeer* peer)
{
    WebPageRow* row = web_page_row(section, WebRowType::info, (std::string("connected:") + id).c_str(), name,
                                   peer != nullptr && peer->has_address ? peer->address : "");
    row->value = caps_line(strings, caps);
    if (peer != nullptr && peer->has_stats)
    {
        row->value += " \xC2\xB7 " + std::to_string(peer->stats.round_trip_ms) + " MS";
    }
    WebPageButton* button = web_page_button(row, "network:disconnect", piccolo_text(strings, Str::net_device_disconnect),
                                            piccolo_text(strings, Str::net_device_disconnect_help));
    button->text = id;
}

static void device_section(const WebNetworkView* view, WebPage* page, const NetWindowDevice* device)
{
    const Localization* strings = view->strings;
    const NetTrustedDevice* record = &device->record;
    std::string id = fingerprint_of(record->key);
    std::string key = "device:" + id + ":";
    WebPageSection* section = web_page_section(page, ("device_" + id).c_str(), record->name.empty() ? "?" : record->name.c_str());
    section->note = kind_line(strings, record->kind, record->signed_build);
    if (device->connected || device->online == 1)
    {
        section->note += std::string(" \xC2\xB7 ") + piccolo_text(strings, Str::net_online);
    }
    web_page_row(section, WebRowType::info, (key + "id").c_str(), piccolo_text(strings, Str::net_this_device),
                 record->beacon.c_str())->value = id;
    section = web_page_section(page, ("grants_" + id).c_str(), piccolo_text(strings, Str::pair_granted_here));
    NetCaps choices = (net_app_kind_uses(record->kind) & view->net->offers) | record->grants;
    for (uint32_t cap = 0; cap < NET_CAP_COUNT; cap++)
    {
        permission_row(strings, section, key.c_str(), cap, choices, record->grants, record->name.c_str(), record->kind, record->signed_build);
    }
    WebPageRow* granted = web_page_row(section, WebRowType::info, (key + "granted").c_str(),
                                       spaced(piccolo_text(strings, Str::pair_granted_on), record->name.c_str()).c_str(),
                                       piccolo_text(strings, Str::net_device_granted_help));
    granted->value = record->granted == 0 ? piccolo_text(strings, Str::net_granted_unknown) : caps_line(strings, record->granted);
    if (record->granted != 0 && !device->connected)
    {
        granted->value += std::string(" ") + piccolo_text(strings, Str::net_last_known);
    }
    if (view->net->link_known && (net_app_kind_offers(record->kind) & view->net->uses) != 0)
    {
        WebPageRow* connect = web_page_row(section, WebRowType::action, (key + "connect").c_str(),
                                           piccolo_text(strings, Str::net_host_connect),
                                           piccolo_text(strings, Str::net_host_connect_help));
        connect->native = true;   // FILE MANAGER is piccolo's own window
    }
    WebPageRow* forget = web_page_row(section, WebRowType::action, (key + "forget").c_str(),
                                      piccolo_text(strings, Str::net_device_forget),
                                      piccolo_text(strings, Str::net_device_forget_help));
    forget->confirm = std::string(piccolo_text(strings, Str::net_forget_title)) + "\n" + record->name + "\n\n" +
                      piccolo_text(strings, Str::net_forget_text);
}

static void devices_page(const WebNetworkView* view, std::vector<WebPage>* pages)
{
    const Localization* strings = view->strings;
    WebPage* page = web_page_add(pages, WEB_PAGE_DEVICES, piccolo_text(strings, Str::net_section_network_devices));
    page->parent = "network";
    const NetWindowState* net = view->net;
    if (net == nullptr)
    {
        return;
    }
    if (net->identity_unreadable)
    {
        page->note = piccolo_text(strings, Str::net_identity_unreadable);
    }
    if (!net->devices_known)
    {
        page->note = net->identity_unreadable ? page->note : std::string(view->off);
        return;
    }
    if (net->devices_unreadable)
    {
        add_line(&page->note, piccolo_text(strings, Str::net_devices_unreadable));
    }
    WebPageSection* connected = web_page_section(page, "connected", piccolo_text(strings, Str::net_section_connected));
    if (net->link_connected)
    {
        connection_row(strings, connected, "link", net->link_name.c_str(), net->link_caps, nullptr);
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (net->peers[peer].connected)
        {
            std::string id = std::to_string(peer) + "/" + fingerprint_of(net->peers[peer].key);
            connection_row(strings, connected, id.c_str(), net->peers[peer].name.c_str(), net->peers[peer].caps, &net->peers[peer]);
        }
    }
    if (connected->rows.empty())
    {
        connected->note = piccolo_text(strings, Str::net_no_connected);
    }
    if (net->devices.empty())
    {
        web_page_section(page, "paired", piccolo_text(strings, Str::net_section_devices))->note =
            piccolo_text(strings, Str::net_no_devices);
    }
    for (size_t i = 0; i < net->devices.size(); i++)
    {
        device_section(view, page, &net->devices[i]);
    }
}

static void disconnect(const NetWindowState* net, const char* id, NetWindowAction* action)
{
    if (std::strcmp(id, "link") == 0)
    {
        action->disconnect_link = true;
        return;
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetWindowPeer* entry = &net->peers[peer];
        if (entry->connected && std::to_string(peer) + "/" + fingerprint_of(entry->key) == id)
        {
            action->disconnect = true;
            action->disconnect_peer = peer;
            std::memcpy(action->disconnect_key, entry->key, NET_KEY_SIZE);
        }
    }
}

// The paired device `key` is about; `rest`: what comes after it.
static const NetTrustedDevice* device_of(const NetWindowState* net, const char* key, std::string* start)
{
    for (size_t i = 0; i < net->devices.size(); i++)
    {
        *start = "device:" + fingerprint_of(net->devices[i].record.key) + ":";
        if (std::strncmp(key, start->c_str(), start->size()) == 0)
        {
            return &net->devices[i].record;
        }
    }
    return nullptr;
}

// --- PAIR -----------------------------------------------------------------------

static std::string request_key(const NetPairOffer* offer)
{
    return "pair:request:" + std::to_string(offer->request_peer) + ":";
}

static WebPageRow* press_row(WebPageSection* section, const char* key, const char* label)
{
    return web_page_row(section, WebRowType::action, key, label, "");
}

// "123 456 789"
static std::string code_text(const char* code)
{
    std::string text;
    for (size_t i = 0; code[i] != '\0'; i++)
    {
        text += i > 0 && i % 3 == 0 ? " " : "";
        text += code[i];
    }
    return text;
}

// PERMISSIONS GRANTED HERE: those the device uses and this piccolo offers.
static void permission_rows(const Localization* strings, WebPageSection* section, const char* key, NetCaps choices,
                            NetCaps value, const char* name, NetAppKind kind, bool signed_build)
{
    for (uint32_t cap = 0; cap < NET_CAP_COUNT; cap++)
    {
        if ((choices & (1u << cap)) != 0)
        {
            permission_row(strings, section, key, cap, choices, value, name, kind, signed_build);
        }
    }
    if (choices == 0)
    {
        section->note = piccolo_text(strings, Str::cap_none);
    }
}

// A piccoletto grants nothing back: no line for it.
static void granted_there_row(const Localization* strings, WebPageSection* section, const char* name, NetAppKind kind,
                              NetCaps caps, bool known)
{
    if (kind == NetAppKind::piccoletto)
    {
        return;
    }
    WebPageRow* row = web_page_row(section, WebRowType::info, "pair:granted",
                                   spaced(piccolo_text(strings, Str::pair_granted_on), name).c_str(), "");
    row->value = known ? caps_line(strings, caps) : spaced(piccolo_text(strings, Str::pair_waiting_for), name);
}

static void list_page(const WebNetworkView* view, WebPage* page)
{
    const Localization* strings = view->strings;
    const NetShareLinkStatus* link = view->pair->link;
    WebPageSection* found = web_page_section(page, "found", piccolo_text(strings, Str::pair_discover));
    if (view->pairing->try_.notice != NetPairNotice::none)
    {
        page->note = piccolo_text(strings, pairing_try_notice_text(view->pairing));   // why the last try ended
    }
    for (size_t i = 0; link != nullptr && i < link->found.size(); i++)
    {
        const NetFoundDevice* device = &link->found[i];
        if (!pair_window_lists(view->pair, device))
        {
            continue;
        }
        char address[64] = {};
        net_address_to_text(device->address, address, sizeof(address));
        std::string key = "pair:device:" + std::to_string(i);
        const char* note = device->paired ? piccolo_text(strings, Str::pair_paired) : net_caps_ui_kind(strings, device->kind);
        WebPageRow* row = press_row(found, key.c_str(), (device->name + " \xC2\xB7 " + note).c_str());
        row->help = device->paired ? piccolo_text(strings, Str::pair_already_paired) : "";
        row->enabled = !device->paired;
        row->argument = address;
    }
    if (found->rows.empty())
    {
        found->note = piccolo_text(strings, link == nullptr ? Str::pair_network_error : Str::pair_no_local_devices);
    }
    WebPageSection* codes = web_page_section(page, "codes", "");
    press_row(codes, "pair:enter", piccolo_text(strings, Str::pair_enter_code))->enabled = link != nullptr;
    press_row(codes, "pair:generate", piccolo_text(strings, Str::pair_mode_code));
}

static void typing_page(const WebNetworkView* view, WebPage* page)
{
    const Localization* strings = view->strings;
    const NetPairTry* attempt = &view->pairing->try_;
    const char* who = attempt->host.name[0] == '\0' ? piccolo_text(strings, Str::pair_other_device) : attempt->host.name;
    WebPageSection* section = web_page_section(page, "typing", piccolo_text(strings, Str::pair_mode_device));
    section->note = spaced(piccolo_text(strings, Str::pair_type_shown_on), who);
    bool typing = attempt->step == NetPairStep::typing;
    WebPageRow* code = web_page_row(section, WebRowType::text, "pair:code", piccolo_text(strings, Str::pair_enter_code), "");
    code->value = code_text(view->window->typed);
    code->max = 2 * static_cast<int32_t>(NET_PAIR_CODE_DIGITS);   // room for a code pasted with spaces
    code->enabled = typing;
    if (attempt->wrong)
    {
        code->note = piccolo_text(strings, pairing_wrong_code_text());
    }
    // (On this network the device must have shown its code first.)
    bool ready = attempt->internet || attempt->code_asked;
    if (!typing || !ready)
    {
        code->note = spaced(piccolo_text(strings, Str::pair_waiting_for), who);
    }
    press_row(section, "pair:submit", piccolo_text(strings, Str::pair_button))->enabled = typing && ready;
    press_row(section, "pair:cancel", piccolo_text(strings, Str::pair_cancel));
}

static void paired_section(const Localization* strings, WebPage* page, const char* name, NetAppKind kind, bool signed_build)
{
    WebPageSection* section = web_page_section(page, "done", spaced(piccolo_text(strings, Str::pair_done), name).c_str());
    section->note = kind_line(strings, kind, signed_build);
}

static void code_page(const WebNetworkView* view, WebPage* page)
{
    const Localization* strings = view->strings;
    const Pairing* pairing = view->pairing;
    const NetPairOffer* offer = &pairing->offer;
    if (!view->pair->network)
    {
        WebPageSection* off = web_page_section(page, "off", piccolo_text(strings, Str::pair_mode_code));
        off->note = view->pair_off;
        if (!view->pair->network_enabled)
        {
            press_row(off, "pair:enable_network", piccolo_text(strings, Str::net_enable_network));
        }
        press_row(off, "pair:close", piccolo_text(strings, Str::pair_close));
        return;
    }
    if (offer->done)
    {
        const char* name = pairing->done_name.c_str();
        paired_section(strings, page, name, offer->done_info.kind, offer->done_signed);
        WebPageSection* section = &page->sections.back();
        web_page_row(section, WebRowType::info, "pair:here", piccolo_text(strings, Str::pair_granted_here), "")->value =
            caps_line(strings, offer->done_here);
        granted_there_row(strings, section, name, offer->done_info.kind, offer->done_there, offer->done_there_known);
        press_row(section, "pair:close", piccolo_text(strings, Str::pair_close));
        return;
    }
    const char* who = offer->request ? offer->request_info.name : piccolo_text(strings, Str::pair_other_device);
    WebPageSection* section = web_page_section(page, "code", spaced(piccolo_text(strings, Str::pair_type_this_on), who).c_str());
    if (!offer->request && pairing->shown_gone != NetPairNotice::none)
    {
        section->note = piccolo_text(strings, pairing_shown_gone_text(pairing));
        press_row(section, "pair:new_code", piccolo_text(strings, Str::pair_new_code));
        press_row(section, "pair:close", piccolo_text(strings, Str::pair_close));
        return;
    }
    if (offer->request)
    {
        section->note = kind_line(strings, offer->request_info.kind, offer->request_signed);
    }
    WebPageRow* code = web_page_row(section, WebRowType::info, "pair:shown_code", piccolo_text(strings, Str::pair_mode_code), "");
    code->value = code_text(offer->request ? offer->request_code : offer->shown_code);
    code->note = spaced(piccolo_text(strings, Str::pair_waiting_for), who) +
                 (offer->request ? "" : std::string(" \xC2\xB7 ") + piccolo_text(strings, Str::pair_wait_minutes));
    WebPageSection* permissions = web_page_section(page, "permissions", piccolo_text(strings, Str::pair_permissions));
    if (offer->request)
    {
        permission_rows(strings, permissions, request_key(offer).c_str(), offer->request_info.uses & view->pair->offers, offer->request_grants,
                        who, offer->request_info.kind, offer->request_signed);
    }
    else
    {
        permission_rows(strings, permissions, "pair:shown:", view->pair->offers, offer->shown_grants, who, NetAppKind::piccolo, true);
    }
    WebPageSection* end = web_page_section(page, "end", "");
    if (!offer->request && !view->pair->internet)
    {
        press_row(end, "pair:enable_internet", piccolo_text(strings, Str::net_enable_internet));
    }
    press_row(end, "pair:cancel", piccolo_text(strings, Str::pair_cancel));
}

static void pair_page(const WebNetworkView* view, std::vector<WebPage>* pages)
{
    const Localization* strings = view->strings;
    WebPage* page = web_page_add(pages, WEB_PAGE_PAIR, piccolo_text(strings, Str::pair_title));
    page->parent = "network";
    if (view->window == nullptr)
    {
        return;
    }
    const NetPairTry* attempt = &view->pairing->try_;
    if (view->window->mode == PairMode::code)
    {
        code_page(view, page);
    }
    else if (attempt->step == NetPairStep::list)
    {
        list_page(view, page);
    }
    else if (attempt->step != NetPairStep::done)
    {
        typing_page(view, page);
    }
    else
    {
        paired_section(strings, page, attempt->host.name, attempt->host.kind, attempt->host_signed);
        WebPageSection* here = web_page_section(page, "permissions", piccolo_text(strings, Str::pair_granted_here));
        permission_rows(strings, here, "pair:ticks:", attempt->host.uses & view->pair->offers, view->pairing->ticks, attempt->host.name,
                        attempt->host.kind, attempt->host_signed);
        granted_there_row(strings, here, attempt->host.name, attempt->host.kind, attempt->caps, true);
        press_row(here, "pair:done", piccolo_text(strings, Str::pair_done_button));
    }
    if (view->pair->devices_unreadable)
    {
        add_line(&page->note, piccolo_text(strings, Str::net_devices_unreadable));
    }
}

static void pair_device(const WebNetworkView* view, const char* key, const char* address, WebNetworkAction* action)
{
    const NetShareLinkStatus* link = view->pair->link;
    for (size_t i = 0; link != nullptr && i < link->found.size(); i++)
    {
        char shown[64] = {};
        net_address_to_text(link->found[i].address, shown, sizeof(shown));
        if (("pair:device:" + std::to_string(i)) == key && std::strcmp(shown, address) == 0)
        {
            action->pair.pick = true;
            action->pair.picked = link->found[i];
            action->pair.press = PairWindowPress::pair;
        }
    }
}

struct PairKey
{
    const char*     key;
    PairWindowPress press;
};

static void run_pair(const WebNetworkView* view, const char* key, const char* text, WebNetworkAction* action)
{
    static const PairKey KEYS[] = {
        {"pair:submit", PairWindowPress::submit},
        {"pair:cancel", PairWindowPress::cancel},
        {"pair:done", PairWindowPress::done},
        {"pair:close", PairWindowPress::close},
        {"pair:new_code", PairWindowPress::new_code},
        {"pair:enable_network", PairWindowPress::enable_network},
        {"pair:enable_internet", PairWindowPress::enable_internet},
    };
    action->pair.on_request = view->window->mode == PairMode::code && view->pairing->offer.request;
    action->pair.request_peer = view->pairing->offer.request_peer;
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
    {
        action->pair.press = std::strcmp(key, KEYS[i].key) == 0 ? KEYS[i].press : action->pair.press;
    }
    if (std::strcmp(key, "pair:enter") == 0)
    {
        action->enter_code = true;
        action->pair.press = PairWindowPress::pair;
    }
    action->generate_code = action->generate_code || std::strcmp(key, "pair:generate") == 0;
    pair_device(view, key, text, action);
}

static bool set_pair(const WebNetworkView* view, const char* key, const char* text, WebNetworkAction* action)
{
    NetCaps bit = 0;
    const NetPairOffer* offer = &view->pairing->offer;
    if (std::strcmp(key, "pair:code") == 0)
    {
        action->typed = true;
        action->code.clear();
        for (size_t i = 0; text[i] != '\0' && action->code.size() < NET_PAIR_CODE_DIGITS; i++)
        {
            if (text[i] >= '0' && text[i] <= '9')
            {
                action->code += text[i];
            }
        }
        return true;
    }
    if (permission_of(key, "pair:ticks:", &bit))
    {
        action->pair.ticks = with(action->pair.ticks_changed ? action->pair.ticks : view->pairing->ticks, bit, text);
        action->pair.ticks_changed = true;
        return true;
    }
    if (permission_of(key, "pair:shown:", &bit))
    {
        action->pair.shown_grants_value = with(action->pair.shown_grants ? action->pair.shown_grants_value : offer->shown_grants, bit, text);
        action->pair.shown_grants = true;
        return true;
    }
    if (permission_of(key, request_key(offer).c_str(), &bit))
    {
        action->pair.on_request = true;
        action->pair.request_peer = offer->request_peer;
        action->pair.request_grants_value =
            with(action->pair.request_grants ? action->pair.request_grants_value : offer->request_grants, bit, text);
        action->pair.request_grants = true;
        return true;
    }
    return false;
}

// --- Both -----------------------------------------------------------------------

void web_network_pages(const WebNetworkView* view, std::vector<WebPage>* pages)
{
    devices_page(view, pages);
    pair_page(view, pages);
}

bool web_network_set(const WebNetworkView* view, const std::vector<WebPage>* pages, const char* key, const char* text,
                     WebNetworkAction* action)
{
    if (std::strncmp(key, "pair:", 5) == 0)
    {
        // A step that is no longer shown: nothing.
        return web_page_find_row(pages, key) == nullptr || set_pair(view, key, text, action);
    }
    if (std::strncmp(key, "device:", 7) != 0)
    {
        return false;
    }
    std::string start;
    const NetTrustedDevice* record = view->net != nullptr ? device_of(view->net, key, &start) : nullptr;
    NetCaps bit = 0;
    if (record != nullptr && web_page_find_row(pages, key) != nullptr && permission_of(key, start.c_str(), &bit))
    {
        action->net.set_grants = true;
        action->net.grants = with(record->grants, bit, text);
        std::memcpy(action->net.key, record->key, NET_KEY_SIZE);
    }
    return true;
}

bool web_network_run(const WebNetworkView* view, const std::vector<WebPage>* pages, const char* key, const char* text,
                     WebNetworkAction* action)
{
    if (std::strcmp(key, "network:disconnect") == 0)
    {
        if (view->net != nullptr)
        {
            disconnect(view->net, text, &action->net);
        }
        return true;
    }
    if (std::strncmp(key, "pair:", 5) == 0)
    {
        if (web_page_find_row(pages, key) != nullptr)
        {
            run_pair(view, key, text, action);
        }
        return true;
    }
    if (std::strncmp(key, "device:", 7) != 0)
    {
        return false;
    }
    std::string start;
    const NetTrustedDevice* record = view->net != nullptr ? device_of(view->net, key, &start) : nullptr;
    if (record != nullptr && web_page_find_row(pages, key) != nullptr)
    {
        action->net.connect = std::strcmp(key + start.size(), "connect") == 0;
        action->net.forget = std::strcmp(key + start.size(), "forget") == 0;
        std::memcpy(action->net.key, record->key, NET_KEY_SIZE);
    }
    return true;
}

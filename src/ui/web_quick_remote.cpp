// The QUICK MENU's NETPLAY in the browser's page (web_quick.h): MODE, the
// link for guests and who is in, as the native QUICK MENU has them
// (quick_menu_remote.cpp). A browser piccolo can host a LINK room too: its
// network (WebRTC) and the link session are the same as on desktop, so MODE
// shows when NETPLAY is on and the core gave netpacket (guest_window.h).

#include "web_quick.h"

#include <cstdio>
#include <cstring>

#include "piccolo_text.h"

// A guest is named by its peer and the start of its key, so KICK never takes
// another one that came to the same place meanwhile.
constexpr size_t GUEST_ID_BYTES = 8;
constexpr size_t GUEST_ID_SIZE = GUEST_ID_BYTES * 2 + 1;

static void guest_id(const GuestWindowGuest* guest, char (&out)[GUEST_ID_SIZE])
{
    for (size_t i = 0; i < GUEST_ID_BYTES; i++)
    {
        std::snprintf(out + i * 2, 3, "%02x", guest->key[i]);
    }
}

static bool link_shown(const GuestSession* session)
{
    return session->live && !session->preparing;
}

// --- The rows -----------------------------------------------------------------

static void open_row(WebDocument* document, const char* key, const char* type, const char* label, const char* help)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", key);
    web_document_string(document, "type", type);
    web_document_string(document, "label", label);
    web_document_string(document, "help", help);
}

static void write_action(WebDocument* document, const char* key, const char* label, const char* help)
{
    open_row(document, key, "action", label, help);
    web_document_close(document, '}');
}

// MODE (guest_window_modes). Its help says what the mode does and, with a
// link live, that changing it makes a new one. By GuestSessionMode:
static const char* const MODE_IDS[GUEST_WINDOW_MODES] = {"stream", "link", "rollback"};

static void write_mode(WebDocument* document, const Localization* strings, const WebQuickRemote* remote)
{
    char help[384] = {};
    guest_window_mode_help(remote->session, remote->guest, help, sizeof(help));
    open_row(document, "remote:mode", "enum", piccolo_text(strings, Str::guests_mode), help);
    web_document_open(document, "options", '[');
    GuestSessionMode modes[GUEST_WINDOW_MODES] = {};
    uint32_t count = guest_window_modes(remote->session, remote->guest, modes);
    for (uint32_t i = 0; i < count; i++)
    {
        web_document_open(document, nullptr, '{');
        web_document_string(document, "value", MODE_IDS[static_cast<uint32_t>(modes[i])]);
        web_document_string(document, "label", piccolo_text(strings, guest_window_mode_name(modes[i])));
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void write_seats(WebDocument* document, const char* key, const char* label)
{
    open_row(document, key, "int", label, "");
    web_document_int(document, "min", 0);
    web_document_int(document, "max", NET_GUEST_MAX_SEATS);
    web_document_int(document, "step", 1);
    web_document_close(document, '}');
}

static void write_guest_button(WebDocument* document, const char* key, uint32_t peer, const char* id, const char* label,
                               const char* help)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", key);
    web_document_int(document, "a", peer);
    web_document_string(document, "text", id);
    web_document_string(document, "label", label);
    web_document_string(document, "help", help);
    web_document_close(document, '}');
}

static void write_guest(WebDocument* document, const Localization* strings, const GuestWindowGuest* guest, uint32_t peer)
{
    char key[32];
    char id[GUEST_ID_SIZE];
    std::snprintf(key, sizeof(key), "remote:guest:%u", peer);
    guest_id(guest, id);
    open_row(document, key, "info", guest->name[0] != '\0' ? guest->name : "?", "");
    web_document_open(document, "buttons", '[');
    write_guest_button(document, "remote:kick", peer, id, piccolo_text(strings, Str::guests_kick),
                       piccolo_text(strings, Str::guests_kick_tip));
    write_guest_button(document, "remote:ban", peer, id, piccolo_text(strings, Str::guests_ban),
                       piccolo_text(strings, Str::guests_ban_tip));
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void open_section(WebDocument* document, const char* id, const char* label, const char* note)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "id", id);
    web_document_string(document, "label", label);
    web_document_string(document, "note", note);
    web_document_open(document, "rows", '[');
}

static void close_section(WebDocument* document)
{
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void write_invite(WebDocument* document, const Localization* strings, const WebQuickRemote* remote)
{
    const GuestSession* session = remote->session;
    const GuestWindowState* guests = remote->guest;
    open_section(document, "invite", piccolo_text(strings, Str::quick_menu_invite),
                 piccolo_text(strings, Str::quick_menu_invite_help));
    if (guest_window_shows_mode(session, guests))
    {
        write_mode(document, strings, remote);
    }
    if (link_shown(session))
    {
        // The page copies it itself: a browser allows that only right after the press.
        open_row(document, "remote:copy", "copy", piccolo_text(strings, Str::guests_copy_link),
                 piccolo_text(strings, guest_window_link_tip(session)));
        web_document_string(document, "copied", piccolo_text(strings, Str::guests_copied));
        web_document_close(document, '}');
        write_action(document, "remote:refresh", piccolo_text(strings, Str::guests_new), piccolo_text(strings, Str::guests_new_tip));
    }
    else
    {
        open_row(document, "remote:link", "info", piccolo_text(strings, Str::guests_link), "");
        web_document_close(document, '}');
        write_action(document, "remote:create", piccolo_text(strings, Str::guests_make), "");
    }
    // A LINK room has its consoles' seats, not PLAYERS and SPECTATORS.
    if (!guest_window_shows_link(session, guests))
    {
        write_seats(document, "remote:players", piccolo_text(strings, Str::guests_players));
        write_seats(document, "remote:spectators", piccolo_text(strings, Str::guests_spectators));
    }
    if (session->live)
    {
        open_row(document, "remote:count", "info", piccolo_text(strings, Str::guests_in_now), "");
        web_document_close(document, '}');
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (guests->guests[peer].present)
        {
            write_guest(document, strings, &guests->guests[peer], peer);
        }
    }
    if (guests->failures > 0)
    {
        open_row(document, "remote:failures", "info", piccolo_text(strings, Str::guests_failures),
                 piccolo_text(strings, Str::guests_failures_tip));
        web_document_close(document, '}');
    }
    if (session->live)
    {
        write_action(document, "remote:stop", piccolo_text(strings, Str::guests_end), "");
    }
    else if (!guests->network && !guests->network_enabled)
    {
        write_action(document, "remote:enable_network", piccolo_text(strings, Str::net_enable_network), "");
    }
    else if (guests->network && !guests->internet)
    {
        write_action(document, "remote:enable_internet", piccolo_text(strings, Str::net_enable_internet), "");
    }
    close_section(document);
}

void web_quick_remote_schema(WebDocument* document, const Localization* strings, const WebQuickRemote* remote)
{
    web_document_bool(document, "form", true);
    web_document_open(document, "sections", '[');
    if (remote->session != nullptr && remote->guest != nullptr)
    {
        write_invite(document, strings, remote);
    }
    web_document_close(document, ']');
}

// --- Their values ---------------------------------------------------------------

static void write_text(WebDocument* document, const char* key, const char* text)
{
    web_document_open(document, key, '{');
    web_document_string(document, "value", text);
    web_document_close(document, '}');
}

static void write_seats_value(WebDocument* document, const char* key, int32_t seats)
{
    char text[16];
    std::snprintf(text, sizeof(text), "%d", seats);
    write_text(document, key, text);
}

// "PLAYER, PORT 2 · 34 MS", or SPECTATOR when it watches; in a netplay
// room "CONSOLE 2 · PLAYING · 34 MS", as in the window.
static void write_guest_value(WebDocument* document, const WebQuickRemote* remote, const Localization* strings,
                              const GuestWindowGuest* guest, uint32_t peer)
{
    char key[32];
    char role[96];
    char text[128];
    std::snprintf(key, sizeof(key), "remote:guest:%u", peer);
    if (guest_window_shows_link(remote->session, remote->guest))
    {
        guest_window_link_role(remote->guest, guest, role, sizeof(role));
    }
    else if (guest->port != INPUT_NO_PORT)
    {
        std::snprintf(role, sizeof(role), "%s %d", piccolo_text(strings, Str::guests_player_port), guest->port + 1);
    }
    else
    {
        std::snprintf(role, sizeof(role), "%s", piccolo_text(strings, Str::guests_watch));
    }
    if (guest->ping_known)
    {
        std::snprintf(text, sizeof(text), "%s \xC2\xB7 %u ms", role, guest->round_trip_ms);
    }
    else
    {
        std::snprintf(text, sizeof(text), "%s", role);
    }
    write_text(document, key, text);
}

void web_quick_remote_values(WebDocument* document, const Localization* strings, const WebQuickRemote* remote)
{
    if (remote->session != nullptr && remote->guest != nullptr)
    {
        const GuestSession* session = remote->session;
        if (link_shown(session))
        {
            web_document_open(document, "remote:copy", '{');
            web_document_string(document, "value", session->link_text);
            web_document_string(document, "qr", remote->qr);
            web_document_close(document, '}');
        }
        bool ready = !session->preparing && remote->blocked == nullptr;
        const char* link = piccolo_text(strings, session->preparing ? Str::guests_preparing : Str::guests_no_link);
        write_text(document, "remote:link", remote->blocked != nullptr && !session->preparing ? remote->blocked : link);
        web_document_open(document, "remote:create", '{');
        web_document_bool(document, "enabled", ready);
        web_document_close(document, '}');
        web_document_open(document, "remote:refresh", '{');
        web_document_bool(document, "enabled", ready);
        web_document_close(document, '}');
        bool link_room = guest_window_shows_link(session, remote->guest);
        if (guest_window_shows_mode(session, remote->guest))
        {
            write_text(document, "remote:mode", MODE_IDS[static_cast<uint32_t>(guest_window_mode(session, remote->guest))]);
        }
        if (!link_room)
        {
            write_seats_value(document, "remote:players", session->players);
            write_seats_value(document, "remote:spectators", session->spectators);
        }
        if (session->live)
        {
            char count[128];
            if (link_room)
            {
                guest_window_link_count(remote->guest, count, sizeof(count));
            }
            else
            {
                guest_window_count(remote->guest, session->players, session->spectators, count, sizeof(count));
            }
            write_text(document, "remote:count", count);
        }
        for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
        {
            if (remote->guest->guests[peer].present)
            {
                write_guest_value(document, remote, strings, &remote->guest->guests[peer], peer);
            }
        }
        write_seats_value(document, "remote:failures", static_cast<int32_t>(remote->guest->failures));
    }
}

// --- What the page does -----------------------------------------------------------

// MODE: the other mode, picked on the page (guest_apply makes a new link
// when one of the other mode is live).
static bool set_mode(const WebQuickRemote* remote, const char* text, GuestWindowAction* action)
{
    if (remote->guest == nullptr || !guest_window_shows_mode(remote->session, remote->guest))
    {
        return false;
    }
    GuestSessionMode modes[GUEST_WINDOW_MODES] = {};
    uint32_t count = guest_window_modes(remote->session, remote->guest, modes);
    uint32_t picked = 0;
    while (picked < count && std::strcmp(text, MODE_IDS[static_cast<uint32_t>(modes[picked])]) != 0)
    {
        picked++;
    }
    if (picked == count)
    {
        return false;
    }
    GuestSessionMode mode = modes[picked];
    if (mode != guest_window_mode(remote->session, remote->guest))
    {
        action->mode_changed = true;
        action->mode = mode;
    }
    return true;
}

bool web_quick_remote_set(const WebQuickRemote* remote, const char* key, const char* text, GuestWindowAction* action)
{
    if (std::strcmp(key, "remote:mode") == 0 && remote->session != nullptr)
    {
        return set_mode(remote, text, action);
    }
    bool players = std::strcmp(key, "remote:players") == 0;
    if ((!players && std::strcmp(key, "remote:spectators") != 0) || remote->session == nullptr)
    {
        return false;
    }
    int value = 0;
    char after = '\0';
    if (std::sscanf(text, "%d%c", &value, &after) != 1 || value < 0 || value > static_cast<int>(NET_GUEST_MAX_SEATS))
    {
        return false;
    }
    if (!action->seats_changed)   // (the other one changed this frame too: both count)
    {
        action->players = remote->session->players;
        action->spectators = remote->session->spectators;
    }
    action->seats_changed = true;
    (players ? action->players : action->spectators) = value;
    return true;
}

void web_quick_remote_run(const WebQuickRemote* remote, const char* key, int32_t peer, const char* id, GuestWindowAction* action)
{
    const GuestSession* session = remote->session;
    const GuestWindowState* guests = remote->guest;
    if (session == nullptr || guests == nullptr)
    {
        return;
    }
    bool ready = remote->blocked == nullptr && !session->preparing;
    if (std::strcmp(key, "remote:create") == 0 && ready && !session->live)
    {
        action->press = GuestWindowPress::make_link;
    }
    else if (std::strcmp(key, "remote:refresh") == 0 && ready && session->live)
    {
        action->press = GuestWindowPress::new_link;
    }
    else if (std::strcmp(key, "remote:stop") == 0 && session->live)
    {
        action->press = GuestWindowPress::end;
    }
    else if (std::strcmp(key, "remote:enable_network") == 0 && !guests->network_enabled)
    {
        action->press = GuestWindowPress::enable_network;
    }
    else if (std::strcmp(key, "remote:enable_internet") == 0 && !guests->internet)
    {
        action->press = GuestWindowPress::enable_internet;
    }
    bool kick = std::strcmp(key, "remote:kick") == 0;
    bool ban = std::strcmp(key, "remote:ban") == 0;
    if ((kick || ban) && peer >= 0 && peer < static_cast<int32_t>(NET_MAX_PEERS) && guests->guests[peer].present)
    {
        const GuestWindowGuest* guest = &guests->guests[peer];
        char shown[GUEST_ID_SIZE];
        guest_id(guest, shown);
        if (std::strcmp(shown, id) == 0)
        {
            action->kick = kick;
            action->ban = ban;
            action->kick_peer = static_cast<uint32_t>(peer);
            std::memcpy(action->kick_key, guest->key, sizeof(action->kick_key));
        }
    }
}

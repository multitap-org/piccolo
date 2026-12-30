// The QUICK MENU's NETPLAY in the browser's page (web_quick.h): MODE, the
// link for guests and who is in, as NETPLAY's window has them
// (netplay_window.h). A browser piccolo can host a netplay room too: its
// network (WebRTC) and the link session are the same as on desktop, so the
// modes are too (netplay_room.h).

#include "web_quick.h"

#include <cstdio>
#include <cstring>

#include "piccolo_text.h"

// A guest (or a device asking) is named by its peer and the start of its key,
// so KICK and ACCEPT never take another one that came to the same place meanwhile.
constexpr size_t GUEST_ID_BYTES = 8;
constexpr size_t GUEST_ID_SIZE = GUEST_ID_BYTES * 2 + 1;

static void guest_id(const uint8_t* its_key, char (&out)[GUEST_ID_SIZE])
{
    for (size_t i = 0; i < GUEST_ID_BYTES; i++)
    {
        std::snprintf(out + i * 2, 3, "%02x", its_key[i]);
    }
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

// MODE: all of them, the ones that don't work now greyed, as in the window. Its
// help says what the one chosen does, with a room live that changing it closes
// it, and with only STREAM to choose why. By GuestSessionMode:
static const char* const MODE_IDS[NETPLAY_ROOM_MODES] = {"stream", "link", "rollback", "cable"};

static const char* const ROOM_IDS[2] = {"private", "public"};

static void write_mode(WebDocument* document, const Localization* strings, const WebQuickRemote* remote)
{
    char help[512] = {};
    netplay_room_mode_help(remote->session, remote->guest, netplay_room_mode(remote->session, remote->guest), help, sizeof(help));
    const char* others = netplay_room_other_modes(remote->session, remote->guest);
    size_t used = std::strlen(help);
    std::snprintf(help + used, sizeof(help) - used, "%s%s", others[0] != '\0' ? " " : "", others);
    open_row(document, "remote:mode", "enum", piccolo_text(strings, Str::guests_mode), help);
    web_document_open(document, "options", '[');
    for (uint32_t i = 0; i < NETPLAY_ROOM_MODES; i++)
    {
        GuestSessionMode mode = NETPLAY_ROOM_MODE_ORDER[i];
        web_document_open(document, nullptr, '{');
        web_document_string(document, "value", MODE_IDS[static_cast<uint32_t>(mode)]);
        web_document_string(document, "label", piccolo_text(strings, netplay_room_mode_name(mode)));
        web_document_bool(document, "enabled", netplay_room_mode_offered(remote->session, remote->guest, mode));
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

// ROOM, before the room is made: PRIVATE or PUBLIC.
static void write_room(WebDocument* document, const Localization* strings, const GuestSession* session, const NetplayRoomState* state)
{
    open_row(document, "remote:room", "enum", piccolo_text(strings, Str::guests_room),
             piccolo_text(strings, netplay_room_place_help(session, state, session->want_public)));
    web_document_open(document, "options", '[');
    for (uint32_t i = 0; i < 2; i++)
    {
        web_document_open(document, nullptr, '{');
        web_document_string(document, "value", ROOM_IDS[i]);
        web_document_string(document, "label", piccolo_text(strings, netplay_room_place_name(i == 1)));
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

static void write_guest(WebDocument* document, const Localization* strings, const NetplayRoomGuest* guest, uint32_t peer)
{
    char key[32];
    char id[GUEST_ID_SIZE];
    std::snprintf(key, sizeof(key), "remote:guest:%u", peer);
    guest_id(guest->key, id);
    open_row(document, key, "info", guest->name[0] != '\0' ? guest->name : "?", "");
    web_document_open(document, "buttons", '[');
    write_guest_button(document, "remote:kick", peer, id, piccolo_text(strings, Str::guests_kick),
                       piccolo_text(strings, Str::guests_kick_tip));
    write_guest_button(document, "remote:ban", peer, id, piccolo_text(strings, Str::guests_ban),
                       piccolo_text(strings, Str::guests_ban_tip));
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void write_ask(WebDocument* document, const Localization* strings, const NetplayRoomAsk* ask)
{
    const char* name = ask->name[0] != '\0' ? ask->name : "?";
    char key[32];
    char id[GUEST_ID_SIZE];
    char accept_help[256];
    std::snprintf(key, sizeof(key), "remote:ask:%u", ask->peer);
    std::snprintf(accept_help, sizeof(accept_help), piccolo_text(strings, Str::guests_ask_accept_tip), name);
    guest_id(ask->key, id);
    open_row(document, key, "info", name, "");
    web_document_open(document, "buttons", '[');
    write_guest_button(document, "remote:accept", ask->peer, id, piccolo_text(strings, Str::guests_ask_accept), accept_help);
    write_guest_button(document, "remote:refuse", ask->peer, id, piccolo_text(strings, Str::guests_ask_refuse),
                       piccolo_text(strings, Str::guests_ask_refuse_tip));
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
    const NetplayRoomState* guests = remote->guest;
    open_section(document, "invite", piccolo_text(strings, session->live ? Str::guests_your_room : Str::guests_host_game),
                 piccolo_text(strings, Str::quick_menu_host_help));
    write_mode(document, strings, remote);
    if (session->live)
    {
        open_row(document, "remote:listed", "info", piccolo_text(strings, Str::guests_room), "");
        web_document_close(document, '}');
    }
    else
    {
        write_room(document, strings, session, guests);
    }
    if (netplay_room_has_link(session))
    {
        // The page copies it itself: a browser allows that only right after the press.
        open_row(document, "remote:copy", "copy", piccolo_text(strings, Str::guests_copy_link),
                 netplay_room_link_help(session, guests));
        web_document_string(document, "copied", piccolo_text(strings, Str::guests_copied));
        web_document_close(document, '}');
        write_action(document, "remote:refresh", piccolo_text(strings, Str::guests_new), piccolo_text(strings, Str::guests_new_tip));
    }
    else
    {
        open_row(document, "remote:link", "info", piccolo_text(strings, Str::guests_link), "");
        web_document_close(document, '}');
        if (!session->live)
        {
            write_action(document, "remote:create", piccolo_text(strings, Str::guests_make), netplay_room_create_help(session, guests));
        }
    }
    // A netplay room has its own seats, not PLAYERS and SPECTATORS.
    if (!netplay_room_has_seats(session, guests))
    {
        write_seats(document, "remote:players", piccolo_text(strings, Str::guests_players));
        write_seats(document, "remote:spectators", piccolo_text(strings, Str::guests_spectators));
    }
    if (session->live)
    {
        open_row(document, "remote:count", "info", piccolo_text(strings, Str::guests_in_now), "");
        web_document_close(document, '}');
    }
    for (uint32_t i = 0; session->live && i < guests->ask_count; i++)
    {
        write_ask(document, strings, &guests->asks[i]);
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
    NetplayRoomPress enable = netplay_room_enable(session, guests);
    if (session->live)
    {
        write_action(document, "remote:stop", piccolo_text(strings, Str::guests_end), piccolo_text(strings, Str::guests_end_help));
    }
    else if (enable == NetplayRoomPress::enable_network)
    {
        write_action(document, "remote:enable_network", piccolo_text(strings, Str::net_enable_network), "");
    }
    else if (enable == NetplayRoomPress::enable_internet)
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
// room "GBA 2 · PLAYING · 34 MS", as in the window.
static void write_guest_value(WebDocument* document, const WebQuickRemote* remote, const Localization* strings,
                              const NetplayRoomGuest* guest, uint32_t peer)
{
    char key[32];
    char role[96];
    char text[128];
    std::snprintf(key, sizeof(key), "remote:guest:%u", peer);
    if (netplay_room_has_seats(remote->session, remote->guest))
    {
        netplay_room_role(remote->guest, guest, role, sizeof(role));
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

// "WANTS TO JOIN", or "JOINS WITH POKEMON SAPPHIRE" when its game isn't the host's.
static void write_ask_value(WebDocument* document, const Localization* strings, const NetplayRoomAsk* ask)
{
    char key[32];
    char text[256];
    std::snprintf(key, sizeof(key), "remote:ask:%u", ask->peer);
    std::snprintf(text, sizeof(text), "%s", piccolo_text(strings, Str::guests_ask_wants));
    if (ask->game[0] != '\0')
    {
        std::snprintf(text, sizeof(text), piccolo_text(strings, Str::guests_ask_joins_with), ask->game);
    }
    write_text(document, key, text);
}

void web_quick_remote_values(WebDocument* document, const Localization* strings, const WebQuickRemote* remote)
{
    if (remote->session != nullptr && remote->guest != nullptr)
    {
        const GuestSession* session = remote->session;
        if (netplay_room_has_link(session))
        {
            web_document_open(document, "remote:copy", '{');
            web_document_string(document, "value", session->link_text);
            web_document_string(document, "qr", remote->qr);
            web_document_close(document, '}');
        }
        bool ready = !session->preparing && remote->blocked == nullptr;
        const char* link = remote->blocked != nullptr ? remote->blocked : piccolo_text(strings, Str::guests_no_link);
        write_text(document, "remote:link", session->live ? netplay_room_link_help(session, remote->guest) : link);
        web_document_open(document, "remote:create", '{');
        web_document_bool(document, "enabled", ready);
        web_document_close(document, '}');
        web_document_open(document, "remote:refresh", '{');
        web_document_bool(document, "enabled", ready);
        web_document_close(document, '}');
        if (session->live)
        {
            char listed[96];
            netplay_room_listed(session, remote->guest, listed, sizeof(listed));
            write_text(document, "remote:listed", listed);
        }
        else
        {
            write_text(document, "remote:room", ROOM_IDS[session->want_public ? 1 : 0]);
        }
        for (uint32_t i = 0; session->live && i < remote->guest->ask_count; i++)
        {
            write_ask_value(document, strings, &remote->guest->asks[i]);
        }
        bool link_room = netplay_room_has_seats(session, remote->guest);
        write_text(document, "remote:mode", MODE_IDS[static_cast<uint32_t>(netplay_room_mode(session, remote->guest))]);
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
                netplay_room_seat_count(remote->guest, count, sizeof(count));
            }
            else
            {
                netplay_room_count(remote->guest, session->players, session->spectators, count, sizeof(count));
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

// MODE: another mode, picked on the page (guest_apply closes a room of the mode before).
static bool set_mode(const WebQuickRemote* remote, const char* text, NetplayRoomAction* action)
{
    if (remote->guest == nullptr)
    {
        return false;
    }
    uint32_t picked = 0;
    while (picked < NETPLAY_ROOM_MODES && std::strcmp(text, MODE_IDS[picked]) != 0)
    {
        picked++;
    }
    GuestSessionMode mode = static_cast<GuestSessionMode>(picked);
    if (picked == NETPLAY_ROOM_MODES || !netplay_room_mode_offered(remote->session, remote->guest, mode))
    {
        return false;
    }
    if (mode != netplay_room_mode(remote->session, remote->guest))
    {
        action->mode_changed = true;
        action->mode = mode;
    }
    return true;
}

bool web_quick_remote_set(const WebQuickRemote* remote, const char* key, const char* text, NetplayRoomAction* action)
{
    if (std::strcmp(key, "remote:mode") == 0 && remote->session != nullptr)
    {
        return set_mode(remote, text, action);
    }
    if (std::strcmp(key, "remote:room") == 0 && remote->session != nullptr)
    {
        bool is_public = std::strcmp(text, ROOM_IDS[1]) == 0;
        if (remote->session->live || (!is_public && std::strcmp(text, ROOM_IDS[0]) != 0))
        {
            return false;
        }
        action->public_changed = true;
        action->is_public = is_public;
        return true;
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

void web_quick_remote_run(const WebQuickRemote* remote, const char* key, int32_t peer, const char* id, NetplayRoomAction* action)
{
    const GuestSession* session = remote->session;
    const NetplayRoomState* guests = remote->guest;
    if (session == nullptr || guests == nullptr)
    {
        return;
    }
    bool ready = remote->blocked == nullptr && !session->preparing;
    if (std::strcmp(key, "remote:create") == 0 && ready && !session->live)
    {
        action->press = NetplayRoomPress::create;
    }
    else if (std::strcmp(key, "remote:refresh") == 0 && netplay_room_has_link(session))
    {
        action->press = NetplayRoomPress::new_link;
    }
    else if (std::strcmp(key, "remote:stop") == 0 && session->live)
    {
        action->press = NetplayRoomPress::close;
    }
    else if (std::strcmp(key, "remote:enable_network") == 0 && !guests->network_enabled)
    {
        action->press = NetplayRoomPress::enable_network;
    }
    else if (std::strcmp(key, "remote:enable_internet") == 0 && !guests->internet)
    {
        action->press = NetplayRoomPress::enable_internet;
    }
    bool accept = std::strcmp(key, "remote:accept") == 0;
    for (uint32_t i = 0; (accept || std::strcmp(key, "remote:refuse") == 0) && i < guests->ask_count; i++)
    {
        const NetplayRoomAsk* ask = &guests->asks[i];
        char shown[GUEST_ID_SIZE];
        guest_id(ask->key, shown);
        if (peer >= 0 && ask->peer == static_cast<uint32_t>(peer) && std::strcmp(shown, id) == 0)
        {
            action->answer = true;
            action->answer_accept = accept;
            action->answer_peer = ask->peer;
            std::memcpy(action->answer_key, ask->key, sizeof(action->answer_key));
        }
    }
    bool kick = std::strcmp(key, "remote:kick") == 0;
    bool ban = std::strcmp(key, "remote:ban") == 0;
    if ((kick || ban) && peer >= 0 && peer < static_cast<int32_t>(NET_MAX_PEERS) && guests->guests[peer].present)
    {
        const NetplayRoomGuest* guest = &guests->guests[peer];
        char shown[GUEST_ID_SIZE];
        guest_id(guest->key, shown);
        if (std::strcmp(shown, id) == 0)
        {
            action->kick = kick;
            action->ban = ban;
            action->kick_peer = static_cast<uint32_t>(peer);
            std::memcpy(action->kick_key, guest->key, sizeof(action->kick_key));
        }
    }
}

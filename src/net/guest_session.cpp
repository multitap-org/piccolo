#include "guest_session.h"

#include <cstddef>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL_log.h>

#include "clipboard.h"
#include "game_rooms.h"
#include "host_fs.h"
#include "net_beacon.h"

void guest_session_title(const char* game_name, const char* core_name, char* title)
{
    net_guest_title_clean(game_name, title);
    if (title[0] == '\0')
    {
        // No name at all (a core running without content): what runs is the core.
        net_guest_title_clean(core_name, title);
    }
    if (title[0] == '\0')
    {
        net_guest_title_clean("piccolo", title);
    }
}

std::string guest_session_beacon_host(const char* setting_text)
{
    std::string name = setting_text;
    if (name.empty())
    {
        name = NET_BEACON_DEFAULT_SERVER;
    }
    size_t scheme = name.find("://");
    if (scheme != std::string::npos)
    {
        name = name.substr(scheme + 3);
    }
    size_t slash = name.find('/');
    if (slash != std::string::npos)
    {
        name.resize(slash);
    }
    if (!name.empty() && name[0] != '[')
    {
        size_t colon = name.find(':');
        if (colon != std::string::npos && name.find(':', colon + 1) == std::string::npos)
        {
            name.resize(colon);
        }
    }
    return name;
}

std::string guest_session_core_id(const char* core_path)
{
    std::string name = host_fs_file_name(core_path);
    size_t dot = name.find('.');
    if (dot != std::string::npos)
    {
        name.resize(dot);
    }
    size_t libretro = name.find("_libretro");
    if (libretro != std::string::npos)
    {
        name.resize(libretro);
    }
    for (size_t i = 0; i < name.size(); i++)
    {
        if (name[i] >= 'A' && name[i] <= 'Z')
        {
            name[i] = static_cast<char>(name[i] - 'A' + 'a');
        }
    }
    return name;
}

GuestSessionMode guest_session_mode_of(NetGuestNetplayMode mode)
{
    switch (mode)
    {
    case NetGuestNetplayMode::rollback:
        return GuestSessionMode::rollback;
    case NetGuestNetplayMode::link_cable:
        return GuestSessionMode::link_cable;
    case NetGuestNetplayMode::link:
        break;
    }
    return GuestSessionMode::link;
}

bool guest_session_mode_plays_frames(GuestSessionMode mode)
{
    return mode == GuestSessionMode::rollback || mode == GuestSessionMode::link_cable;
}

NetGuestNetplayMode guest_session_wire_mode(GuestSessionMode mode)
{
    switch (mode)
    {
    case GuestSessionMode::rollback:
        return NetGuestNetplayMode::rollback;
    case GuestSessionMode::link_cable:
        return NetGuestNetplayMode::link_cable;
    case GuestSessionMode::link:
    case GuestSessionMode::stream:
        break;
    }
    return NetGuestNetplayMode::link;
}

static const char* mode_log_name(GuestSessionMode mode)
{
    switch (mode)
    {
    case GuestSessionMode::rollback:
        return "ROLLBACK";
    case GuestSessionMode::link_cable:
        return "LINK CABLE";
    case GuestSessionMode::link:
        return "PASSTHROUGH";
    case GuestSessionMode::stream:
        break;
    }
    return "STREAM";
}

bool guest_session_make_link(GuestSession* session, NetAccess* access, const char* beacon_host,
                             const char* core_path, const char* content_path, const NetGuestNetplayRoom* netplay,
                             bool internet, uint64_t now_ms)
{
    NetGuestLink link;
    if (!net_guest_link_make(&link))
    {
        SDL_Log("Guest link: no randomness for a link");
        return false;
    }
    if (netplay != nullptr)
    {
        // A room's seats are its own (net_access_guest_set_netplay): every
        // guest has one, nobody only watches.
        net_access_guest_open(access, &link, netplay->seats, 0);
    }
    else
    {
        net_access_guest_open(access, &link, static_cast<uint32_t>(session->players),
                              static_cast<uint32_t>(session->spectators));
    }
    // With the link, before anyone joins (a REFRESH LINK says it again: the same room).
    net_access_guest_set_netplay(access, netplay);
    session->netplay = netplay != nullptr;
    session->live_mode = GuestSessionMode::stream;
    if (session->netplay)
    {
        session->live_mode = guest_session_mode_of(netplay->mode);
    }
    session->link = link;
    // Every room's link is the beacon's page (https://), so it opens in any
    // browser (Andrés, 2026-12-28); piccolo reads it too. A netplay room's names
    // its mode and core, so the page offers piccolo (and piccolo in the
    // browser with that core) instead of piccoletto.
    if (session->netplay)
    {
        std::string core = guest_session_core_id(core_path);
        if (net_guest_link_url_netplay(&link, beacon_host, netplay->mode, core.c_str(), session->link_text,
                                       sizeof(session->link_text)) == 0)
        {
            net_guest_link_url(&link, beacon_host, session->link_text, sizeof(session->link_text));
        }
    }
    else
    {
        net_guest_link_url(&link, beacon_host, session->link_text, sizeof(session->link_text));
    }
    net_guest_link_wipe(&link);
    if (!session->live)
    {
        session->core_path = core_path;   // the game started with these (start_game)
        session->content_path = content_path;
    }
    session->live = true;
    if (session->netplay)
    {
        SDL_Log("Guest link: a %s room for \"%s\" (%s %s), %u seats",
                mode_log_name(session->live_mode), session->title, netplay->core.library_name,
                netplay->core.version, static_cast<unsigned>(netplay->seats));
    }
    else
    {
        SDL_Log("Guest link: open for \"%s\", %d players, %d spectators", session->title, session->players,
                session->spectators);
    }
    // The link shows once its room is on the beacon and its card is sent
    // (guest_session_update): pasted anywhere, it has its card at once.
    session->local_only = !internet;
    session->preparing = internet;
    session->prepare_sent = false;
    session->prepare_started_ms = now_ms;
    return true;
}

void guest_session_go_online(GuestSession* session, uint64_t now_ms)
{
    if (!session->live || !session->local_only)
    {
        return;
    }
    session->local_only = false;
    session->preparing = true;
    session->prepare_sent = false;
    session->prepare_started_ms = now_ms;
}

void guest_session_public_info(const GuestSession* session, const NetGuestNetplayRoom* netplay, const char* core_name,
                               const char* core_version, BeaconRoomInfo* info)
{
    *info = BeaconRoomInfo{};
    std::snprintf(info->title, sizeof(info->title), "%s", session->title);
    std::snprintf(info->core_name, sizeof(info->core_name), "%s", core_name);
    std::snprintf(info->core_version, sizeof(info->core_version), "%s", core_version);
    std::string core_id = guest_session_core_id(session->core_path.c_str());
    if (core_id.size() < sizeof(info->core_id))
    {
        std::snprintf(info->core_id, sizeof(info->core_id), "%s", core_id.c_str());
    }
    if (netplay == nullptr)
    {
        return;   // STREAM
    }
    switch (netplay->mode)
    {
    case NetGuestNetplayMode::rollback:
        info->mode = BeaconRoomMode::ROLLBACK;
        break;
    case NetGuestNetplayMode::link_cable:
        info->mode = BeaconRoomMode::LINK_CABLE;
        break;
    case NetGuestNetplayMode::link:
        info->mode = BeaconRoomMode::LINK;
        break;
    }
    std::snprintf(info->core_name, sizeof(info->core_name), "%s", netplay->core.library_name);
    std::snprintf(info->core_version, sizeof(info->core_version), "%s", netplay->core.version);
    std::snprintf(info->core_build, sizeof(info->core_build), "%s", netplay->core.build);
    game_rooms_write_game_id(&netplay->game, info->game_id, sizeof(info->game_id));
}

// The room's owner key isn't left on the stack (volatile: the compiler may not drop it).
static void wipe(uint8_t* bytes, size_t size)
{
    volatile uint8_t* out = bytes;
    for (size_t i = 0; i < size; i++)
    {
        out[i] = 0;
    }
}

bool guest_session_list_public(GuestSession* session, NetAccess* access, const BeaconRoomInfo* info)
{
    uint8_t owner_key[NET_GUEST_OWNER_KEY_SIZE] = {};
    NetGuestLink link;
    if (!session->live || !net_guest_public_link_make(owner_key, &link))
    {
        return false;
    }
    session->is_public = net_access_public_open(access, owner_key, info, access->guest_players, access->guest_spectators);
    session->public_told = false;
    net_guest_link_wipe(&link);
    wipe(owner_key, sizeof(owner_key));
    SDL_Log("Guest link: the room is %s", session->is_public ? "going on the beacon's list" : "not one the beacon lists");
    return session->is_public;
}

GuestSessionOffer guest_session_offered(bool netplay_feature, bool core_netpacket, bool core_states, bool core_cable)
{
    GuestSessionOffer offer;
    offer.link = netplay_feature && core_netpacket;
    offer.rollback = netplay_feature && core_states;
    offer.link_cable = netplay_feature && core_cable;
    return offer;
}

bool guest_session_mode_offered(const GuestSessionOffer* offer, GuestSessionMode mode)
{
    switch (mode)
    {
    case GuestSessionMode::link:
        return offer->link;
    case GuestSessionMode::rollback:
        return offer->rollback;
    case GuestSessionMode::link_cable:
        return offer->link_cable;
    case GuestSessionMode::stream:
        break;
    }
    return true;
}

GuestSessionMode guest_session_mode_now(const GuestSession* session, const GuestSessionOffer* offer)
{
    return guest_session_mode_offered(offer, session->mode) ? session->mode : GuestSessionMode::stream;
}

bool guest_session_set_mode(GuestSession* session, GuestSessionMode mode, const GuestSessionOffer* offer)
{
    if (!guest_session_mode_offered(offer, mode))
    {
        return false;
    }
    session->mode = mode;
    return session->live && session->live_mode != mode;
}

bool guest_session_netplay_lost(const GuestSession* session, bool netplay_feature)
{
    return session->live && session->netplay && !netplay_feature;
}

bool guest_session_same_game(const GuestSession* session, const char* core_path,
                             const char* content_path)
{
    return core_path == session->core_path && content_path == session->content_path;
}

void guest_session_end(GuestSession* session, NetAccess* access)
{
    if (access != nullptr && session->live)
    {
        net_access_guest_close(access);
    }
    session->live = false;
    session->netplay = false;
    session->is_public = false;
    session->public_told = false;
    session->local_only = false;
    session->live_mode = GuestSessionMode::stream;
    session->preparing = false;
    session->prepare_sent = false;
    session->seats_sent = NetGuestSeats{};
    session->next_seats_ms = 0;
    session->copy_when_ready = false;
    session->link_text[0] = '\0';
    net_guest_link_wipe(&session->link);
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        session->told[i] = false;
    }
}

bool guest_session_wants_frame(GuestSession* session, const NetAccess* access, uint64_t now_ms)
{
    if (!session->live || session->local_only)
    {
        return false;
    }
    GuestCardState state = guest_card_state(&session->card);
    if (session->preparing)
    {
        // The frame taken when the window opened was handed to the last
        // send (a REFRESH LINK sends again): taken again then.
        bool ready = net_access_guest_ready(access) || now_ms - session->prepare_started_ms >= GUEST_PREPARE_MS;
        return !session->prepare_sent && ready && state != GuestCardState::sending && session->frame.pixels.empty();
    }
    return now_ms >= session->next_refresh_ms && state != GuestCardState::sending;
}

GuestSessionUpdate guest_session_update(GuestSession* session, const NetAccess* access, const char* beacon_host,
                                        uint64_t now_ms)
{
    if (session->local_only)
    {
        return GuestSessionUpdate::idle;   // the beacon hears nothing of it
    }
    // A new link: its card goes up once its room is joined (or after
    // GUEST_PREPARE_MS: no WebRTC here, or a beacon that's slow), and the link
    // shows when that send is done, sent or not.
    if (session->live && session->preparing)
    {
        bool ready = net_access_guest_ready(access) || now_ms - session->prepare_started_ms >= GUEST_PREPARE_MS;
        GuestCardState state = guest_card_state(&session->card);
        if (!session->prepare_sent && ready && state != GuestCardState::sending)
        {
            guest_card_send(&session->card, beacon_host, &session->link, session->title, &session->frame);
            session->prepare_sent = true;
            session->next_refresh_ms = now_ms + GUEST_CARD_REFRESH_MS;
        }
        else if (session->prepare_sent && state != GuestCardState::sending)
        {
            session->preparing = false;
            SDL_Log("Guest link: ready (%s)", state == GuestCardState::sent ? "its card is up" : "no card");
            return GuestSessionUpdate::link_ready;
        }
        return GuestSessionUpdate::preparing;
    }
    // How many are in, for the join page (PLAYERS and SPECTATORS, as the
    // access counts them): when it changes, and every GUEST_SEATS_REFRESH_MS.
    if (session->live && guest_seats_state(&session->seats_upload) != GuestCardState::sending)
    {
        NetGuestSeats seats = net_access_guest_seats(access);   // the join page's line
        bool changed = std::memcmp(&seats, &session->seats_sent, sizeof(seats)) != 0;
        if (changed || now_ms >= session->next_seats_ms)
        {
            guest_seats_send(&session->seats_upload, beacon_host, &session->link, &seats);
            session->seats_sent = seats;
            session->next_seats_ms = now_ms + GUEST_SEATS_REFRESH_MS;
        }
    }
    // A live link's picture follows the game (Andrés): taken again and sent
    // every GUEST_CARD_REFRESH_MS, unless the last send is still going.
    if (session->live && now_ms >= session->next_refresh_ms &&
        guest_card_state(&session->card) != GuestCardState::sending)
    {
        session->next_refresh_ms = now_ms + GUEST_CARD_REFRESH_MS;
        guest_card_send(&session->card, beacon_host, &session->link, session->title, &session->frame);
        return GuestSessionUpdate::refreshed;
    }
    return GuestSessionUpdate::idle;
}

// The link to the clipboard; the notification card only when it got there
// (a browser refuses a copy that isn't right after a click).
bool guest_session_copy_link(GuestSession* session, uint64_t now_ms)
{
    if (clipboard_set_text(session->link_text))
    {
        session->copied_ms = now_ms > 0 ? now_ms : 1;
        return true;
    }
    return false;
}

void guest_session_link_ready(GuestSession* session, uint64_t now_ms)
{
    if (!session->copy_when_ready)
    {
        return;
    }
    session->copy_when_ready = false;
    // TODO(round1): on Android REFRESH LINK should open the share sheet with
    // the link; piccolo has no path to it yet, so it's copied there too.
    // In the browser this copy comes too long after the click to be allowed:
    // no card then, and a click on the link field copies it.
    guest_session_copy_link(session, now_ms);
}

void guest_session_tell_ports(GuestSession* session, NetAccess* access, const InputNet* input_net,
                              const InputSystem* input)
{
    if (access == nullptr || !session->live)
    {
        return;
    }
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (net_access_guest(access, peer) == nullptr)
        {
            session->told[peer] = false;
            continue;
        }
        int32_t port = input_net_peer_port(input_net, input, peer);
        uint8_t value = port == INPUT_NO_PORT ? NET_GUEST_NO_PORT : static_cast<uint8_t>(port);
        if (session->told[peer] && session->told_port[peer] == value)
        {
            continue;
        }
        uint8_t message[2];
        size_t size = net_guest_write_port(message, sizeof(message), value);
        if (net_access_send(access, peer, NetChannel::control, message, size))
        {
            session->told[peer] = true;
            session->told_port[peer] = value;
        }
    }
}

void guest_session_set_seats(GuestSession* session, NetAccess* access, int32_t players, int32_t spectators)
{
    int32_t most = static_cast<int32_t>(NET_GUEST_MAX_SEATS);
    players = players < 0 ? 0 : (players > most ? most : players);
    spectators = spectators < 0 ? 0 : spectators;
    if (players + spectators > most)
    {
        spectators = most - players;
    }
    if (players + spectators == 0)
    {
        players = 1;
    }
    session->players = players;
    session->spectators = spectators;
    if (session->live && access != nullptr)
    {
        net_access_guest_set_seats(access, static_cast<uint32_t>(players), static_cast<uint32_t>(spectators));
    }
}

void guest_session_kick(NetAccess* access, uint32_t peer, const uint8_t* key)
{
    if (access == nullptr)
    {
        return;
    }
    const NetAccessPeer* guest = net_access_guest(access, peer);
    if (guest != nullptr && std::memcmp(guest->key, key, NET_KEY_SIZE) == 0)
    {
        net_access_guest_kick(access, peer);
    }
}

void guest_session_ban(NetAccess* access, uint32_t peer, const uint8_t* key)
{
    if (access == nullptr)
    {
        return;
    }
    const NetAccessPeer* guest = net_access_guest(access, peer);
    if (guest != nullptr && std::memcmp(guest->key, key, NET_KEY_SIZE) == 0)
    {
        net_access_ban_guest(access, peer);
    }
}

// The room this device hosts (app_guest.h).

#include "app_guest.h"
#include "app_ui_modes.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "core_session.h"
#include "frame_pixel_format.h"
#include "guest_card.h"
#include "guest_session.h"
#include "libretro.h"
#include "libretro_video.h"
#include "app_links.h"
#include "net_beacon.h"
#include "net_guest.h"
#include "net_http.h"
#include "netplay_link.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "platform.h"
#include "settings.h"

#include "app_game.h"
#include "app_join.h"
#include "app_link_ui.h"
#include "app_net.h"
#include "app_pair.h"
#include "app_rollback.h"
#include "app_second.h"
#include "app_settings.h"
#include "input_net.h"

// --- The link and its card --------------------------------------------------

// The beacon's host name for guest links, from the BEACON SERVER setting.
std::string guest_beacon_host(const App* app)
{
    std::string setting = settings_get_text(&app->settings, PICCOLO_NET_BEACON);
    return guest_session_beacon_host(setting.c_str());
}

// The frame shown now, for the card. Under the network lock it only copies the
// frame (guest_card_frame_copy): the PNG is made by the upload thread
// (guest_card_send). A core without a frame in memory (none yet): no picture,
// the card goes up without one (the beacon shows white noise).
static void guest_capture(App* app)
{
    GuestSession* session = &app->guest.session;
    session->frame.pixels.clear();
    if (!game_running(app) || app->session.host == nullptr)
    {
        return;
    }
    const LibretroVideoFrame* video = &app->session.host->video;
    FramePixelFormat format = core_session_pixel_format(video->format);
    uint32_t pitch = video->width * video->bytes_per_pixel;
    if (!guest_card_frame_copy(&session->frame, video->pixels, video->width, video->height, pitch, format))
    {
        SDL_Log("Guest link: no picture for the card");
    }
}

// NETPLAY (or the QUICK MENU's INVITE) opens: the game's name cleaned for the
// room, and the frame shown now for its card (a room already open keeps its own).
void guest_prepare(App* app)
{
    GuestSession* session = &app->guest.session;
    if (!session->live)
    {
        guest_session_title(app->game.game_name, app->game.core_name, session->title);
        guest_capture(app);
    }
}

// MODE, ROOM, PLAYERS and SPECTATORS as they were last picked (guest_apply
// keeps them). At start, with no link yet. A core that can't play in that MODE
// gets STREAM, and the pick stays for the next one that can.
void guest_load_room(App* app)
{
    app->guest.session.mode = static_cast<GuestSessionMode>(settings_get_enum(&app->settings, PICCOLO_GUEST_MODE));
    app->guest.session.want_public = settings_get_bool(&app->settings, PICCOLO_GUEST_PUBLIC);
    guest_session_set_seats(&app->guest.session, nullptr, settings_get_int(&app->settings, PICCOLO_GUEST_PLAYERS),
                            settings_get_int(&app->settings, PICCOLO_GUEST_SPECTATORS));
}

// The room as NETPLAY, the QUICK MENU and the browser's page show it. Under
// the network lock when `access` isn't nullptr (the network is off).
void netplay_room_fill(App* app, const NetAccess* access, NetplayRoomState* state)
{
    netplay_room_state(state, access, &app->net.input_net, &app->input, game_running(app), net_enabled_now(app), app->net.port,
                       !app->net.beacon_applied.empty(), &app->strings);
    state->netplay = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_NETPLAY);
    state->offered = guest_offered(app);
    std::snprintf(state->our_name, sizeof(state->our_name), "%.*s", static_cast<int>(sizeof(state->our_name) - 1), app_user_name(app));
    netplay_room_set_seats(&app->guest.session, state);
    for (uint32_t i = 0; i < NETPLAY_ROOM_SEAT_NAMES && game_running(app); i++)
    {
        app_link_ui_console_name(app, i + 1, false, state->seat_names[i], sizeof(state->seat_names[i]));
    }
}

// What MODE offers: with NETPLAY on, LINK when the running core gave
// netpacket (the link session holds the game, console 0), ROLLBACK when its
// states can be sent, LINK CABLE when two of it can. None while the game is in someone else's room.
GuestSessionOffer guest_offered(App* app)
{
    if (app->join.netpacket_net || app->join.join.step == LinkJoinStep::starting)
    {
        return GuestSessionOffer{};
    }
    bool netpacket = app->second.session_made && game_running(app) && app->second.leader.netpacket_given;
    bool netplay = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_NETPLAY);
    return guest_session_offered(netplay, netpacket, netplay && app_rollback_offered(app),
                                 netplay && app_rollback_cable_offered(app));
}

// A netplay room for the running game: its core, with the build the core
// downloader installed ("" for a core put there by hand: guests are warned),
// and what game it is, which a ROLLBACK or a LINK CABLE room can't do without
// (guests need the same one). It may read the whole game: not under the network lock.
static bool guest_netplay_room(const App* app, GuestSessionMode mode, NetGuestNetplayRoom* room)
{
    if (app->session.host == nullptr)
    {
        return false;
    }
    std::string build = netplay_link_installed_build(app->game.cores_directory.c_str(), app->game.running_core_file);
    *room = NetGuestNetplayRoom{};
    room->seats = static_cast<uint8_t>(NET_GUEST_NETPLAY_SEATS);
    if (!netplay_link_core(app->session.host, build.c_str(), &room->core))
    {
        SDL_Log("Guest link: the core's name or version can't be told to guests");
        return false;
    }
    bool known = netplay_link_game(app->session.host, &room->game);
    net_guest_game_set(&room->game, room->game.crc, room->game.size, app->guest.session.title);
    room->mode = guest_session_wire_mode(mode);
    if (mode == GuestSessionMode::rollback || mode == GuestSessionMode::link_cable)
    {
        room->seats = GUEST_SESSION_ROLLBACK_SEATS;
        return known;
    }
    return true;
}

// HTTP for the card and the public list, started here on the main thread
// (curl's setup isn't thread safe): before, only the core downloader started
// it, so on Windows (WinHTTP needs its session) every card failed until CORE
// MANAGER had run (Andrés's log: "WinHTTP is not initialized", 12172).
void guest_start_http()
{
#if defined(PICCOLO_GUEST_CARD)
    net_http_init("piccolo/" PICCOLO_VERSION);
#endif
}

// CREATE ROOM (or REFRESH LINK: a fresh link, the guests in stay). `room`: the
// netplay room (nullptr: STREAM). Under the network lock.
static void guest_make_link(App* app, const NetGuestNetplayRoom* room)
{
    guest_start_http();
    std::string beacon = guest_beacon_host(app);
    guest_session_make_link(&app->guest.session, &app->net_service.access, beacon.c_str(),
                            app->files.marker_core_path.c_str(), app->files.marker_content_path.c_str(),
                            room, !app->net.beacon_applied.empty(), SDL_GetTicks());
}

// The session ends: CLOSE ROOM, the game closed or changed, networking off, quitting.
// Under the network lock (or with the network stopped: `access` nullptr).
void guest_end(App* app, NetAccess* access)
{
    if (!app->guest.session.live)
    {
        return;
    }
    guest_session_end(&app->guest.session, access);
    set_status(app, piccolo_text(&app->strings, Str::status_guests_ended));
    SDL_Log("Guest link: the session ended");
}

// A netplay room is listed on the local network while it's live (the NetAccess
// lists only a netplay room): as guests see it, by our NICKNAME (else the
// device's name) and the game's title. The asks are copied for the card.
// Under the network lock, once a frame.
static void guest_lan_locked(App* app)
{
    NetAccess* access = &app->net_service.access;
    GuestSession* session = &app->guest.session;
    if (session->live && !PICCOLO_BROWSER)
    {
        net_access_guest_set_lan_room(access, app_user_name(app), session->title);
    }
    else if (access->lan_room)
    {
        net_access_guest_set_lan_room(access, nullptr, nullptr);
    }
    join_asks_take(&app->guest.asks, access);
}

// PUBLIC, while the room is live: on the beacon's list once INTERNET DISCOVERY
// is on, and one word to the user if the beacon doesn't take it (its link and
// the local network work all the same). Under the network lock, once a frame.
static void guest_public_locked(App* app)
{
    GuestSession* session = &app->guest.session;
    NetAccess* access = &app->net_service.access;
    if (!session->live || !session->want_public || session->local_only || session->public_told)
    {
        return;
    }
    if (!session->is_public)
    {
        // (A netplay room says its core itself.)
        const LibretroHost* host = app->session.host;
        const char* core_name = host != nullptr ? host->system_info.library_name : nullptr;
        const char* core_version = host != nullptr ? host->system_info.library_version : nullptr;
        BeaconRoomInfo info;
        guest_session_public_info(session, session->netplay ? &access->netplay_room : nullptr, core_name != nullptr ? core_name : "",
                                  core_version != nullptr ? core_version : "", &info);
        session->public_told = !guest_session_list_public(session, access, &info);
    }
    else
    {
        NetAccessPublicState listed;
        net_access_public_state(access, &listed);
        session->public_told = listed.status == NetSignalPublicStatus::refused || listed.status == NetSignalPublicStatus::unsupported;
        if (session->public_told)
        {
            SDL_Log("Guest link: the beacon doesn't list the room (%d)", static_cast<int>(listed.refusal));
        }
    }
    if (session->public_told)
    {
        set_status(app, piccolo_text(&app->strings, Str::status_guests_public_refused));
    }
}

// Once a frame under the network lock: the session follows its game, and
// each guest learns its port. Another game (or core) ends it, a guest can't
// control what's shown; a hard reset starts the same files again and keeps
// it (Andrés, 2026-11-25).
void guest_update_locked(App* app)
{
    guest_lan_locked(app);
    GuestSession* session = &app->guest.session;
    NetAccess* access = &app->net_service.access;
    bool same_game = guest_session_same_game(session, app->files.marker_core_path.c_str(), app->files.marker_content_path.c_str());
    bool netplay = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_NETPLAY);
    if (session->live && (!game_running(app) || !same_game || guest_session_netplay_lost(session, netplay)))
    {
        guest_end(app, access);
    }
    if (session->live)
    {
        uint64_t now_ms = SDL_GetTicks();
        if (!app->net.beacon_applied.empty())
        {
            guest_session_go_online(session, now_ms);   // (a room made without it)
        }
        guest_public_locked(app);
        std::string beacon = guest_beacon_host(app);
        if (guest_session_wants_frame(session, access, now_ms))
        {
            guest_capture(app);
        }
        GuestSessionUpdate update = guest_session_update(session, access, beacon.c_str(), now_ms);
        if (update == GuestSessionUpdate::link_ready)
        {
            guest_session_link_ready(session, now_ms);   // REFRESH LINK: copied now, and the card says so
        }
        if (update == GuestSessionUpdate::preparing || update == GuestSessionUpdate::link_ready)
        {
            return;
        }
    }
    guest_session_tell_ports(session, access, &app->net.input_net, &app->input);
}

// The ask card's HOLD START (every frame, `held`: START on any controller,
// or a finger on the card): accepts the oldest ask, as its ACCEPT in NETPLAY.
void guest_hold_accept(App* app, bool held)
{
    if (!app->net.running)
    {
        app->guest.asks.asks.clear();   // the network stopped: its asks went with it
    }
    JoinAsk accepted;
    if (!join_asks_hold(&app->guest.asks, pair_request_in_game(app), held, SDL_GetTicks(), &accepted) || !app->net.running)
    {
        return;
    }
    net_service_lock(&app->net_service);
    bool answered = net_access_guest_answer(&app->net_service.access, accepted.peer, accepted.key, true);
    net_service_unlock(&app->net_service);
    SDL_Log("Network: \"%s\"'s ask to join accepted from the game%s", accepted.name, answered ? "" : ", but it was gone");
}

// HOST THIS GAME, our ROOM, the QUICK MENU's and the browser's: what was done there.
void guest_apply(App* app, const NetplayRoomAction* action)
{
    // ENABLE NETWORK / ENABLE INTERNET DISCOVERY: for this run, nothing saved
    // (net_update starts what they turn on).
    if (action->press == NetplayRoomPress::enable_network)
    {
        net_enable_for_session(app);
    }
    if (action->press == NetplayRoomPress::enable_internet)
    {
        net_internet_for_session(app);
    }
    // MODE: with a room of another mode live (the QUICK MENU, the browser),
    // that one ends (its guests are told) and a new one opens in this mode,
    // its link copied once it's ready.
    GuestSession* session = &app->guest.session;
    GuestSessionOffer offer = guest_offered(app);
    bool replaced = action->mode_changed && guest_session_set_mode(session, action->mode, &offer) && app->net.running;
    NetGuestNetplayRoom room;
    GuestSessionMode mode = guest_session_mode_now(session, &offer);
    bool create = replaced || (action->press == NetplayRoomPress::create && !session->live && app->net.running);
    bool netplay = create && mode != GuestSessionMode::stream;
    if (netplay && !guest_netplay_room(app, mode, &room))
    {
        create = false;   // (a live room of another mode stays)
        replaced = false;
        set_status(app, piccolo_text(&app->strings, Str::status_guests_room_failed));
    }
    // Acts on the NetAccess, so under the lock.
    NetAccess* access = app->net.running ? &app->net_service.access : nullptr;
    if (access != nullptr)
    {
        net_service_lock(&app->net_service);
    }
    if (replaced)
    {
        guest_session_end(session, access);
        session->copy_when_ready = true;
    }
    NetplayRoomPress press = netplay_room_apply(session, action, access, SDL_GetTicks());
    if (create && access != nullptr)
    {
        guest_make_link(app, netplay ? &room : nullptr);
    }
    else if (press == NetplayRoomPress::new_link && session->live)
    {
        // The live room's mode, core and game: its guests stay in it.
        room = access->netplay_room;
        guest_make_link(app, session->netplay ? &room : nullptr);
    }
    else if (press == NetplayRoomPress::close)
    {
        guest_end(app, access);
    }
    if (access != nullptr)
    {
        net_service_unlock(&app->net_service);
    }
    // (The session's: what was taken, not what was asked.)
    if (action->mode_changed)
    {
        settings_set_enum(&app->settings, SettingLayer::global, PICCOLO_GUEST_MODE, static_cast<uint32_t>(session->mode));
    }
    if (action->public_changed)
    {
        settings_set_bool(&app->settings, SettingLayer::global, PICCOLO_GUEST_PUBLIC, session->want_public);
    }
    if (action->seats_changed)
    {
        settings_set_int(&app->settings, SettingLayer::global, PICCOLO_GUEST_PLAYERS, session->players);
        settings_set_int(&app->settings, SettingLayer::global, PICCOLO_GUEST_SPECTATORS, session->spectators);
    }
    if (action->mode_changed || action->public_changed || action->seats_changed)
    {
        save_settings(app);
    }
}

// --- A netplay room (PASSTHROUGH, ROLLBACK, LINK CABLE), the host's side ----

// The game off the network (it was on).
static void guest_netplay_off(App* app)
{
    app_netplay_off(app, &app->net_service.link);
    app->guest.netpacket_net = false;
    app_second_set_netplay(app, app->join.netpacket_net);
    SDL_Log("Guest link: the netplay room's game is off the network");
}

void guest_end_for_join(App* app)
{
    if (app->net.running && app->guest.session.live && app->guest.session.netplay)
    {
        SDL_Log("Guest link: our netplay room ends, the game joins another");
        net_service_lock(&app->net_service);
        guest_end(app, &app->net_service.access);
        net_service_unlock(&app->net_service);
    }
    if (app->guest.netpacket_net)
    {
        guest_netplay_off(app);
    }
}

// The game ends (app_game_ending): off before its core unloads, so the next
// game never starts on the room's network (the room itself ends at the next
// net_update: another game, or none).
void guest_netplay_game_ending(App* app)
{
    app->guest.netpacket_failed = false;   // the next game (a RELOAD too) tries again
    if (app->guest.netpacket_net)
    {
        guest_netplay_off(app);
    }
}

// Every loop, after net_update: while a netplay room is live with its game
// running, the game is on the network as its host, through the service's link
// pipe (PASSTHROUGH: its netpacket as client 0, each seat's guest the client of its
// seat; ROLLBACK and LINK CABLE: its frames, app_rollback.h); when the room ends (CLOSE ROOM, the game closed or changed, NETPLAY off,
// networking off) it is taken back. Not under the network lock (netplay_link.h).
// If it can't go on, it isn't tried again until the room or its game ends.
void guest_netplay_follow(App* app)
{
    const GuestSession* session = &app->guest.session;
    bool same_game = guest_session_same_game(session, app->files.marker_core_path.c_str(), app->files.marker_content_path.c_str());
    bool want = session->live && session->netplay && same_game && app->net.running && game_running(app) &&
                app->second.session_made;
    if (!want)
    {
        app->guest.netpacket_failed = false;
    }
    if (want && !app->guest.netpacket_net && !app->guest.netpacket_failed)
    {
        // Guests already linked were in this game's session before a HARD
        // RESET or a RELOAD: theirs starts over with ours.
        net_service_lock(&app->net_service);
        net_access_guest_netplay_restart(&app->net_service.access);
        net_service_unlock(&app->net_service);
        app_second_set_netplay(app, true);   // the local LINK CABLE's consoles stop first
        app->guest.netpacket_net = app_netplay_on(app, &app->net_service.link, &app->net_service.access.netplay_room,
                                                  NET_GUEST_NETPLAY_HOST);
        app->guest.netpacket_failed = !app->guest.netpacket_net;
        app_second_set_netplay(app, app->guest.netpacket_net || app->join.netpacket_net);
    }
    else if (!want && app->guest.netpacket_net)
    {
        guest_netplay_off(app);
    }
}

// The access's netplay events (app_net.cpp's loop, under the network lock):
// a guest's console linked (its core passed the check), its game stopped,
// or a guest refused. `name`: the guest's.
void guest_netplay_event(App* app, const NetAccessEvent* event, const char* name)
{
    const char* who = name != nullptr && std::strcmp(name, "?") != 0 ? name : event->info.name;
    char status[256] = {};
    if (event->type == NetAccessEventType::netplay_core_ok)
    {
        GuestSessionMode mode = app->guest.session.live_mode;
        bool rollback = mode == GuestSessionMode::rollback || mode == GuestSessionMode::link_cable;
        SDL_Log("Network: guest \"%s\" linked as %s %u (%s %s%s)", who,
                rollback ? "player" : "console", static_cast<unsigned>(event->netplay_seat + 1u),
                event->netplay_core.library_name, event->netplay_core.version,
                event->netplay_check != NetGuestCoreCheck::same_build ? ", not known to be our build" : "");
        Str text = event->netplay_check != NetGuestCoreCheck::same_build ? Str::status_netplay_unverified
                                                                         : Str::status_netplay_joined;
        if (rollback)
        {
            text = Str::status_rollback_joined;
        }
        std::snprintf(status, sizeof(status), piccolo_text(&app->strings, text), who,
                      static_cast<int>(event->netplay_seat + 1u));
        set_status(app, status);
    }
    else if (event->type == NetAccessEventType::netplay_stopped)
    {
        SDL_Log("Network: guest \"%s\" stopped its game (console %u)", who, static_cast<unsigned>(event->netplay_seat + 1u));
        std::snprintf(status, sizeof(status), piccolo_text(&app->strings, Str::status_netplay_stopped), who);
        set_status(app, status);
    }
    else if (event->type == NetAccessEventType::netplay_refused)
    {
        Str text = Str::status_netplay_refused_app;
        if (event->guest_bye == NetGuestBye::netplay_core)
        {
            text = Str::status_netplay_refused_core;
        }
        SDL_Log("Network: guest \"%s\" refused (bye %d; it said %s %s)", who, static_cast<int>(event->guest_bye),
                event->netplay_core.library_name, event->netplay_core.version);
        std::snprintf(status, sizeof(status), piccolo_text(&app->strings, text), who);
        set_status(app, status);
    }
}

// --- piccolo:// links ------------------------------------------------------

// piccolo:// links (app_links.h; Andrés, 2026-11-22): the window comes forward
// and a guest link opens. Any other says it isn't known.
void handle_links(App* app)
{
    std::string link;
    while (app_links_next(&app->links, &link))
    {
        SDL_RaiseWindow(app->shell.window);
        // A guest link (piccolo://join/..., or the beacon's https:// one):
        // piccolo joins it (Andrés, 2026-12-28): NETPLAY opens on JOINING
        // (app_join.h); a STREAM room says so there. Joining needs no
        // EXPERIMENTAL check, so a link works in the browser too; NETPLAY
        // only gates making a netplay room.
        NetGuestLink guest;
        char beacon[NET_GUEST_MAX_BEACON];
        if (net_guest_link_parse(link.c_str(), &guest, beacon, sizeof(beacon)))
        {
            app_join_link(app, &guest, beacon);
            net_guest_link_wipe(&guest);
            continue;
        }
        // A join link that didn't parse may still hold a token: only its
        // scheme and host are shown or logged. Any other link is logged cut at
        // the query / fragment and at a sane length.
        std::string shown = link;
        bool join_link = link.compare(0, 14, "piccolo://join") == 0;
        if (join_link)
        {
            shown = link.substr(0, 14);   // "piccolo://join"
        }
        else
        {
            size_t cut = shown.find_first_of("?#");
            if (cut != std::string::npos)
            {
                shown.resize(cut);
            }
            if (shown.size() > 200)
            {
                shown.resize(200);
            }
        }
        SDL_Log("Link: %s", shown.c_str());
        std::string text = std::string(piccolo_text(&app->strings, Str::status_link_unknown)) + " " +
                           (join_link ? shown : link);
        set_status(app, text.c_str());
    }
}

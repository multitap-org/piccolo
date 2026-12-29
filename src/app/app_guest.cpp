// NETPLAY's guest links: the link, its card on the beacon, the window.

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
#include "app_net.h"
#include "app_pair.h"
#include "app_rollback.h"
#include "app_second.h"
#include "app_settings.h"
#include "input_net.h"

// --- The link and its card --------------------------------------------------

// The beacon's host name for guest links, from the BEACON SERVER setting.
static std::string guest_beacon_host(const App* app)
{
    std::string setting = settings_get_text(&app->settings, PICCOLO_NET_BEACON);
    return guest_session_beacon_host(setting.c_str());
}

// The frame shown now, for the card and the window's preview. Under the
// network lock it only copies the frame (guest_card_frame_copy): the PNG is
// made by the upload thread (guest_card_send). The preview's conversion
// stays here: no PNG, a plain pixel conversion. A core without a frame in
// memory (none yet): no picture, the card goes up without one (the beacon
// shows white noise).
static void guest_capture(App* app)
{
    GuestWindow* window = &app->guest.guest_window;
    GuestSession* session = &app->guest.session;
    session->frame.pixels.clear();
    window->has_preview = false;   // until a new picture is uploaded: NO SCREENSHOT AVAILABLE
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
        return;
    }
    if (guest_card_frame_xrgb(video->pixels, video->width, video->height, pitch, format, &window->preview_pixels))
    {
        window->preview_width = video->width;
        window->preview_height = video->height;
        window->preview_pending = true;
    }
}

// The window (or the QUICK MENU's INVITE) opens with the game's name cleaned for the card and the frame
// shown now as its picture (a link already open keeps its own).
void guest_prepare(App* app)
{
    GuestSession* session = &app->guest.session;
    if (!session->live)
    {
        guest_session_title(app->game.game_name, app->game.core_name, session->title);
        guest_capture(app);
    }
}

// PLAYERS and SPECTATORS as they were last left (guest_apply keeps them). At start, with no link yet.
void guest_load_seats(App* app)
{
    guest_session_set_seats(&app->guest.session, nullptr, settings_get_int(&app->settings, PICCOLO_GUEST_PLAYERS),
                            settings_get_int(&app->settings, PICCOLO_GUEST_SPECTATORS));
}

// NETPLAY's window state, here and in the QUICK MENU and the browser's page.
// Under the network lock when `access` isn't nullptr (the network is off).
void guest_window_fill(App* app, const NetAccess* access, GuestWindowState* state)
{
    guest_window_state(state, access, &app->net.input_net, &app->input, game_running(app), net_enabled_now(app), app->net.port,
                       !app->net.beacon_applied.empty(), &app->strings);
    state->offered = guest_offered(app);
    guest_window_set_room(&app->guest.session, state);
    // JOIN A ROOM's LOCAL NETWORK: the rooms app_join_rooms found.
    const AppJoin* join = &app->join;
    state->lan = app_join_lan_offered(app);
    state->lan_scanning = join->lan.running;
    state->room_count = 0;
    for (size_t i = 0; i < join->lan_rows.size() && state->room_count < NET_ROOM_LIST_MAX; i++)
    {
        state->rooms[state->room_count++] = join->lan_rows[i];
    }
}

// What MODE offers: with NETPLAY on, LINK when the running core gave
// netpacket (the link session holds the game, console 0), ROLLBACK when its
// states can be sent. Neither while the game is in someone else's room.
GuestSessionOffer guest_offered(App* app)
{
    if (app->join.netpacket_net || app->join.join.step == LinkJoinStep::starting)
    {
        return GuestSessionOffer{};
    }
    bool netpacket = app->second.session_made && game_running(app) && app->second.leader.netpacket_given;
    bool netplay = settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_NETPLAY);
    return guest_session_offered(netplay, netpacket, netplay && app_rollback_offered(app));
}

// A netplay room's core: the running game's, with the build the core
// downloader installed ("" for a core put there by hand: guests are warned).
// A ROLLBACK room says its game too: guests need the same one.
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
        SDL_Log("Guest link: the core's name or version can't be told to guests: a STREAM link instead");
        return false;
    }
    if (mode == GuestSessionMode::rollback)
    {
        room->mode = NetGuestNetplayMode::rollback;
        room->seats = GUEST_SESSION_ROLLBACK_SEATS;
        return netplay_link_game(app->session.host, &room->game);
    }
    return true;
}

void open_guest_window(App* app)
{
    guest_prepare(app);
    guest_window_open(&app->guest.guest_window, game_running(app));
}

// CREATE LINK (or REFRESH LINK: a fresh link, the guests in stay). Under the network lock.
static void guest_make_link(App* app)
{
#if defined(PICCOLO_GUEST_CARD)
    // HTTP for the card, started here on the main thread (curl's setup isn't
    // thread safe): before, only the core downloader started it, so on
    // Windows (WinHTTP needs its session) every card failed until CORE MANAGER had
    // run (Andrés's log: "WinHTTP is not initialized", 12172).
    net_http_init("piccolo/" PICCOLO_VERSION);
#endif
    std::string beacon = guest_beacon_host(app);
    NetGuestNetplayRoom room;
    const GuestSession* session = &app->guest.session;
    // REFRESH LINK keeps the live room's mode: its guests stay in it.
    GuestSessionOffer offer = guest_offered(app);
    GuestSessionMode mode = session->live ? session->live_mode : guest_session_mode_now(session, &offer);
    bool netplay = mode != GuestSessionMode::stream;
    if (netplay && !guest_netplay_room(app, mode, &room))
    {
        if (session->live)
        {
            return;   // (the link that is there stays)
        }
        netplay = false;
    }
    guest_session_make_link(&app->guest.session, &app->net_service.access, beacon.c_str(),
                            app->files.marker_core_path.c_str(), app->files.marker_content_path.c_str(),
                            netplay ? &room : nullptr, SDL_GetTicks());
}

// The session ends: STOP NETPLAY, the game closed or changed, networking off, quitting.
// Under the network lock (or with the network stopped: `access` nullptr).
void guest_end(App* app, NetAccess* access)
{
    if (!app->guest.session.live)
    {
        return;
    }
    guest_session_end(&app->guest.session, access);
    app->guest.guest_window.open = false;
    set_status(app, piccolo_text(&app->strings, Str::status_guests_ended));
    SDL_Log("Guest link: the session ended");
}

// A LINK room is listed on the local network while it's live (the NetAccess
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
        std::string beacon = guest_beacon_host(app);
        if (guest_session_wants_frame(session, access, now_ms))
        {
            guest_capture(app);
        }
        GuestSessionUpdate update = guest_session_update(session, access, beacon.c_str(), now_ms);
        if (update == GuestSessionUpdate::link_ready)
        {
            guest_session_link_ready(session, now_ms);   // CREATE / REFRESH LINK: copied now, and the card says so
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

// JOIN A ROOM's PASTE: the clipboard's text into the field. SDL gives ""
// for an empty clipboard, which leaves the field as it was. (Not in the
// browser: PASTE is greyed there, guest_window_state.)
static void guest_paste_link(App* app)
{
    char* text = SDL_GetClipboardText();
    if (text == nullptr)
    {
        return;
    }
    guest_window_set_join_link(&app->guest.guest_window, text);
    SDL_free(text);
}

// JOIN A ROOM's JOIN: the typed link opens as a link from outside does
// (handle_links). Joining needs no game and no EXPERIMENTAL check. The field
// is emptied once the room opens (the link holds the room's key).
static void guest_join_typed(App* app)
{
    GuestWindow* window = &app->guest.guest_window;
    NetGuestLink guest;
    char beacon[NET_GUEST_MAX_BEACON];
    if (!net_guest_link_parse(window->join_link, &guest, beacon, sizeof(beacon)))
    {
        SDL_Log("Netplay: the typed link isn't an invite link");
        set_status(app, piccolo_text(&app->strings, Str::status_guests_join_bad));
        return;
    }
    bool joined = app_join_link(app, &guest, beacon);
    net_guest_link_wipe(&guest);
    if (joined)
    {
        std::memset(window->join_link, 0, sizeof(window->join_link));
        window->open = false;   // JOIN's window takes over
    }
}

// TOOLS > NETPLAY and QUICK MENU > NETPLAY > INVITE: what was done there.
void guest_apply(App* app, const GuestWindowAction* action)
{
    if (action->press == GuestWindowPress::paste)
    {
        guest_paste_link(app);
        return;
    }
    if (action->press == GuestWindowPress::join)
    {
        guest_join_typed(app);
        return;
    }
    if (action->press == GuestWindowPress::refresh_rooms)
    {
        app_join_refresh_rooms(app);
        return;
    }
    if (action->press == GuestWindowPress::ask_room)
    {
        GuestWindowState state;
        guest_window_fill(app, nullptr, &state);   // (the rooms only: no NetAccess needed)
        const LanRoomRow* room = guest_window_picked_room(&app->guest.guest_window, &state);
        if (room != nullptr && lan_rooms_may_ask(room) && app_join_lan(app, room))
        {
            app->guest.guest_window.open = false;   // JOIN's window takes over
        }
        return;
    }
    // ENABLE NETWORK / ENABLE INTERNET DISCOVERY in NETPLAY: for this
    // run, nothing saved (net_update starts what they turn on).
    if (action->press == GuestWindowPress::enable_network)
    {
        net_enable_for_session(app);
    }
    if (action->press == GuestWindowPress::enable_internet)
    {
        net_internet_for_session(app);
    }
    // Acts on the NetAccess, so under the lock.
    NetAccess* access = app->net.running ? &app->net_service.access : nullptr;
    if (access != nullptr)
    {
        net_service_lock(&app->net_service);
    }
    // MODE: with a link of the other mode live, that link ends (its guests
    // are told) and a new one opens in this mode, copied once it's ready.
    GuestSessionOffer offer = guest_offered(app);
    if (action->mode_changed && guest_session_set_mode(&app->guest.session, action->mode, &offer) && access != nullptr)
    {
        guest_session_end(&app->guest.session, access);
        app->guest.session.copy_when_ready = true;
        guest_make_link(app);
    }
    GuestWindowPress press = guest_window_apply(&app->guest.session, action, access, SDL_GetTicks());
    if (press == GuestWindowPress::make_link || press == GuestWindowPress::new_link)
    {
        guest_make_link(app);
    }
    else if (press == GuestWindowPress::end)
    {
        guest_end(app, access);
    }
    if (access != nullptr)
    {
        net_service_unlock(&app->net_service);
    }
    if (action->seats_changed)
    {
        // (The session's: what fits, not what was typed.)
        settings_set_int(&app->settings, SettingLayer::global, PICCOLO_GUEST_PLAYERS, app->guest.session.players);
        settings_set_int(&app->settings, SettingLayer::global, PICCOLO_GUEST_SPECTATORS, app->guest.session.spectators);
        save_settings(app);
    }
}

// --- A netplay room (LINK, ROLLBACK), the host's side -----------------------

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
// pipe (LINK: its netpacket as client 0, each seat's guest the client of its
// seat; ROLLBACK: its frames, app_rollback.h); when the room ends (STOP, the game closed or changed, NETPLAY off,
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
        bool rollback = app->guest.session.live_mode == GuestSessionMode::rollback;
        SDL_Log("Network: guest \"%s\" linked as %s %u (%s %s%s)", who,
                rollback ? "player" : "console", static_cast<unsigned>(event->netplay_seat + 1u), event->netplay_core.library_name, event->netplay_core.version,
                event->netplay_check == NetGuestCoreCheck::unverified ? ", build unverified" : "");
        Str text = event->netplay_check == NetGuestCoreCheck::unverified ? Str::status_netplay_unverified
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
        else if (event->guest_bye == NetGuestBye::netplay_build)
        {
            text = Str::status_netplay_refused_build;
        }
        SDL_Log("Network: guest \"%s\" refused (bye %d; it said %s %s)", who, static_cast<int>(event->guest_bye),
                event->netplay_core.library_name, event->netplay_core.version);
        std::snprintf(status, sizeof(status), piccolo_text(&app->strings, text), who);
        set_status(app, status);
    }
}

// --- piccolo:// links ------------------------------------------------------

// piccolo:// links (app_links.h; Andrés, 2026-11-22: for links to come, such
// as joining a game from the lobby: piccolo://join/<room> is kept for that).
// Nothing opens one yet: the window comes forward and says so.
void handle_links(App* app)
{
    std::string link;
    while (app_links_next(&app->links, &link))
    {
        SDL_RaiseWindow(app->shell.window);
        // A guest link (piccolo://join/..., or the beacon's https:// one):
        // piccolo joins it (Andrés, 2026-12-28): a LINK room opens JOIN
        // (app_join.h); a STREAM room says so there. Joining needs no
        // EXPERIMENTAL check, so a link works in the browser too; NETPLAY
        // only gates making a LINK room.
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

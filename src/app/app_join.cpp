// A netplay room joined: picked from GAME ROOMS or by its invite link (app_join.h).

#include "app_join.h"

#include "app.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app_links.h"
#include "content_archive.h"
#include "core_catalog.h"
#include "host_fs.h"
#include "libretro_netpacket.h"
#include "net_beacon.h"
#include "net_client.h"
#include "netplay_link.h"
#include "netplay_room.h"
#include "pairing.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "platform.h"
#include "settings.h"

#include "app_devices.h"
#include "app_game.h"
#include "app_guest.h"
#include "app_net.h"
#include "app_netplay.h"
#include "app_cache.h"
#include "app_rollback.h"
#include "app_second.h"
#include "app_settings.h"
#include "app_share.h"
#include "app_ui_modes.h"

// While the room's core is missing (or the wrong one) and NETPLAY is up, the
// cores are looked at again this often: one installed meanwhile from TOOLS >
// CORE MANAGER is found.
constexpr uint64_t CORE_RECHECK_MS = 2000;

// --- The connection ---------------------------------------------------------

// Our game's netpacket off the network, then the connection closed (both
// only if they're there). Nothing is told to the host here.
static void close_connection(App* app)
{
    AppJoin* join = &app->join;
    if (join->netpacket_net)
    {
        app_netplay_off(app, &join->service.link);   // before the pipe goes with the service
        join->netpacket_net = false;
        app_second_set_netplay(app, app->guest.netpacket_net);
        SDL_Log("Join: our game is off the network");
    }
    if (join->service_running)
    {
        net_client_service_stop(&join->service);
        join->service_running = false;
    }
}

// Our game stopped (or we leave while it runs): the host is told, so its
// seat stops waiting for our packets.
static void tell_stopped(App* app)
{
    AppJoin* join = &app->join;
    if (!join->service_running)
    {
        return;
    }
    net_client_service_lock(&join->service);
    net_client_guest_send_stopped(&join->service.client);
    net_client_service_unlock(&join->service);
}

// The join is over: the connection and its LOAD GAME closed, idle again.
// NETPLAY stays as it was, with its lists back. `status`: what the player is
// told (nullptr: nothing).
static void finish(App* app, const char* status)
{
    AppJoin* join = &app->join;
    close_connection(app);
    if (join->picking)
    {
        app->settings_state.picker.open = false;
        join->picking = false;
    }
    link_join_reset(&join->join);
    join->host[0] = '\0';
    join->take_running = false;
    join->running_seen = 0;
    join->other_game = false;
    join->picking_host_game = false;
    join->other_host_game = false;
    game_finder_stop(&join->host_game);
    if (status != nullptr)
    {
        set_status(app, status);
    }
}

// What an ended join says.
static const char* end_text(App* app, const LinkJoin* join)
{
    switch (join->end)
    {
    case LinkJoinEnd::refused:
        return piccolo_text(&app->strings, pairing_refusal_text(join->refusal));
    case LinkJoinEnd::stream_room:
        return piccolo_text(&app->strings, Str::status_join_stream_room);
    case LinkJoinEnd::no_netpacket:
        return piccolo_text(&app->strings, Str::status_join_no_netpacket);
    case LinkJoinEnd::cancelled:
    case LinkJoinEnd::game_stopped:
        return piccolo_text(&app->strings, Str::status_join_left);
    case LinkJoinEnd::start_failed:
        return piccolo_text(&app->strings, Str::status_join_start_failed);
    case LinkJoinEnd::after_host:   // THE HOST LEFT was said when it did
    case LinkJoinEnd::none:
        break;
    }
    return nullptr;
}

// A ROLLBACK guest's game runs on alone: it was the host's, so its save data
// isn't written here (LibretroHost::saves_off). A savestate keeps it.
static void say_not_saved(App* app)
{
    if (game_running(app) && app->session.host->saves_off)
    {
        set_status(app, piccolo_text(&app->strings, Str::status_join_not_saved));
    }
}

// A join already going is left first (its game, if any, runs on alone).
static void leave_other(App* app)
{
    AppJoin* join = &app->join;
    if (join->join.step == LinkJoinStep::idle)
    {
        return;
    }
    bool in_game = link_join_in_game(&join->join);
    if (in_game)
    {
        tell_stopped(app);
    }
    finish(app, nullptr);
    if (in_game)
    {
        say_not_saved(app);
    }
}

// The connection's service starts, named. False when it can't (no network:
// the status says so). The service is left locked on true.
static bool open_connection(App* app)
{
    AppJoin* join = &app->join;
    close_connection(app);
    // The device key is the listener's (a guest's session uses a throwaway one anyway).
    if (!net_prepare(app) ||
        !net_client_service_start(&join->service, &app->net.identity, net_device_info(app), ""))
    {
        SDL_Log("Join: the network couldn't start");
        set_status(app, piccolo_text(&app->strings, Str::status_join_no_network));
        return false;
    }
    join->service_running = true;
    net_client_service_lock(&join->service);
    // The host lists us by our NICKNAME (else the device's name), as piccoletto does.
    net_client_set_name(&join->service.client, app_user_name(app));
    return true;
}

// A guest link opened (app_join_handle_links): a join starts, connected as a guest
// through the link's beacon (one that names none, as the join page's for the
// default beacon, goes through that one), and NETPLAY opens on JOINING. False
// when the connection can't start.
bool app_join_link(App* app, const NetGuestLink* link, const char* beacon)
{
    AppJoin* join = &app->join;
    leave_other(app);
    if (!open_connection(app))
    {
        return false;
    }
    beacon = beacon[0] != '\0' ? beacon : NET_BEACON_DEFAULT_SERVER;
    net_client_set_guest_game(&join->service.client, nullptr);   // (none is picked yet)
    bool joining = net_client_join_guest_named(&join->service.client, beacon, link);
    net_client_service_unlock(&join->service);
    if (!joining)
    {
        SDL_Log("Join: the link's room couldn't be joined (beacon \"%s\")", beacon);
        close_connection(app);
        set_status(app, piccolo_text(&app->strings, Str::net_refused_connection));   // (the link was never tried)
        return false;
    }
    SDL_Log("Join: joining a room through %s", beacon);
    link_join_start(&join->join, SDL_GetTicks());
    open_netplay_window(app);
    return true;
}

// JOIN ROOM on a room of GAME ROOMS: JOINING gets its core and game ready.
// Its host isn't asked before both are (app_join_ask).
void app_join_prepare(App* app, const GameRoom* room)
{
    AppJoin* join = &app->join;
    leave_other(app);
    NetGuestNetplayRoom wanted;
    wanted.mode = room->mode;
    wanted.seats = room->seats;
    wanted.core = room->core;
    wanted.game = room->game;
    join->room = *room;
    std::snprintf(join->host, sizeof(join->host), "%s", room->host);
    link_join_prepare(&join->join, &wanted, SDL_GetTicks());
    join->checked_ms = 0;
    join->other_game = false;
    SDL_Log("Join: getting ready for \"%s\"'s room (%s)", room->host, room->core.library_name);
}

// Whether the game that runs is on the room's core.
static bool room_core_runs(const App* app)
{
    const AppJoin* join = &app->join;
    return game_running(app) && app->session.host != nullptr && !join->join.core_path.empty() &&
           std::strcmp(host_fs_file_name(app->session.host->core_path), host_fs_file_name(join->join.core_path.c_str())) == 0;
}

// ...and is the picked game.
static bool room_game_runs(const App* app)
{
    return room_core_runs(app) && app->files.marker_content_path == app->join.join.game_path;
}

// The picked game as its host reads it: the title alone, unless it runs here
// (then what it is, too).
static void say_our_game(App* app)
{
    AppJoin* join = &app->join;
    NetGuestGame game;
    if (!room_game_runs(app) || !netplay_link_game(app->session.host, &game))
    {
        char name[LIBRETRO_PATH_MAX] = {};
        if (!content_archive_game_name(join->join.game_path.c_str(), name, sizeof(name)))
        {
            name[0] = '\0';
        }
        std::snprintf(game.name, sizeof(game.name), "%.*s", static_cast<int>(sizeof(game.name) - 1), name);
    }
    char title[NET_GUEST_MAX_TITLE + 1] = {};
    guest_session_title(game.name, join->room.core.library_name, title);
    net_guest_game_set(&game, game.crc, game.size, title);
    net_client_set_guest_game(&join->service.client, &game);
}

// JOINING's JOIN ROOM on a room of GAME ROOMS: its host is asked, straight
// over the LAN (its address and key id from its ROOM reply) or through the
// beacon that lists it; another device answering there is refused. Accepted,
// the join goes on as a link's; else JOINING says why and may ask again.
static void ask_host(App* app, uint64_t now_ms)
{
    AppJoin* join = &app->join;
    if (!link_join_may_ask(&join->join, now_ms) || !open_connection(app))
    {
        return;
    }
    say_our_game(app);
    bool asking = false;
    if (join->room.place == GameRoomPlace::local)
    {
        asking = net_client_ask_room(&join->service.client, join->room.address, join->room.key_id);
    }
    else
    {
        const char* beacon = settings_get_text(&app->settings, PICCOLO_NET_BEACON);
        NetGuestLink link;
        asking = net_guest_link_from_token(join->room.token, &link) &&
                 net_client_join_public_named(&join->service.client, beacon[0] != '\0' ? beacon : NET_BEACON_DEFAULT_SERVER, &link,
                                              join->room.host_check);
        net_guest_link_wipe(&link);
    }
    net_client_service_unlock(&join->service);
    if (!asking)
    {
        SDL_Log("Join: \"%s\"'s room couldn't be asked", join->room.host);
        close_connection(app);
        set_status(app, piccolo_text(&app->strings, Str::net_refused_connection));
        return;
    }
    SDL_Log("Join: asking \"%s\" to join its room", join->room.host);
    link_join_ask(&join->join, now_ms);
}

// The usable cores installed here, with the build the core downloader
// installed of each. `name`: only those of this library name (nullptr: all).
void app_join_installed_cores(App* app, const char* name, std::vector<LinkJoinInstalled>* installed)
{
    const CoreCatalog* catalog = &app->game.catalog;
    app_scan_cores(app);
    installed->clear();
    for (int32_t i = 0; i < catalog->count; i++)
    {
        const CoreCatalogEntry* entry = &catalog->entries[i];
        char path[LIBRETRO_PATH_MAX] = {};
        if (!entry->info.usable || (name != nullptr && std::strcmp(entry->info.name, name) != 0) ||
            !core_catalog_path(catalog, entry, path, sizeof(path)))
        {
            continue;
        }
        LinkJoinInstalled one;
        one.path = path;
        one.library_name = entry->info.name;
        one.version = entry->info.version;
        one.build = netplay_link_installed_build(catalog->directory, entry->file_name);
        installed->push_back(one);
    }
}

// The browser's join panel (web/page/piccolo-page.js): its Join was the
// player's yes, and app_web.cpp gives the link once the panel's game runs.
// The join goes as app_join_link's, but once the room is known and its core
// is the running game's, that game is ours as it runs: no second JOIN ROOM to
// press, no restart (take_running_game). Else JOINING stays up and says why.
bool app_join_link_running(App* app, const NetGuestLink* link, const char* beacon)
{
    if (!app_join_link(app, link, beacon))
    {
        return false;
    }
    app->join.take_running = true;
    return true;
}

// --- Every loop ---------------------------------------------------------------

static bool rollback_room(const App* app)
{
    return app->join.join.room.mode == NetGuestNetplayMode::rollback;
}

static bool cable_room(const App* app)
{
    return app->join.join.room.mode == NetGuestNetplayMode::link_cable;
}

// A ROLLBACK or a LINK CABLE room.
static bool plays_frames(const App* app)
{
    return guest_session_mode_plays_frames(guest_session_mode_of(app->join.join.room.mode));
}

// The game ran long enough for its core to have said what it can do.
constexpr uint64_t CABLE_KNOWN_FRAMES = 60;

// The running game's core can play the room's way.
static bool core_can(App* app)
{
    if (cable_room(app))
    {
        return app_rollback_cable_offered(app);
    }
    return rollback_room(app) ? app_rollback_offered(app) : app->second.leader.netpacket_given;
}

// The connection's events: connected, the room and our seat, the host's OK,
// refusals and the close.
static void take_events(App* app, uint64_t now_ms)
{
    AppJoin* join = &app->join;
    net_client_service_lock(&join->service);
    NetClientEvent event;
    while (net_client_service_next(&join->service, &event))
    {
        if (event.type == NetClientEventType::ready)
        {
            SDL_Log("Join: connected to \"%s\"", event.host.name);
            if (join->host[0] == '\0')
            {
                std::snprintf(join->host, sizeof(join->host), "%.*s", static_cast<int>(sizeof(join->host) - 1), event.host.name);
            }
            link_join_ready(&join->join, now_ms);
        }
        else if (event.type == NetClientEventType::netplay_room)
        {
            SDL_Log("Join: a %s room for %s %s (build \"%s\"), our seat %u",
                    piccolo_text(&app->strings, netplay_room_wire_mode_name(event.netplay_room.mode)), event.netplay_room.core.library_name,
                    event.netplay_room.core.version, event.netplay_room.core.build,
                    static_cast<unsigned>(event.netplay_seat));
            link_join_room(&join->join, &event.netplay_room, event.netplay_seat, now_ms);
            join->checked_ms = 0;   // looked for at once
        }
        else if (event.type == NetClientEventType::netplay_core_ok)
        {
            link_join_core_ok(&join->join, event.netplay_unverified, now_ms);
            char status[256] = {};
            Str text = event.netplay_unverified ? Str::status_join_unverified : Str::status_join_linked;
            if (plays_frames(app))
            {
                text = event.netplay_unverified ? Str::status_rollback_linked_unverified : Str::status_rollback_linked;
            }
            std::snprintf(status, sizeof(status), piccolo_text(&app->strings, text),
                          static_cast<int>(join->join.seat + 1u));
            set_status(app, status);
            SDL_Log("Join: the host took our core%s: in as number %u", event.netplay_unverified ? " (unverified)" : "",
                    static_cast<unsigned>(join->join.seat + 1u));
        }
        else if (event.type == NetClientEventType::refused)
        {
            SDL_Log("Join: refused (%s)", net_client_refusal_english(event.refusal));
            link_join_closed(&join->join, true, event.refusal, NetGuestBye::none, now_ms);
        }
        else if (event.type == NetClientEventType::closed)
        {
            SDL_Log("Join: the host closed (bye %d%s)", static_cast<int>(event.guest_bye),
                    event.timed_out ? ", it went silent" : "");
            link_join_closed(&join->join, false, NetClientRefusal::none, event.guest_bye, now_ms);
        }
    }
    net_client_service_unlock(&join->service);
}

// The room's core among the installed ones: when the room is known, and again
// every CORE_RECHECK_MS while it is missing or differs and NETPLAY is up.
static void check_core(App* app, uint64_t now_ms)
{
    AppJoin* join = &app->join;
    LinkJoinStep step = join->join.step;
    if (step != LinkJoinStep::preparing && step != LinkJoinStep::choosing)
    {
        return;
    }
    LinkJoinCore core = join->join.core;
    bool again = (core == LinkJoinCore::missing || link_join_core_differs(core)) && app->netplay.window.open;
    bool due = core == LinkJoinCore::unknown || (again && now_ms - join->checked_ms >= CORE_RECHECK_MS);
    if (!due)
    {
        return;
    }
    join->checked_ms = now_ms;
    std::vector<LinkJoinInstalled> installed;
    app_join_installed_cores(app, join->join.room.core.library_name, &installed);
    LinkJoinCore before = join->join.core;
    link_join_check_cores(&join->join, &installed);
    if (join->join.core != before)
    {
        SDL_Log("Join: the room's core here: %d (%s)", static_cast<int>(join->join.core), join->join.core_path.c_str());
    }
}

// The core downloader changed it: looked for at once.
void app_join_check_core_now(App* app)
{
    app->join.checked_ms = 0;
    check_core(app, SDL_GetTicks());
}

// A LINK CABLE room's host's game, looked for while JOINING shows the room:
// the games known here first, then the game folders.
static void follow_host_game(App* app)
{
    AppJoin* join = &app->join;
    const NetGuestGame* wanted = &join->join.room.game;
    if (!cable_room(app) || !link_join_may_pick(&join->join))
    {
        return;   // (what was found stays for the game's start)
    }
    game_finder_update(&join->host_game);
    if (join->host_game.state == GameFinderState::idle || !net_guest_game_same(&join->host_game.wanted, wanted))
    {
        std::vector<std::string> files = {app->files.played_content_path, app_devices_file(app, join->join.game_path.c_str())};
        std::vector<std::string> folders;
        app_rollback_search_folders(app, &folders);
        app_cache_wait(app);   // it may take the game out of an archive into the cache
        game_finder_start(&join->host_game, wanted, &files, &folders, app->session.cache_directory);
    }
    join->join.host_game_here = join->host_game.state == GameFinderState::found;
}

// The game that runs is our game, as if JOIN ROOM had started it: no restart.
static bool join_with_running_game(App* app, uint64_t now_ms)
{
    AppJoin* join = &app->join;
    if (!room_core_runs(app) || !link_join_take_running(&join->join, app->files.marker_content_path.c_str(), now_ms))
    {
        return false;
    }
    join->game_starts = app->files.game_starts;
    app_enter_game(app);   // as a start does (ui_game_started): every menu over the game closes
    SDL_Log("Join: joining with the game that runs (%s)", host_fs_file_name(join->join.game_path.c_str()));
    return true;
}

// The game that runs is the one a ROLLBACK room's host plays: by its file, which is read.
static bool running_is_the_rooms_game(const App* app)
{
    NetGuestGame game;
    return netplay_link_game(app->session.host, &game) && net_guest_game_same(&game, &app->join.join.room.game);
}

// JOINING starts with the game that already runs on the room's core as the one
// picked (Andrés, 2026-12-29); SELECT GAME changes it. A ROLLBACK room takes
// only its own game, so that one is read once per start to tell.
static void offer_running_game(App* app)
{
    AppJoin* join = &app->join;
    if (!link_join_may_pick(&join->join) || !join->join.game_path.empty() || !room_core_runs(app) ||
        join->running_seen == app->files.game_starts)
    {
        return;
    }
    join->running_seen = app->files.game_starts;
    if (rollback_room(app) && !running_is_the_rooms_game(app))
    {
        return;
    }
    link_join_pick_game(&join->join, app->files.marker_content_path.c_str());
}

// Our game starts for the room: the one that runs as it is, or with the room's
// core (its own save); its core is said to the host once it runs (follow_game).
static void start_our_game(App* app, uint64_t now_ms)
{
    AppJoin* join = &app->join;
    if (room_game_runs(app) && join_with_running_game(app, now_ms))
    {
        return;
    }
    if (!link_join_press_join(&join->join, now_ms))
    {
        return;
    }
    request_start(app, join->join.core_path.c_str(), join->join.game_path.c_str());
    join->pressed_starts = app->files.game_starts;
    app->netplay.window.open = false;
    SDL_Log("Join: starting %s with %s", join->join.game_path.c_str(), join->join.core_path.c_str());
}

// The join panel's game (app_join_link_running), once the room is known and
// its core checked: joined with it when it runs on the room's core and, in a
// ROLLBACK room, is its host's game. Asked once; otherwise JOINING shows the
// room as usual and says what is wrong.
static void take_running_game(App* app, uint64_t now_ms)
{
    AppJoin* join = &app->join;
    if (!join->take_running || join->join.step != LinkJoinStep::choosing || join->join.core == LinkJoinCore::unknown)
    {
        return;
    }
    if (cable_room(app) && join->host_game.state == GameFinderState::searching)
    {
        return;   // the host's game may be here
    }
    join->take_running = false;
    if (rollback_room(app) && room_core_runs(app) && !running_is_the_rooms_game(app))
    {
        SDL_Log("Join: the game that runs isn't the host's (\"%s\"): JOINING says so", join->join.room.game.name);
        join->other_game = true;
        return;
    }
    if (!join_with_running_game(app, now_ms))
    {
        SDL_Log("Join: not joined with the game that runs (the room's core or the host's game isn't here): JOINING shows the room");
    }
}

// The game the room's join started (from `starting` on): its core said to
// the host once it runs (our netpacket on the network as our seat's
// client), the host told when it stops. Only JOIN ROOM's own start counts: a game
// that ran before it isn't the room's, and a later start (RELOAD, another
// game) ends the join.
static void follow_game(App* app, uint64_t now_ms)
{
    AppJoin* join = &app->join;
    bool ours = false;
    if (join->join.step == LinkJoinStep::starting && join->join.took_running)
    {
        // The game that ran is ours (join_with_running_game): nothing to wait for.
        if (!room_game_runs(app) || app->files.game_starts != join->game_starts)
        {
            SDL_Log("Join: the game that ran stopped, leaving the room");
            link_join_start_failed(&join->join, now_ms);
            return;
        }
        ours = true;
    }
    else if (join->join.step == LinkJoinStep::starting)
    {
        // Still on its way: the pending start, or SAFE START asking. With
        // neither, the start went through or never happened (SAFE START
        // closed without starting returns before it counts).
        if (app->game.has_pending_start || app->devices.waiting || app->files.safe_start_open)
        {
            return;
        }
        if (app->files.game_starts == join->pressed_starts || !room_game_runs(app))
        {
            SDL_Log("Join: the game didn't start, leaving the room");
            link_join_start_failed(&join->join, now_ms);
            return;
        }
        join->game_starts = app->files.game_starts;
        ours = true;
    }
    else
    {
        ours = room_game_runs(app) && app->files.game_starts == join->game_starts;
    }
    bool can = core_can(app);
    if (join->join.step == LinkJoinStep::starting && ours && cable_room(app) && !can &&
        app->session.host->stats.frames_run < CABLE_KNOWN_FRAMES)
    {
        return;
    }
    LinkJoinGameAction action = link_join_game(&join->join, ours, can, now_ms);
    if (action == LinkJoinGameAction::send_core)
    {
        NetGuestCore core;
        std::string build = netplay_link_installed_build(app->game.cores_directory.c_str(), app->game.running_core_file);
        if (!netplay_link_core(app->session.host, build.c_str(), &core))
        {
            SDL_Log("Join: our core's name or version can't travel: leaving the room");
            tell_stopped(app);
            finish(app, piccolo_text(&app->strings, Str::status_join_no_netpacket));
            return;
        }
        // ROLLBACK plays the host's game: it has to be the same one here.
        if (rollback_room(app) && !running_is_the_rooms_game(app))
        {
            SDL_Log("Join: our game isn't the host's (\"%s\"): leaving the room", join->join.room.game.name);
            tell_stopped(app);
            finish(app, piccolo_text(&app->strings, Str::status_rollback_other_game));
            return;
        }
        // A game is in one room: one of our own ends here, and our core
        // leaves the session it was in (the host's game started over).
        guest_end_for_join(app);
        if (join->netpacket_net)
        {
            app_netplay_off(app, &join->service.link);
            join->netpacket_net = false;
        }
        // The net and the sink first: the host's packets after its OK find them.
        app_second_set_netplay(app, true);   // the local LINK CABLE's consoles stop first
        join->netpacket_net = app_netplay_on(app, &join->service.link, &join->join.room, join->join.seat);
        app_second_set_netplay(app, join->netpacket_net || app->guest.netpacket_net);
        if (!join->netpacket_net)
        {
            SDL_Log("Join: our game can't go on the network: leaving the room");
            tell_stopped(app);
            finish(app, piccolo_text(&app->strings, Str::status_join_start_failed));
            return;
        }
        net_client_service_lock(&join->service);
        net_client_guest_send_core(&join->service.client, &core);
        net_client_service_unlock(&join->service);
        SDL_Log("Join: our game runs: told the host %s %s (build \"%s\")", core.library_name, core.version, core.build);
    }
    else if (action == LinkJoinGameAction::stopped)
    {
        tell_stopped(app);
    }
}

// Once a loop, after net_update: the connection's events, the core check,
// our game, and a join that ended or whose host left.
void app_join_update(App* app)
{
    AppJoin* join = &app->join;
    if (join->join.step == LinkJoinStep::idle)
    {
        return;
    }
    uint64_t now_ms = SDL_GetTicks();
    if (join->service_running)
    {
        take_events(app, now_ms);
    }
    link_join_update(&join->join, now_ms);
    check_core(app, now_ms);
    if (join->join.step == LinkJoinStep::preparing && join->service_running)
    {
        close_connection(app);   // the host didn't take us: JOINING says why, and may ask again
    }
    follow_host_game(app);
    take_running_game(app, now_ms);
    offer_running_game(app);
    if (link_join_go_on(&join->join))
    {
        start_our_game(app, now_ms);   // let in, and everything was ready before asking
    }
    if (join->join.step == LinkJoinStep::starting || link_join_in_game(&join->join))
    {
        follow_game(app, now_ms);
    }
    // ROLLBACK over for a reason of its own (the games drifted apart, no
    // answer...): the seat is given back, and our copy runs on alone.
    if (plays_frames(app) && link_join_in_game(&join->join) && app->rollback.play.step == RollbackPlayStep::ended)
    {
        const char* text = app_rollback_end_text(app);
        if (text != nullptr)
        {
            tell_stopped(app);
            finish(app, text);
            say_not_saved(app);
            return;
        }
    }
    // LOAD GAME closed without a game: JOINING again.
    if (join->picking && !app->settings_state.picker.open)
    {
        join->picking = false;
        open_netplay_window(app);
    }
    if (join->join.step == LinkJoinStep::host_left && join->service_running)
    {
        // The game runs on alone (Andrés, 2026-12-28), off the network.
        SDL_Log("Join: the host left, the game runs on alone");
        close_connection(app);
        char left[256] = {};
        std::snprintf(left, sizeof(left), piccolo_text(&app->strings, Str::status_join_host_left), join->host);
        set_status(app, left);
        say_not_saved(app);
    }
    if (join->join.step == LinkJoinStep::ended)
    {
        SDL_Log("Join: over (%d)", static_cast<int>(join->join.end));
        finish(app, end_text(app, &join->join));
        say_not_saved(app);   // (the host removed us from a ROLLBACK room: the game runs on alone)
    }
}

// The game ends (app_game_ending): if it is the room's, the host is told
// and our netpacket comes off the network before its core goes. The join
// itself ends at the next update.
void app_join_game_ending(App* app)
{
    AppJoin* join = &app->join;
    if (!link_join_in_game(&join->join))
    {
        return;   // (JOIN ROOM's own start ends the game before it: still starting)
    }
    tell_stopped(app);
    close_connection(app);
}

// Quitting: the connection closed (the game's end already told the host).
void app_join_shutdown(App* app)
{
    close_connection(app);
    game_finder_stop(&app->join.host_game);
}

// --- JOINING's buttons and LEAVE ROOM ----------------------------------------

// SELECT GAME: LOAD GAME with the room's core, which can't change; JOINING
// comes back when it closes (app_join_picked, or app_join_update without a game).
// `host_game`: the file of a LINK CABLE room's HOST'S GAME.
void app_join_pick_game(App* app, bool host_game)
{
    AppJoin* join = &app->join;
    if (!link_join_may_pick(&join->join))
    {
        return;
    }
    if (!app_open_locked_picker(app, "", join->join.core_path.c_str(), piccolo_text(&app->strings, Str::guests_title)))
    {
        SDL_Log("Join: the room's core isn't in the catalog any more");
        join->join.core = LinkJoinCore::unknown;   // looked for again
        return;
    }
    join->picking = true;
    join->picking_host_game = host_game;
    app->netplay.window.open = false;   // LOAD GAME takes its place
}

void app_join_press(App* app)
{
    uint64_t now_ms = SDL_GetTicks();
    if (app->join.join.step == LinkJoinStep::preparing)
    {
        ask_host(app, now_ms);
        return;
    }
    if (link_join_may_join(&app->join.join))
    {
        start_our_game(app, now_ms);
    }
}

// CANCEL, or NETPLAY closed: the join ends, unless its game is starting (NETPLAY
// closes for that) or runs.
void app_join_cancel(App* app)
{
    LinkJoinStep step = app->join.join.step;
    if (step == LinkJoinStep::preparing)
    {
        finish(app, nullptr);   // its host never knew: nothing to say
    }
    else if (step != LinkJoinStep::starting)
    {
        link_join_cancel(&app->join.join, SDL_GetTicks());   // (ended: app_join_update finishes it)
    }
}

// LEAVE ROOM: the host is told, and our game runs on alone.
void app_join_leave(App* app)
{
    if (!link_join_in_game(&app->join.join))
    {
        return;
    }
    SDL_Log("Join: leaving the room, the game runs on alone");
    tell_stopped(app);
    finish(app, piccolo_text(&app->strings, Str::status_join_left_playing));
    say_not_saved(app);
}

// A ROLLBACK room takes only its host's game: told apart here, before the host
// is asked. The file is read as the core gets it (out of its archive).
static bool picked_the_rooms_game(const App* app, const char* content_path)
{
    if (!rollback_room(app))
    {
        return true;
    }
    std::string path;
    NetGuestGame game;
    return content_archive_resolve(app_devices_file(app, content_path).c_str(), app->session.cache_directory, &path) &&
           netplay_link_file_game(path.c_str(), "", &game) && net_guest_game_same(&game, &app->join.join.room.game);
}

// HOST'S GAME by hand: only the very same file will do.
static void picked_host_game(App* app, const char* content_path)
{
    AppJoin* join = &app->join;
    const NetGuestGame* wanted = &join->join.room.game;
    std::string path;
    app_cache_wait(app);   // (as above)
    bool same = game_finder_check(content_path, wanted, app->session.cache_directory, &path);
    if (same)
    {
        game_finder_set_found(&join->host_game, wanted, path.c_str());
    }
    join->other_host_game = !same;
}

// LOAD GAME's pick while it was open for SELECT GAME: the game is the join's,
// JOINING comes back. False when LOAD GAME wasn't for that.
bool app_join_picked(App* app, const FilePickerChoice* picked)
{
    AppJoin* join = &app->join;
    if (!join->picking)
    {
        return false;
    }
    join->picking = false;
    if (picked->content_path[0] != '\0' && join->picking_host_game)
    {
        picked_host_game(app, picked->content_path);
    }
    else if (picked->content_path[0] != '\0')
    {
        if (join->host_game.state == GameFinderState::missing)
        {
            game_finder_stop(&join->host_game);   // (the one picked may be it: looked for again)
        }
        join->other_game = !picked_the_rooms_game(app, picked->content_path);
        link_join_pick_game(&join->join, join->other_game ? "" : picked->content_path);
    }
    open_netplay_window(app);
    return true;
}

// --- piccolo:// links ------------------------------------------------------

// piccolo:// links (app_links.h; Andrés, 2026-11-22): the window comes forward
// and a guest link opens. Any other says it isn't known.
void app_join_handle_links(App* app)
{
    std::string link;
    while (app_links_next(&app->links, &link))
    {
        SDL_RaiseWindow(app->shell.window);
        // A guest link (piccolo://join/..., or the beacon's https:// one):
        // piccolo joins it (Andrés, 2026-12-28): NETPLAY opens on JOINING;
        // a STREAM room says so there. Joining needs no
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
        // A join link that didn't parse may still hold a token: of
        // piccolo://join only its scheme and host are shown and logged, of any
        // other (the beacon's https:// one too) what comes before the query /
        // fragment, at a sane length.
        std::string shown = link;
        if (link.compare(0, 14, "piccolo://join") == 0)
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
        std::string text = std::string(piccolo_text(&app->strings, Str::status_link_unknown)) + " " + shown;
        set_status(app, text.c_str());
    }
}

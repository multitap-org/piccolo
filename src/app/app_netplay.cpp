// TOOLS > NETPLAY, the app's part (app_netplay.h).

#include "app_netplay.h"

#include "app.h"

#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "core_updater.h"
#include "host_fs.h"
#include "net_client.h"
#include "piccolo_settings.h"
#include "platform.h"
#include "settings.h"

#include "app_game.h"
#include "app_guest.h"
#include "app_join.h"
#include "app_net.h"
#include "app_settings.h"
#include "app_ui_modes.h"

// The lists' rows are gathered this often: a reply or a ping shows soon enough.
constexpr uint64_t ROWS_MS = 200;
// The local network couldn't be asked (no socket): tried again after this.
constexpr uint64_t LAN_RETRY_MS = 5000;

// The running game's core, as the rooms name theirs; "" none.
static const char* running_core(const App* app)
{
    const LibretroHost* host = game_running(app) ? app->session.host : nullptr;
    return host != nullptr && host->system_info.library_name != nullptr ? host->system_info.library_name : "";
}

static NetplayView view_now(const App* app)
{
    return netplay_view(&app->guest.session, app->join.join.step);
}

// Phones, TVs and consoles: pages of the one panel. (The browser's page draws its own.)
static bool on_panel(const App* app)
{
    return app->phone_ui && !PICCOLO_BROWSER;
}

// It opens with FILTER on the running game, and that game ready for CREATE
// ROOM (guest_prepare). On `page` in the one panel (none: the one for what
// this device is doing); the window has no pages.
void app_open_netplay(App* app, NetplayPage page)
{
    NetplayWindow* window = &app->netplay.window;
    bool was_open = window->open;
    guest_prepare(app);
    netplay_window_open(window, game_running(app) ? app->guest.session.title : "", running_core(app));
    if (!was_open)
    {
        window->panel.on = on_panel(app);
        netplay_panel_open(&window->panel, page);
    }
    else if (page != NetplayPage::none)
    {
        netplay_panel_show(&window->panel, page);
    }
    netplay_panel_follow(&window->panel, view_now(app), game_running(app));
}

void open_netplay_window(App* app)
{
    app_open_netplay(app, NetplayPage::none);
}

// It is open as pages of the one panel.
bool app_netplay_panel_up(const App* app)
{
    return app->netplay.window.open && app->netplay.window.panel.on;
}

// --- GAME ROOMS -------------------------------------------------------------

// The lists need EXPERIMENTAL FEATURES > NETPLAY, and a browser has no local
// network to ask (it joins by a link).
bool netplay_lists_offered(const App* app)
{
    return !PICCOLO_BROWSER && settings_get_bool(&app->settings, PICCOLO_EXPERIMENTAL_NETPLAY);
}

static void stop_lists(App* app)
{
    AppNetplay* netplay = &app->netplay;
    if (netplay->lan.running)
    {
        lan_rooms_stop(&netplay->lan);
    }
    public_rooms_stop(&netplay->public_rooms);
    netplay->rooms.clear();
    netplay->rows_ms = 0;
}

// The beacon's list goes with INTERNET DISCOVERY and BEACON SERVER, also when
// they change while it shows.
static void follow_public_list(App* app)
{
    PublicRooms* rooms = &app->netplay.public_rooms;
    const char* beacon = net_internet_now(app) ? guest_beacon_host(app) : "";
    if (rooms->running && rooms->beacon != beacon)
    {
        public_rooms_stop(rooms);
    }
    if (!rooms->running && beacon[0] != '\0')
    {
        public_rooms_start(rooms, beacon, app->net.identity.public_key, app->paths.cache.c_str());
    }
    public_rooms_update(rooms, net_seconds());
}

static void gather_rows(AppNetplay* netplay)
{
    netplay->rooms.clear();
    game_rooms_add_local(&netplay->lan.list, &netplay->rooms);
    PublicRooms* listed = &netplay->public_rooms;
    if (listed->running)
    {
        if (listed->ping_lock != nullptr)
        {
            SDL_LockMutex(listed->ping_lock);
        }
        game_rooms_add_public(&listed->list, listed->pings, &netplay->rooms);
        if (listed->ping_lock != nullptr)
        {
            SDL_UnlockMutex(listed->ping_lock);
        }
    }
    game_rooms_check(&netplay->rooms, &netplay->installed);
}

// The lists are asked for only while they are on screen.
static void follow_lists(App* app)
{
    AppNetplay* netplay = &app->netplay;
    const NetplayWindow* window = &netplay->window;
    bool listed = window->panel.on ? netplay_panel_lists_rooms(&window->panel) : window->rooms_open;
    bool shown = window->open && listed && view_now(app) == NetplayView::looking && netplay_lists_offered(app);
    if (!shown)
    {
        stop_lists(app);
        return;
    }
    uint64_t now_ms = SDL_GetTicks();
    if (!app->net.has_identity && now_ms < netplay->lan_retry_ms)
    {
        return;
    }
    if (!net_prepare(app))
    {
        netplay->lan_retry_ms = now_ms + LAN_RETRY_MS;   // (an unreadable key: not read again, and logged, every frame)
        return;
    }
    if (netplay->rows_ms == 0)   // they just came on screen
    {
        app_join_installed_cores(app, nullptr, &netplay->installed);
    }
    if (!netplay->lan.running && now_ms >= netplay->lan_retry_ms && !lan_rooms_start(&netplay->lan, app->net.identity.public_key))
    {
        netplay->lan_retry_ms = now_ms + LAN_RETRY_MS;
    }
    lan_rooms_update(&netplay->lan, net_seconds());
    follow_public_list(app);
    if (netplay->rows_ms == 0 || now_ms - netplay->rows_ms >= ROWS_MS)
    {
        netplay->rows_ms = now_ms;
        gather_rows(netplay);
    }
}

static void refresh_lists(App* app)
{
    AppNetplay* netplay = &app->netplay;
    if (netplay->rows_ms == 0)
    {
        return;   // not on screen
    }
    app_join_installed_cores(app, nullptr, &netplay->installed);   // (one may have been installed meanwhile)
    lan_rooms_refresh(&netplay->lan);
    public_rooms_refresh(&netplay->public_rooms);
}

// --- JOINING's core ---------------------------------------------------------

// Two names of a core are the same but for case, spaces and signs: its library
// says "DOSBox-pure" and the downloader "DOSBox Pure".
static bool same_core_name(const char* a, const char* b)
{
    while (true)
    {
        while (*a != '\0' && !SDL_isalnum(static_cast<unsigned char>(*a)))
        {
            a++;
        }
        while (*b != '\0' && !SDL_isalnum(static_cast<unsigned char>(*b)))
        {
            b++;
        }
        if (*a == '\0' || *b == '\0')
        {
            return *a == *b;
        }
        if (SDL_tolower(static_cast<unsigned char>(*a)) != SDL_tolower(static_cast<unsigned char>(*b)))
        {
            return false;
        }
        a++;
        b++;
    }
}

static bool core_installed_as(const CoreCatalog* catalog, const char* file, const char* name)
{
    for (int32_t i = 0; i < catalog->count; i++)
    {
        if (std::strcmp(catalog->entries[i].file_name, file) == 0 && std::strcmp(catalog->entries[i].info.name, name) == 0)
        {
            return true;
        }
    }
    return false;
}

// The downloader's entry for the room's core: the host's very build, else the
// file it is installed as here, else by its name; -1: it doesn't have it.
static int32_t core_entry(const App* app)
{
    const std::vector<CoreIndexEntry>* entries = &app->settings_state.core_updater.index.entries;
    const NetGuestCore* core = &app->join.join.room.core;
    int32_t by_file = -1;
    int32_t by_name = -1;
    for (size_t i = 0; i < entries->size(); i++)
    {
        const CoreIndexEntry* entry = &(*entries)[i];
        if (core->build[0] != '\0' && entry->build == core->build)
        {
            return static_cast<int32_t>(i);
        }
        if (by_file < 0 && core_installed_as(&app->game.catalog, entry->file.c_str(), core->library_name))
        {
            by_file = static_cast<int32_t>(i);
        }
        if (by_name < 0 && same_core_name(entry->name.c_str(), core->library_name))
        {
            by_name = static_cast<int32_t>(i);
        }
    }
    return by_file >= 0 ? by_file : by_name;
}

static bool room_core_wanting(const App* app)
{
    LinkJoinCore core = app->join.join.core;
    return core == LinkJoinCore::missing || link_join_core_differs(core);
}

static void ask_for_core_list(App* app)
{
    app->netplay.core_get = NetplayCoreGet::asked;
    core_updater_prepare(app);
    core_updater_refresh(&app->settings_state.core_updater);
}

// Once a loop while JOINING shows: the downloader's list is asked for when the
// room's core isn't here, and what it installs is looked at right away. CANCEL
// stops an install that JOINING started.
static void follow_core(App* app)
{
    AppNetplay* netplay = &app->netplay;
    CoreUpdater* updater = &app->settings_state.core_updater;
    if (view_now(app) != NetplayView::joining)
    {
        if (netplay->core_get == NetplayCoreGet::installing)
        {
            core_updater_cancel(updater);
        }
        netplay->core_get = NetplayCoreGet::idle;
        return;
    }
    if (netplay->core_get == NetplayCoreGet::installing && updater->state == CoreUpdaterState::idle)
    {
        netplay->core_get = updater->message_is_error ? NetplayCoreGet::failed : NetplayCoreGet::asked;
        SDL_Log("Join: the room's core: %s", updater->message.c_str());
        app_join_check_core_now(app);
    }
    bool list_failed = updater->state == CoreUpdaterState::idle && updater->message_is_error && updater->index.entries.empty();
    if (netplay->core_get == NetplayCoreGet::asked && list_failed)
    {
        netplay->core_get = NetplayCoreGet::failed;
    }
    if (netplay->core_get == NetplayCoreGet::idle && room_core_wanting(app) && core_updater_available() &&
        updater->state == CoreUpdaterState::idle)
    {
        ask_for_core_list(app);
    }
}

static bool our_build_is_newest(const CoreUpdater* updater, const CoreIndexEntry* entry)
{
    std::string ours = core_updater_installed_build(updater, entry->file.c_str());
    return !ours.empty() && ours == entry->build;
}

static NetplayCoreStep core_step(App* app, float* progress)
{
    CoreUpdater* updater = &app->settings_state.core_updater;
    switch (app->join.join.core)
    {
    case LinkJoinCore::unknown:
        return NetplayCoreStep::checking;
    case LinkJoinCore::same_build:
        return NetplayCoreStep::ready;
    case LinkJoinCore::unverified:
        return NetplayCoreStep::unverified;
    case LinkJoinCore::missing:
    case LinkJoinCore::other_version:
    case LinkJoinCore::other_build:
        break;
    }
    // One that differs can be used as it is, whatever the downloader says.
    bool differs = link_join_core_differs(app->join.join.core);
    NetplayCoreStep not_offered = differs ? NetplayCoreStep::different : NetplayCoreStep::not_offered;
    if (!core_updater_available())
    {
        return not_offered;
    }
    if (app->netplay.core_get == NetplayCoreGet::installing)
    {
        int64_t received = 0;
        int64_t total = 0;
        core_updater_progress(updater, &received, &total);
        *progress = total > 0 ? static_cast<float>(received) / static_cast<float>(total) : 0.0f;
        return NetplayCoreStep::downloading;
    }
    if (app->netplay.core_get == NetplayCoreGet::idle || updater->state != CoreUpdaterState::idle)
    {
        // (its list is on its way, or CORE MANAGER is busy)
        return differs ? NetplayCoreStep::different : NetplayCoreStep::checking;
    }
    if (app->netplay.core_get == NetplayCoreGet::failed)
    {
        // Without the list there is no telling if there is an update.
        return differs && updater->index.entries.empty() ? NetplayCoreStep::different : NetplayCoreStep::failed;
    }
    int32_t index = core_entry(app);
    if (index < 0 || (updater->free_only && !updater->index.entries[static_cast<size_t>(index)].free))
    {
        return not_offered;
    }
    const CoreIndexEntry* entry = &updater->index.entries[static_cast<size_t>(index)];
    if (app->join.join.core == LinkJoinCore::missing)
    {
        return NetplayCoreStep::missing;
    }
    if (our_build_is_newest(updater, entry))
    {
        return NetplayCoreStep::host_outdated;
    }
    return game_running(app) && entry->file == app->game.running_core_file ? NetplayCoreStep::running : NetplayCoreStep::outdated;
}

// INSTALL or UPDATE: only when pressed (Andrés, 2026-12-29).
static void get_core(App* app)
{
    float progress = 0.0f;
    NetplayCoreStep step = core_step(app, &progress);
    if (step != NetplayCoreStep::missing && step != NetplayCoreStep::outdated && step != NetplayCoreStep::failed)
    {
        return;
    }
    if (app->settings_state.core_updater.index.entries.empty())
    {
        ask_for_core_list(app);   // it was the list that didn't come
        return;
    }
    bool started = core_updater_install(&app->settings_state.core_updater, core_entry(app), app->game.running_core_file);
    app->netplay.core_get = started ? NetplayCoreGet::installing : NetplayCoreGet::failed;
}

// --- Every loop -------------------------------------------------------------

// The one panel: the page goes with what this device is doing, and the QUICK
// MENU's NETPLAY tab opens on the room that is up. Only as the tab comes up:
// ◀ goes from the room to the tab.
static void follow_panel(App* app)
{
    AppNetplay* netplay = &app->netplay;
    NetplayView view = view_now(app);
    bool on_tab = on_panel(app) && ui_is_open(&app->ui, UiLayer::quick_menu) && app->modes.quick_menu.page == QuickMenuPage::remote;
    bool in_room = view == NetplayView::hosting || view == NetplayView::guest;
    if (on_tab && !netplay->tab_seen && in_room && quick_menu_up(app))
    {
        app_open_netplay(app, NetplayPage::none);
    }
    netplay->tab_seen = on_tab;
    if (app_netplay_panel_up(app))
    {
        netplay_panel_follow(&netplay->window.panel, view, game_running(app));
    }
}

// Before the UI (after app_join_update).
void app_netplay_update(App* app)
{
    follow_panel(app);
    follow_lists(app);
    follow_core(app);
}

void app_netplay_shutdown(App* app)
{
    stop_lists(app);
    public_rooms_shutdown(&app->netplay.public_rooms);
}

// --- The window -------------------------------------------------------------

static NetplayHostGame host_game(const App* app)
{
    if (app->join.join.room.mode != NetGuestNetplayMode::link_cable)
    {
        return NetplayHostGame::not_needed;
    }
    if (app->join.join.host_game_here)
    {
        return NetplayHostGame::here;
    }
    if (!link_join_core_usable(app->join.join.core))
    {
        return NetplayHostGame::core_first;
    }
    return app->join.host_game.state == GameFinderState::missing ? NetplayHostGame::missing : NetplayHostGame::looking;
}

static void fill_join(App* app, NetplayJoinState* state)
{
    const LinkJoin* join = &app->join.join;
    uint64_t now_ms = SDL_GetTicks();
    state->step = join->step;
    std::snprintf(state->host, sizeof(state->host), "%s", app->join.host);
    state->room = join->room;
    state->room_known = join->room.core.library_name[0] != '\0';
    state->seats_free = join->prepared ? app->join.room.seats_free : 0u;
    state->core = core_step(app, &state->progress);
    state->core_here = link_join_core_differs(join->core);
    if (!join->game_path.empty())
    {
        std::snprintf(state->game, sizeof(state->game), "%s", host_fs_file_name(join->game_path.c_str()));
    }
    state->other_game = app->join.other_game && join->game_path.empty();
    state->host_game = host_game(app);
    state->other_host_game = app->join.other_host_game;
    state->may_pick = link_join_may_pick(join);
    state->may_join = state->core != NetplayCoreStep::downloading &&
                      (link_join_may_ask(join, now_ms) || link_join_may_join(join));
    state->asking = join->asking;
    if (join->asking)
    {
        double left = NET_ACCESS_ASK_SECONDS - static_cast<double>(now_ms - join->step_ms) / 1000.0;
        state->seconds_left = left > 0.0 ? static_cast<uint32_t>(left) + 1u : 0u;
    }
    state->refusal = join->refusal;
    state->again_seconds = link_join_again_seconds(join, now_ms);
}

static void fill_guest(App* app, NetplayWindowState* state)
{
    AppJoin* join = &app->join;
    NetplayGuestState* guest = &state->guest;
    std::snprintf(guest->host, sizeof(guest->host), "%s", join->host);
    guest->room = join->join.room;
    guest->seat = join->join.seat;
    if (guest->room.game.name[0] == '\0')
    {
        std::snprintf(guest->room.game.name, sizeof(guest->room.game.name), "%s", join->room.game.name);
    }
    if (join->service_running)
    {
        net_client_service_lock(&join->service);
        guest->players = join->service.client.netplay_players;
        NetLinkStats stats;
        guest->ping_known = net_client_stats(&join->service.client, &stats);
        guest->round_trip_ms = stats.round_trip_ms;
        net_client_service_unlock(&join->service);
    }
    state->room.players = guest->room.mode == NetGuestNetplayMode::rollback;   // (their seats' names)
}

// The QUICK MENU's tabs up the strip while it is under NETPLAY, with its tab lit; without a game, TOOLS at the foot.
static void fill_panel(const App* app, NetplayWindowState* state)
{
    app_panel_strip(app, &state->strip);
    for (uint32_t i = 0; i < state->strip.count; i++)
    {
        state->strip.tabs[i].open = state->strip.tabs[i].page == static_cast<int32_t>(QuickMenuPage::remote);
    }
    state->level = state->strip.count > 0 ? PanelLevel::none : PanelLevel::tools;
    state->panel_was_up = app->modes.panel_last != PanelLevel::none;
}

void app_netplay_fill(App* app, NetplayWindowState* state)
{
    if (app->netplay.window.panel.on)
    {
        fill_panel(app, state);
    }
    state->strings = &app->strings;
    state->view = view_now(app);
    state->rooms_offered = netplay_lists_offered(app);
    state->browser = PICCOLO_BROWSER;
    state->internet = net_internet_now(app);
    state->public_loaded = app->netplay.public_rooms.list.loaded;
    state->public_failed = app->netplay.public_rooms.list.failed;
    state->rooms = &app->netplay.rooms;
    state->running_game = game_running(app) ? app->guest.session.title : "";
    state->running_core = running_core(app);
    state->session = &app->guest.session;
    netplay_room_fill(app, &state->room);
    if (state->view == NetplayView::joining)
    {
        fill_join(app, &state->join);
    }
    else if (state->view == NetplayView::guest)
    {
        fill_guest(app, state);
    }
}

// The room that is up, ours or joined: its MODE and its name, "YOUR ROOM". `*mode` stays as it is without one.
void app_netplay_room_name(const App* app, const char** mode, char* out, size_t out_size)
{
    NetplayView view = view_now(app);
    if (view == NetplayView::hosting)
    {
        *mode = piccolo_text(&app->strings, netplay_room_mode_name(app->guest.session.live_mode));
        std::snprintf(out, out_size, "%s", piccolo_text(&app->strings, Str::guests_your_room));
    }
    else if (view == NetplayView::guest)
    {
        *mode = piccolo_text(&app->strings, netplay_room_wire_mode_name(app->join.join.room.mode));
        bool known = app->join.host[0] != '\0';
        std::snprintf(out, out_size, known ? piccolo_text(&app->strings, Str::guest_room_title) : "%s",
                      known ? app->join.host : piccolo_text(&app->strings, Str::guests_room));
    }
}

// Where the player of `seat` (0: the host) is shown on the device of `own`:
// ROLLBACK's seats are the game's ports; in the other modes each plays their
// own console, so the others come after ours.
static uint32_t port_of_seat(NetGuestNetplayMode mode, uint32_t own, uint32_t seat)
{
    return mode == NetGuestNetplayMode::rollback || seat > own ? seat : seat + 1;
}

static void show_player(App* app, uint32_t port, const char* name, const NetLinkStats* stats, SessionWidgetPeople* people)
{
    const char* shown = name[0] != '\0' ? name : "?";
    ports_widget_set_player(&app->input_state.ports_widget, port, shown, stats != nullptr, stats != nullptr ? stats->round_trip_ms : 0);
    session_widget_add_player(people, port, shown);
    people->guests = true;
}

// Who else plays in the netplay room, hosted or joined, on their ports: PORT
// MANAGER's and, with the names, SHOW PLAYERS's (added to `people`). And ours:
// with ROLLBACK the guest is player 2 of the game, so it plays on port 2
// (Andrés, 2026-12-30). Every frame, before the router's.
void app_netplay_follow_players(App* app, SessionWidgetPeople* people)
{
    input_ports_only(&app->input, rollback_play_port(&app->rollback.play));
    for (uint32_t port = 0; port < INPUT_PORT_COUNT; port++)
    {
        ports_widget_set_player(&app->input_state.ports_widget, port, "", false, 0);
    }
    const GuestSession* session = &app->guest.session;
    AppJoin* join = &app->join;
    if (app->net.running && session->live && session->netplay)
    {
        NetGuestNetplayMode mode =
            session->live_mode == GuestSessionMode::rollback ? NetGuestNetplayMode::rollback : NetGuestNetplayMode::link;
        const NetAccess* access = &app->net_service.access;
        net_service_lock(&app->net_service);
        for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
        {
            const NetAccessPeer* guest = net_access_guest(access, peer);
            if (guest == nullptr || !net_access_guest_netplay_ready(access, peer))
            {
                continue;
            }
            NetLinkStats stats;
            bool known = net_access_peer_stats(access, peer, &stats);
            show_player(app, port_of_seat(mode, 0, net_access_guest_netplay_seat(access, peer)), guest->guest_name,
                        known ? &stats : nullptr, people);
        }
        net_service_unlock(&app->net_service);
    }
    else if (join->service_running && join->join.step == LinkJoinStep::playing)
    {
        net_client_service_lock(&join->service);
        const NetGuestPlayers* players = &join->service.client.netplay_players;
        NetLinkStats stats;
        bool known = net_client_stats(&join->service.client, &stats);
        for (uint32_t i = 0; i < players->count; i++)
        {
            const NetGuestPlayer* player = &players->players[i];
            if (!player->ready || player->seat == join->join.seat)
            {
                continue;
            }
            bool host = player->seat == NET_GUEST_NETPLAY_HOST;
            const char* name = host && join->host[0] != '\0' ? join->host : player->name;
            show_player(app, port_of_seat(join->join.room.mode, join->join.seat, player->seat), name,
                        host && known ? &stats : nullptr, people);
        }
        net_client_service_unlock(&join->service);
    }
}

void app_netplay_apply(App* app, const NetplayWindowAction* action)
{
    bool panel = app->netplay.window.panel.on;
    guest_apply(app, &action->hosted);
    switch (action->press)
    {
    case NetplayWindowPress::refresh:
        refresh_lists(app);
        break;
    case NetplayWindowPress::pick_room:
        app_join_prepare(app, &action->room);
        break;
    case NetplayWindowPress::get_core:
        get_core(app);
        break;
    case NetplayWindowPress::pick_game:
        app_join_pick_game(app, false);
        break;
    case NetplayWindowPress::pick_host_game:
        app_join_pick_game(app, true);
        break;
    case NetplayWindowPress::join:
        app_join_press(app);
        break;
    case NetplayWindowPress::cancel:
        app_join_cancel(app);
        break;
    case NetplayWindowPress::leave:
        app_join_leave(app);
        break;
    case NetplayWindowPress::closed:
        if (panel)
        {
            app_panel_close_all(app);   // (the panel's X: every level of it)
            break;
        }
        app_netplay_closed(app);
        break;
    case NetplayWindowPress::back:
        ui_do_back(app);   // one step back, as B's tap
        break;
    case NetplayWindowPress::none:
        break;
    }
    if (panel)
    {
        app_panel_switch(app, action->foot);
        app_panel_quick_page(app, action->level_tab);
    }
}

// The X, or BACK: a join that isn't in its room yet is left, a room stays open.
void app_netplay_closed(App* app)
{
    app->netplay.window.open = false;
    app_join_cancel(app);
}

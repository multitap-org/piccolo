// The network service: starting and stopping it, and the loop that follows
// its events (devices arriving and leaving, pairing, what they ask to load).

#include "app_net.h"

#include "app.h"

#include <cstddef>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "guest_card.h"
#include "headless.h"
#include "net_access.h"
#include "net_guest.h"
#include "net_service.h"
#include "net_session.h"
#include "net_share_folders.h"
#include "net_share_link.h"
#include "net_speed.h"
#include "net_trust.h"
#include "pair_window.h"
#include "pairing.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "settings.h"

#include "app_game.h"
#include "app_guest.h"
#include "app_net_remote.h"
#include "app_share.h"

// --- Starting and stopping --------------------------------------------------

// The listener, when SETTINGS has it on. Started at launch and restarted
// when ALLOW CONNECTIONS or PORT change (net_update).
// The network library and this device's key (made once, kept in the
// settings folder): for the listener and for FILE MANAGER's connection alike.
bool net_prepare(App* app)
{
    if (app->paths.settings.empty())
    {
        return false;   // nowhere to keep the device key: networking stays off
    }
    if (!app->net.ready)
    {
        app->net.ready = net_init();
        if (!app->net.ready)
        {
            return false;
        }
    }
    if (!app->net.has_identity)
    {
        // A key file that is there but can't be read (permissions) is not a
        // missing one: networking stays off and SETTINGS > NETWORK says why
        // (a new key would undo every pairing). One read of the file gives
        // both: the identity, and the paired list with the list from before
        // 2026-11-25 merged once (multitap-net's net_identity_open).
        std::string devices_path;
        NetIdentityLoad opened = net_identity_open(app->paths.settings.c_str(), &app->net.identity, &devices_path);
        app->net.identity_unreadable = opened == NetIdentityLoad::unreadable;
        app->net.has_identity = opened == NetIdentityLoad::loaded || opened == NetIdentityLoad::created;
        if (!app->net.has_identity)
        {
            return false;
        }
        net_key_fingerprint(app->net.identity.public_key, app->net.fingerprint, sizeof(app->net.fingerprint));
        SDL_Log("Network: this device is %s", app->net.fingerprint);
    }
    return true;
}

static void net_start(App* app)
{
    // Any failure below is remembered with the port it was tried on, so it
    // isn't retried every frame (net_update).
    app->net.port = static_cast<uint16_t>(settings_get_int(&app->settings, PICCOLO_NET_PORT));
    app->net.listen_failed = true;
    if (!net_prepare(app))
    {
        return;
    }
    app->net_service.access = NetAccess{};
    net_games_init(&app->net.games);
    if (!app->net.net_remote_ready)
    {
        app->net.net_remote_ready = net_remote_init(&app->net.net_remote, &app->settings);
    }
    std::string devices_path = app->paths.settings + "/" + NET_DEVICES_FILE;
    app->net_service.discovery_port = NET_DISCOVERY_PORT;   // the same on every device, shared (net_host.h)
    if (!net_service_start(&app->net_service, app->net.port, net_device_info(app), &app->net.identity,
                           devices_path.c_str()))
    {
        return;
    }
    app->net.listen_failed = false;
    app->net.discovery_failed = app->net_service.discovery_failed;
    app->net.running = true;
    app->net.beacon_applied.clear();   // a new service: net_update hands it the beacon again
    app->net.share_set = false;        // and its shared folders
}

// What a peer slot keeps in App: gone with the device (`closed`, net_stop), and
// cleared again when a new one takes the slot (a lost `closed` leaves it behind).
// Only plain state: what needs the lock or the network stays with the caller.
static void net_peer_forget(App* app, uint32_t peer)
{
    if (peer >= NET_MAX_PEERS)
    {
        return;
    }
    if (app->remote.speed_sender.peer == peer)
    {
        app->remote.speed_sender.active = false;   // its test ends with it
        app->remote.speed_reporting = false;
    }
    if (app->remote.speed_receiver.peer == peer)
    {
        app->remote.speed_receiver.active = false;
    }
    app->remote.stream_tuning_set[peer] = false;   // what it asked for
    app->remote.fast_forward[peer] = false;    // a dropped device doesn't keep it held
    app->remote.slow_motion[peer] = false;
    app->remote.peer_language[peer][0] = '\0';
    app->remote.user_name[peer][0] = '\0';
    app->remote.devices_wanted[peer] = false;
    app->remote.headless_asked[peer] = false;
    app->remote.headless_pad_ms[peer] = 0;
    app->remote.console_offer_sent[peer] = 0;
    app->guest.name[peer][0] = '\0';
    if (app->net.load_waiting && app->net.load_peer == peer)
    {
        app->net.load_waiting = false;   // the game still starts; nobody to tell
    }
    input_net_peer_gone(&app->net.input_net, &app->input, peer);
}

static void net_stop(App* app)
{
    if (app->net.running)
    {
        net_service_lock(&app->net_service);
        guest_end(app, &app->net_service.access);   // guests told before the network goes
        net_service_unlock(&app->net_service);
        for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
        {
            net_peer_forget(app, peer);   // their pads are unplugged, their state dropped
        }
        // net_update stops looking at these once the network is off.
        app->remote.streaming = false;
        app->session.capture_audio = false;
        app->remote.stream_tuning_on = false;
        net_service_stop(&app->net_service);
        app->net.running = false;
        // A pairing request (it pauses the game) or our code's wait can't be
        // answered any more, and a restarted listener numbers its peers anew.
        pairing_network_stopped(&app->pair.pairing);
    }
}

void net_shutdown_all(App* app)
{
    net_share_link_stop(&app->share.link);
    net_stop(app);
    guest_card_finish(&app->guest.session.card);
    guest_seats_finish(&app->guest.session.seats_upload);
    net_keypair_wipe(&app->net.identity);
    if (app->net.ready)
    {
        net_shutdown();
        app->net.ready = false;
    }
}

void net_regenerate_identity(App* app)
{
    if (app->paths.settings.empty())
    {
        return;
    }
    net_share_link_stop(&app->share.link);
    net_stop(app);
    app->net.listen_failed = false;   // net_update starts it again, with the new key
    std::string path = app->paths.settings + "/" + NET_IDENTITY_FILE;
    std::string aside = path + ".old";
    SDL_RemovePath(aside.c_str());   // (the one kept aside before, if any)
    if (!SDL_RenamePath(path.c_str(), aside.c_str()))
    {
        SDL_Log("Network: the key %s can't be put aside: %s", path.c_str(), SDL_GetError());
        return;
    }
    net_keypair_wipe(&app->net.identity);
    app->net.has_identity = false;
    app->net.fingerprint[0] = '\0';
    SDL_Log("Network: the old key is in %s; a new one is made on the next start", aside.c_str());
}

// --- A device asked for a game ----------------------------------------------

// The load_result for the load_request waiting in pending_start.
void net_answer_load(App* app, NetContentStatus status)
{
    app->net.load_waiting = false;
    if (!app->net.running)
    {
        return;
    }
    uint8_t reply[16];
    size_t size = net_content_write_load_result(reply, sizeof(reply), app->net.load_id, status);
    // Called from the main loop, outside net_update: the lock is ours to take.
    net_service_lock(&app->net_service);
    net_access_send(&app->net_service.access, app->net.load_peer, NetChannel::control, reply, size);
    net_service_unlock(&app->net_service);
}

// A load_request whose start was refused (SAFE START closed without starting):
// answered failed, unless another start is on its way. Outside the lock.
void net_answer_load_refused(App* app)
{
    if (app->net.load_waiting && !app->game.has_pending_start)
    {
        net_answer_load(app, NetContentStatus::failed);   // not started after all
    }
}

// --- ENABLE NETWORK / ENABLE INTERNET DISCOVERY -------------------------------

// The network windows' buttons (PAIR's GENERATE PAIRING CODE, NETPLAY): on
// for this run, piccolo.cfg untouched (net_update starts it).
void net_enable_for_session(App* app)
{
    SDL_Log("Network: on for this run (ENABLE NETWORK)");
    session_switch_turn_on(&app->net.network_switch, settings_get_bool(&app->settings, PICCOLO_NET_ENABLED));
}

void net_internet_for_session(App* app)
{
    SDL_Log("Network: discovery over the internet on for this run (ENABLE INTERNET DISCOVERY)");
    session_switch_turn_on(&app->net.internet_switch, settings_get_bool(&app->settings, PICCOLO_NET_INTERNET));
}

// ENABLE NETWORKING, or its switch for this run.
bool net_enabled_now(const App* app)
{
    return session_switch_effective(&app->net.network_switch, settings_get_bool(&app->settings, PICCOLO_NET_ENABLED));
}

// INTERNET (always in the browser), or its switch for this run.
bool net_internet_now(const App* app)
{
    return PICCOLO_BROWSER ||
           session_switch_effective(&app->net.internet_switch, settings_get_bool(&app->settings, PICCOLO_NET_INTERNET));
}

// The port networking couldn't listen on (LISTEN FAILED ON PORT n in SETTINGS
// and QUICK MENU), 0 when it didn't fail.
uint16_t net_listen_failed_port(const App* app)
{
    return app->net.listen_failed && !app->net.running ? app->net.port : 0;
}

// LAN discovery's port when it couldn't be opened (the rest runs), else 0.
uint16_t net_discovery_failed_port(const App* app)
{
    return app->net.running && app->net.discovery_failed ? NET_DISCOVERY_PORT : 0;
}

// --- Once per loop ----------------------------------------------------------

// TOOLS > PAIR is open, or a pairing event of this loop opened it: the window
// reacts to the Pairing's news in pair_window_update, later in the same loop,
// so the events here still say PAIRED WITH / UNPAIRED in a card only when no
// window will show it.
static bool pair_window_shown_for_net(const App* app)
{
    return app->pair.window.open || app->pair.window.panel || (app->pair.pairing.news & PAIRING_NEWS_PAIRED) != 0;
}

static void net_update_locked(App* app)
{
    guest_update_locked(app);
    // A new NAME is used at once (discovery and pairing show it).
    const char* name = settings_get_text(&app->settings, PICCOLO_NET_NAME);
    if (app->net_service.access.name != name)
    {
        app->net_service.access.name = name;
        app->net_service.access.session.host.name = name;
    }

    NetAccessEvent event;
    while (net_service_next(&app->net_service, &event))
    {
        char address[64];
        net_address_to_text(event.address, address, sizeof(address));
        // The device as the list is now, by its key: event.device was an index when the event was
        // made on the network thread, and the list may have shrunk since (an unpair, FORGET).
        int32_t device_now = event.device >= 0 ? net_trust_find(&app->net_service.access.paired.trust, event.key) : -1;
        const char* device = device_now >= 0
                                 ? app->net_service.access.paired.trust.devices[static_cast<size_t>(device_now)].name.c_str()
                                 : "?";
        const NetAccessPeer* guest = event.guest ? net_access_guest(&app->net_service.access, event.peer) : nullptr;
        if (guest != nullptr)
        {
            device = guest->guest_name;
        }
        else if (event.guest && event.peer < NET_MAX_PEERS && app->guest.name[event.peer][0] != '\0')
        {
            device = app->guest.name[event.peer];   // already reset: the name kept at guest_joined
        }
        switch (event.type)
        {
        case NetAccessEventType::authorized:
            // First: a lost `closed` must not leave the previous device's state to this one.
            net_peer_forget(app, event.peer);
            net_service_set_stream(&app->net_service, event.peer, 0);
            if (event.replaced < NET_MAX_PEERS)
            {
                // The same device is back before its older session went
                // (that one is closed, no `closed` follows): its pads keep
                // their ports, on this peer now; the rest of it ends as a
                // close would (a HEADLESS MODE it had stops, paused).
                headless_peer_gone(app, event.replaced, false);
                net_service_set_stream(&app->net_service, event.replaced, 0);
                input_net_move(&app->net.input_net, &app->input, event.replaced, event.peer);
                net_peer_forget(app, event.replaced);
            }
            SDL_Log("Network: \"%s\" connected from %s", device, address);
            net_send_game_state(app, event.peer);   // what runs, from the start
            net_send_actions(app, event.peer, 0);
            net_send_controllers(app, event.peer, 0);
            break;
        case NetAccessEventType::paired:
        {
            net_peer_forget(app, event.peer);   // as at `authorized`: this slot's new device
            net_service_set_stream(&app->net_service, event.peer, 0);
            // PAIRED WITH: the window says it when it's open; a card only
            // when it's closed (the player went back to the game meanwhile).
            if (!pair_window_shown_for_net(app))
            {
                char status[256];
                std::snprintf(status, sizeof(status), "%s %s", piccolo_text(&app->strings, Str::status_net_paired),
                              device);
                set_status(app, status);
            }
            net_send_game_state(app, event.peer);
            net_send_actions(app, event.peer, 0);
            net_send_controllers(app, event.peer, 0);
            // GENERATE PAIRING CODE, if it waited for it: PAIRED WITH (named as the list calls it).
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            break;
        }
        case NetAccessEventType::closed:
            // A request's end: it cancelled, or left (a wait that ran out
            // said so first: request_expired). An authorized device's isn't one.
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            headless_peer_gone(app, event.peer, false);   // the device that had the game left
            net_service_set_stream(&app->net_service, event.peer, 0);   // its stream ends with it
            SDL_Log("Network: \"%s\" disconnected", device);
            if (event.guest)
            {
                char status[128];
                std::snprintf(status, sizeof(status), piccolo_text(&app->strings, Str::status_guest_left),
                              std::strcmp(device, "?") != 0 ? device : event.info.name);
                set_status(app, status);
            }
            net_peer_forget(app, event.peer);
            break;
        case NetAccessEventType::pairing_failed:
            // TOO MANY WRONG PAIRING ATTEMPTS is the pairing window's own notice (its card).
            SDL_Log("Network: pairing failed (too many wrong codes)");
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            break;
        case NetAccessEventType::pairing_requested:
            // A device asks (Andrés, 2026-11-25: the one asked has the code):
            // TOOLS > PAIR... opens on GENERATE PAIRING CODE showing it, with
            // the permissions to tick; the game pauses while it's up. One at a
            // time: another waits until this one is done (it asks again on its
            // own if refused).
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            if (app->pair.pairing.offer.request && app->pair.pairing.offer.request_peer == event.peer)
            {
                SDL_Log("Network: \"%s\" asks to pair%s", event.info.name, event.retry ? " (new code)" : "");
            }
            break;
        case NetAccessEventType::request_expired:
            // The request's 5 minutes ran out on the NetAccess (its `closed`
            // follows): PAIRING TIMED OUT.
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            break;
        case NetAccessEventType::code_expired:
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            break;
        case NetAccessEventType::code_ended:
            SDL_Log("Network: the shown code was ended (too many wrong codes)");
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            break;
        case NetAccessEventType::guest_joined:
        {
            // A guest from the link: what runs at once (it starts the stream itself).
            // First: a lost `closed` must not leave the previous device's state to this guest.
            net_peer_forget(app, event.peer);
            net_service_set_stream(&app->net_service, event.peer, 0);
            if (event.peer < NET_MAX_PEERS)
            {
                // "%.*s": a hello's name may be longer than a guest's; cut, not a warning.
                std::snprintf(app->guest.name[event.peer], sizeof(app->guest.name[event.peer]), "%.*s",
                              static_cast<int>(NET_GUEST_MAX_NAME), guest != nullptr ? guest->guest_name : event.info.name);
            }
            SDL_Log("Network: guest \"%s\" joined from %s", event.info.name, address);
            char status[128];
            std::snprintf(status, sizeof(status), piccolo_text(&app->strings, Str::status_guest_joined), event.info.name);
            set_status(app, status);
            net_send_game_state(app, event.peer);
            break;
        }
        case NetAccessEventType::guest_full:
            SDL_Log("Network: guest \"%s\" turned away: every seat is taken", event.info.name);
            break;
        case NetAccessEventType::guest_asking:
            // It found the room on a list: NETPLAY's ROOM and the card over the game
            // read the asks from the NetAccess (join_asks_take, below).
            SDL_Log("Network: \"%s\" found the room on a list and asks to join (%s)", event.info.name, address);
            break;
        case NetAccessEventType::guest_ask_ended:
            SDL_Log("Network: \"%s\"'s ask to join ended (%s)", event.info.name,
                    event.guest_bye == NetGuestBye::ask_refused ? "refused, or nobody answered" : "it left");
            break;
        case NetAccessEventType::netplay_core_ok:
        case NetAccessEventType::netplay_stopped:
        case NetAccessEventType::netplay_refused:
            guest_netplay_event(app, &event, device);   // a netplay room's guests (app_guest.cpp)
            break;
        case NetAccessEventType::granted:
            // A paired device says what we may use on it (stored as granted):
            // the DONE screen shows it, TOOLS > DEVICES too.
            SDL_Log("Network: \"%s\" lets us use: %s", device, net_caps_name(event.caps).c_str());
            pairing_take_access_event(&app->pair.pairing, &event, device, SDL_GetTicks());
            break;
        case NetAccessEventType::unpaired:
        {
            // The device forgot this piccolo, so it's gone from PAIRED DEVICES
            // too (a card only while the pairing window is closed, as PAIRED WITH).
            if (!pair_window_shown_for_net(app))
            {
                char status[256];
                std::snprintf(status, sizeof(status), "%s %s", piccolo_text(&app->strings, Str::status_net_unpaired),
                              event.info.name);
                set_status(app, status);
            }
            SDL_Log("Network: \"%s\" unpaired itself", event.info.name);
            break;
        }
        case NetAccessEventType::message:
            if (event.channel == NetChannel::input && event.size > 0 && event.data[0] == NET_INPUT_TYPE_SPEED)
            {
                // A speed test's packet (up), from the device running the test.
                if (event.peer == app->remote.speed_receiver.peer)
                {
                    net_speed_receive(&app->remote.speed_receiver, event.data, event.size, net_seconds());
                }
            }
            else if (event.channel == NetChannel::input && guest != nullptr)
            {
                // A PLAY guest's pad (net_access let it through only at PLAY):
                // game only, never the game's hotkeys; START joins a free port.
                input_net_set_hotkeys(&app->net.input_net, &app->input, event.peer, false);
                input_net_receive(&app->net.input_net, &app->input, event.peer, guest->key, guest->guest_name, event.data,
                                  event.size);
            }
            else if (event.channel == NetChannel::input && event.device >= 0)
            {
                // A paired device's pad needs GAMEPAD (net_access drops the rest too: this is the
                // frontend's own guard), and the device must still be paired: a packet from one
                // forgotten meanwhile is dropped, never plugged in under another device's key.
                if (device_now >= 0 && (event.caps & NET_CAP_GAMEPAD) != 0)
                {
                    const NetTrustedDevice* paired = &app->net_service.access.paired.trust.devices[static_cast<size_t>(device_now)];
                    input_net_set_hotkeys(&app->net.input_net, &app->input, event.peer,
                                          (event.caps & NET_CAP_STREAM) != 0);
                    input_net_receive(&app->net.input_net, &app->input, event.peer, paired->key, paired->name.c_str(),
                                      event.data, event.size);
                }
            }
            else if (event.channel == NetChannel::control)
            {
                if (event.size > 0 && event.data[0] == NET_SPEED_REQUEST)
                {
                    net_speed_request(app, &event);
                }
                if (event.size > 0 && event.data[0] == NET_SPEED_RESULT)
                {
                    net_speed_result(app, &event, device_now);
                }
                net_stream_message(app, &event, device);
                net_games_message(app, &event, device);   // net_access let through only what its level covers
                net_remote_message(app, &event, device);
            }
            break;
        case NetAccessEventType::none:
            break;
        }
    }
    net_follow_game_state(app);
    net_follow_remote(app);
    net_follow_join(app);
    net_follow_silence(app);
    net_follow_stream_sources(app);
    net_follow_people(app);
    headless_follow(app);
    net_follow_console_offers(app);
    net_speed_update(app);
    // Remote play: frames and audio are handed over only while someone streams.
    app->remote.streaming = net_service_streaming(&app->net_service);
    if (app->remote.streaming && !app->session.capture_audio)
    {
        app->session.captured_audio.reserve(16384);   // once: a few frames' worth
    }
    app->session.capture_audio = app->remote.streaming;
    net_follow_stream_tuning(app);
}

// Once per loop, before the input is read: follow the settings, then the
// network's events. Paired devices are let in and their pads join the input
// router (input_net); everyone else needs the pairing code.
void net_update(App* app)
{
    // (A switch for this run counts too, until the setting itself changes.)
    bool enabled = session_switch_follow(&app->net.network_switch, settings_get_bool(&app->settings, PICCOLO_NET_ENABLED));
    session_switch_follow(&app->net.internet_switch, settings_get_bool(&app->settings, PICCOLO_NET_INTERNET));
    uint16_t port = static_cast<uint16_t>(settings_get_int(&app->settings, PICCOLO_NET_PORT));
    if (app->net.running && (!enabled || port != app->net.port))
    {
        net_stop(app);
        app->net.listen_failed = false;
    }
    // After a failure (port in use) it's tried again only with another port.
    if (enabled && !app->net.running && (!app->net.listen_failed || port != app->net.port))
    {
        net_start(app);
    }
    if (!enabled)
    {
        app->net.listen_failed = false;
    }
    // A new NAME reaches FILE MANAGER's connection too, networking on or off (it
    // kept the name of its first start: review b1). The other device sees it
    // from the next connection.
    const char* name = settings_get_text(&app->settings, PICCOLO_NET_NAME);
    if (net_share_link_started(&app->share.link) && std::strcmp(name, app->share.link_name.c_str()) != 0)
    {
        app->share.link_name = name;
        net_share_link_set_name(&app->share.link, name);
    }
    if (!app->net.running)
    {
        app->remote.headless_noise = false;
        app->remote.people = SessionWidgetPeople{};
        headless_back(app, false);   // networking went off: nobody streams
        return;
    }
    // INTERNET and BEACON SERVER: the service resolves the name on its own
    // thread. Only when they change (an empty name is off too).
    // Compared as text: a std::string is built only when the name changed (not every frame).
    const char* beacon = net_internet_now(app) ? settings_get_text(&app->settings, PICCOLO_NET_BEACON) : "";
    if (std::strcmp(beacon, app->net.beacon_applied.c_str()) != 0)
    {
        app->net.beacon_applied = beacon;
        net_service_set_beacon(&app->net_service, beacon);
    }
    // The shared folders the devices with FILE TRANSFER reach (piccolo-share): looked at
    // again only when a setting changed, handed over only when they did. The
    // service asks the disk for them on another thread (a drive may hang).
    bool share_check = !app->net.share_set || app->settings.revision != app->net.share_revision;
    NetShareFolderPaths share_paths;
    std::string share_key;
    if (share_check)
    {
        app->net.share_revision = app->settings.revision;
        share_folder_paths(app, &share_paths);
        share_key = share_folders_key(&share_paths);
    }
    // The network thread polls; this loop handles what it queued, holding
    // the lock for all of it (the NetAccess, its peers and lists).
    net_service_lock(&app->net_service);
    if (share_check && (!app->net.share_set || share_key != app->net.share_applied))
    {
        app->net.share_applied = share_key;
        app->net.share_set = true;
        net_service_set_share_folders(&app->net_service, &share_paths);
    }
    net_update_locked(app);
    net_service_unlock(&app->net_service);
}

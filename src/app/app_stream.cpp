// The stream (app_stream.h).

#include "app_stream.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app_shell.h"
#include "core_session.h"
#include "frame_pixel_format.h"
#include "input_devices.h"
#include "input_net.h"
#include "libretro_host.h"
#include "libretro_input.h"
#include "libretro_video.h"
#include "net_input.h"
#include "net_service.h"
#include "net_session.h"
#include "net_stream.h"

#include "app_game.h"
#include "app_headless.h"
#include "app_link_ui.h"
#include "app_net_remote.h"
#include "app_second.h"

// Which streaming device's stream_tuning applies (the newest request of the
// ones still streaming), and what it gives: told to the devices that asked,
// again whenever it changes (AUTO coming down).
void net_follow_stream_tuning(App* app)
{
    int32_t from = -1;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (app->remote.stream_tuning_set[peer] && app->net_service.stream.flags[peer] != 0 &&
            (from < 0 || app->remote.stream_tuning_order[peer] > app->remote.stream_tuning_order[from]))
        {
            from = static_cast<int32_t>(peer);
        }
    }
    bool changed = from != app->remote.stream_tuning_from ||
                   (from >= 0 && (app->remote.stream_tuning_asked[from].delay != app->remote.stream_tuning.delay ||
                                  app->remote.stream_tuning_asked[from].delay_ms != app->remote.stream_tuning.delay_ms));
    if (changed)
    {
        app->remote.stream_auto_delay = AutoFrameDelay{};   // a new request searches from 0
        app->remote.stream_delay_last_ns = 0;
    }
    app->remote.stream_tuning_from = from;
    app->remote.stream_tuning_on = from >= 0;
    if (from >= 0)
    {
        app->remote.stream_tuning = app->remote.stream_tuning_asked[from];
    }
    // What applies, as each asking device should hear it.
    NetStreamTuning result;
    result.delay = app->remote.stream_tuning_on ? app->remote.stream_tuning.delay : NetStreamDelay::host;
    result.delay_ms = static_cast<uint8_t>(app->picture.frame_delay_ms < 255 ? app->picture.frame_delay_ms : 255);
    // What the running core really does (only cores with their own, for now).
    result.run_ahead = app->session.host != nullptr && game_running(app)
                           ? static_cast<uint8_t>(libretro_host_run_ahead_applied(app->session.host))
                           : 0;
    result.flags = app_shell_wait_for_present(&app->shell) ? NET_STREAM_TUNING_WAITS_FOR_PRESENT : 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (!app->remote.stream_tuning_set[peer])
        {
            continue;
        }
        const NetStreamTuning* sent = &app->remote.stream_tuning_sent[peer];
        if (app->remote.stream_tuning_told[peer] && sent->delay == result.delay && sent->delay_ms == result.delay_ms &&
            sent->run_ahead == result.run_ahead && sent->flags == result.flags)
        {
            continue;
        }
        uint8_t out[8];
        size_t size = net_stream_write_tuning(out, sizeof(out), NET_STREAM_TUNING_RESULT, &result);
        net_access_send(&app->net_service.access, peer, NetChannel::control, out, size);
        app->remote.stream_tuning_sent[peer] = result;
        app->remote.stream_tuning_told[peer] = true;
    }
}

void net_follow_silence(App* app)
{
    const NetAccess* access = &app->net_service.access;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        // 0 for anything but a real session or a guest (a link, a peer gone).
        bool silent = net_access_peer_silent_ms(access, peer) >= NET_SESSION_SILENT_MS;
        input_net_set_silent(&app->net.input_net, &app->input, peer, silent);
    }
}

// Under the lock, once a loop: where each device's pads join with START and
// whether they drive the menus. The owner's own (paired) devices join as the
// ones here, on the first free port ("si entra un piccoletto owner es igual"),
// so port 1 beside the keyboard when it shares it;
// invited guests from port 2 ("siempre entra en puerto 2, 3, 4"; Andrés,
// 2026-12-27): port 1 is the owner's, played or not. One of the owner's
// devices at a time may drive the menus (Andrés, 2026-12-16).
void net_follow_join(App* app)
{
    const NetAccess* access = &app->net_service.access;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        NetAccessPeerState state = access->peers[peer].state;
        if (state != NetAccessPeerState::authorized && state != NetAccessPeerState::guest)
        {
            continue;
        }
        bool owner = state == NetAccessPeerState::authorized;
        InputNetJoin join;
        // The page's ?invite (TRY NOW): its guests play the game, a one-player one too.
        join.beside = !owner && app->guest.beside;
        join.from = owner || join.beside ? 0 : 1;
        join.interface = owner;
        for (uint32_t other = 0; other < NET_MAX_PEERS && join.interface; other++)
        {
            join.interface = other == peer || access->peers[other].state != NetAccessPeerState::authorized ||
                             !app->net.input_net.join[other].interface;
        }
        input_net_set_join(&app->net.input_net, &app->input, peer, &join);
    }
}

// The console `port` plays (0-based), port 1's console 1 (the game). 0: none.
static uint32_t port_console(const App* app, uint32_t port)
{
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        if (app_second_state(app, console) == LinkConsoleState::running && app_second_port(app, console) == port)
        {
            return console;
        }
    }
    return port == 0 ? 1 : 0;
}

// The console a streaming device plays: port 1's is console 1 (the game),
// another port's the link cable console it plays. 0: none (no pad on a port
// yet, or on a port no console has). Its first pad on a port decides.
static uint32_t net_peer_played(const App* app, uint32_t peer)
{
    int32_t port = input_net_peer_port(&app->net.input_net, &app->input, peer);
    return port == INPUT_NO_PORT ? 0 : port_console(app, static_cast<uint32_t>(port));
}

static uint16_t cursor_bit(LibretroCursorButton button)
{
    return static_cast<uint16_t>(1u << static_cast<uint32_t>(button));
}

static uint16_t cursor_buttons(uint16_t buttons)
{
    static const LibretroCursorButton CURSOR_BUTTONS[] = {LibretroCursorButton::left, LibretroCursorButton::right,
                                                          LibretroCursorButton::middle};   // in NetPointerButton's order
    uint16_t bits = 0;
    for (uint32_t b = 0; b < static_cast<uint32_t>(NetPointerButton::count); b++)
    {
        if ((buttons & (1u << b)) != 0)
        {
            bits = static_cast<uint16_t>(bits | cursor_bit(CURSOR_BUTTONS[b]));
        }
    }
    return bits;
}

void net_apply_pointers(App* app)
{
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        InputNetCursor pointer;
        const uint32_t* frame = app->picture.view_frame;
        if (!input_net_take_pointer(&app->net.input_net, peer, frame[0], frame[1], &pointer))
        {
            continue;
        }
        int32_t port = input_net_peer_port(&app->net.input_net, &app->input, peer);
        if (port < 0 || port >= static_cast<int32_t>(LIBRETRO_MAX_PORTS))
        {
            continue;
        }
        uint32_t console = net_peer_played(app, peer);
        bool linked = console >= 2;
        LibretroCursorState* cursor = linked ? &app->input_state.console_cursor[console] : &app->input_state.cursor_input.cursor[port];
        uint16_t buttons = cursor_buttons(pointer.buttons);
        if (!cursor->off_screen && cursor->buttons != 0 && buttons == 0)
        {
            continue;   // a mouse here presses: one that only points doesn't take it away
        }
        cursor->off_screen = false;
        cursor->x = pointer.x;
        cursor->y = pointer.y;
        cursor->buttons = buttons;
        cursor->mouse_dx = linked ? static_cast<int16_t>(0) : pointer.dx;   // (each of its frames would count the motion again)
        cursor->mouse_dy = linked ? static_cast<int16_t>(0) : pointer.dy;
    }
}

// Whether its pads may take a port: a paired device with GAMEPAD, a guest let
// in to play (it has no caps: net_access_peer_caps is a paired device's).
static bool net_peer_may_play(const App* app, uint32_t peer)
{
    const NetAccessPeer* guest = net_access_guest(&app->net_service.access, peer);
    if (guest != nullptr)
    {
        return guest->guest_level == NetGuestLevel::play;
    }
    return (net_peer_caps(app, peer) & NET_CAP_GAMEPAD) != 0;
}

// The console a streaming device sees (Andrés, 2026-12-16): the one it plays,
// or console 1 when it plays none (Q1: a guest on port 3 with no GBA 3 sees
// GBA 1). One that may play and has no port yet sees the console of the port
// START will give it: the picture is already its own (Andrés, 2026-12-25: "por
// defecto debe conectarse a la pantalla 2 si es que va a ser p2").
static uint32_t net_peer_console(const App* app, uint32_t peer)
{
    uint32_t console = net_peer_played(app, peer);
    bool seated = input_net_peer_port(&app->net.input_net, &app->input, peer) != INPUT_NO_PORT;
    if (!seated && net_peer_may_play(app, peer))
    {
        const InputNetJoin* join = &app->net.input_net.join[peer];
        int32_t port = join->beside ? static_cast<int32_t>(join->from) : input_ports_next_free(&app->input, join->from);
        console = port >= 0 ? port_console(app, static_cast<uint32_t>(port)) : 0;
    }
    return console != 0 ? console : 1;
}

// Whether a gamepad or the keyboard of this machine's own plays on `port`
// (Q2: a console a device streams stays on piccolo's screen only then;
// Andrés, 2026-12-17: "solo funciona cuando tengo un gamepad conectado, con
// teclado no": the keyboard counts, once it joined). The mouse and
// the touch pad don't count, nor do the network's pads.
static bool local_pad_on_port(const App* app, uint32_t port)
{
    if (port >= INPUT_PORT_COUNT)
    {
        return false;
    }
    const std::vector<uint32_t>* members = &app->input.ports[port];
    for (size_t m = 0; m < members->size(); m++)
    {
        uint32_t controller = (*members)[m];
        if (controller >= app->input.controllers.size())
        {
            continue;
        }
        uint32_t device_id = app->input.controllers[controller].device_id;
        const InputDevice* device = input_devices_find_const(&app->input.devices, device_id);
        if (device == nullptr || !device->connected ||
            (device->kind != InputDeviceKind::gamepad && device->kind != InputDeviceKind::keyboard))
        {
            continue;
        }
        uint32_t peer = 0;
        uint32_t pad = 0;
        if (!net_pad_of(app, device_id, &peer, &pad))
        {
            return true;
        }
    }
    return false;
}

// The port that plays console `console`: a link console's own, console 1's
// port 1.
static uint32_t console_port(const App* app, uint32_t console)
{
    return console == 1 ? 0 : app_second_port(app, console);
}

void net_follow_people(App* app)
{
    const NetAccess* access = &app->net_service.access;
    SessionWidgetPeople* people = &app->remote.people;
    *people = SessionWidgetPeople{};
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const NetAccessPeer* guest = net_access_guest(access, peer);
        int32_t device = access->peers[peer].device;
        bool paired = access->peers[peer].state == NetAccessPeerState::authorized && device >= 0 &&
                      static_cast<size_t>(device) < access->paired.trust.devices.size();
        if (guest == nullptr && !paired)
        {
            continue;
        }
        people->guests = people->guests || guest != nullptr;
        const char* name = app->remote.user_name[peer];
        if (name[0] == '\0')
        {
            name = guest != nullptr ? guest->guest_name : access->paired.trust.devices[static_cast<size_t>(device)].name.c_str();
        }
        bool plays = false;
        for (uint32_t pad = 0; pad < NET_INPUT_MAX_PADS; pad++)
        {
            int32_t port = net_pad_port(app, peer, pad);
            if (port >= 0)
            {
                session_widget_add_player(people, static_cast<uint32_t>(port), name);
                plays = true;
            }
        }
        if (!plays && app->net_service.stream.flags[peer] != 0)
        {
            session_widget_add_watcher(people, name);
        }
    }
}

// Under the lock, once a loop: each streaming device on the source of its
// console (a PORT MANAGER move, a console starting or stopping moves it; the
// service then owes it the new console's info, name and a keyframe), and
// which sources someone watches. A link console keeps its sound only while
// watched. A source that becomes watched is named (stream_console: GBA 2).
void net_follow_stream_sources(App* app)
{
    bool watched[NET_SERVICE_MAX_SOURCES] = {};
    bool played[NET_SERVICE_MAX_SOURCES] = {};
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        if (app->net_service.stream.flags[peer] == 0)
        {
            continue;
        }
        uint32_t source = net_peer_console(app, peer) - 1;
        net_service_set_stream_source(&app->net_service, peer, source);
        watched[source] = true;
        // Only watching (no port yet, a spectator) counts for nobody's screen:
        // console 1's player never notices who comes and goes (Andrés, 2026-12-25).
        played[source] = played[source] || net_peer_played(app, peer) == source + 1;
    }
    bool joined[NET_SERVICE_MAX_SOURCES] = {};
    bool left[NET_SERVICE_MAX_SOURCES] = {};
    for (uint32_t source = 0; source < NET_SERVICE_MAX_SOURCES; source++)
    {
        joined[source] = played[source] && !app->remote.source_played[source];
        left[source] = !played[source] && app->remote.source_played[source];
        app->remote.source_played[source] = played[source];
    }
    for (uint32_t source = 0; source < NET_SERVICE_MAX_SOURCES; source++)
    {
        uint32_t console = source + 1;
        if (watched[source] && !app->remote.source_watched[source])
        {
            NetStreamConsole named;
            named.number = console;
            char text[NET_STREAM_CONSOLE_NAME_MAX + 1];
            if (app_second_linked(app) || console > 1)
            {
                app_link_ui_console_name(app, console, false, text, sizeof(text));
                named.short_name = text;
                app_link_ui_console_name(app, console, true, text, sizeof(text));
                named.full_name = text;
            }
            net_service_set_console(&app->net_service, source, &named);
        }
        if (console >= 2 && console <= APP_LINK_CONSOLES_MAX && watched[source] != app->remote.source_watched[source])
        {
            app_second_set_stream_sound(app, console, watched[source]);
            app->remote.console_serial[console - 2] = 0;   // its picture goes again for the newcomer
        }
        app->remote.source_watched[source] = watched[source];
    }
    // GO HEADLESS takes the asking device's console from piccolo's screen,
    // whoever else plays it here; the others a device plays go too, as with
    // a player here (Andrés, 2026-12-25).
    bool taken[APP_LINK_CONSOLES_MAX + 1] = {};
    bool any_taken = false;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        uint32_t console = app->remote.headless_asked[peer] ? net_peer_console(app, peer) : 0;
        if (console >= 1 && console <= APP_LINK_CONSOLES_MAX)
        {
            taken[console] = true;
            any_taken = true;
        }
    }
    // A console a device plays leaves piccolo's screen, unless a gamepad
    // here plays it too; only while the link cable runs consoles (a game
    // alone always stays). And only while a gamepad here plays at all: with
    // nobody here playing, piccolo's screen shows every console (Andrés,
    // 2026-12-17: "solo cuando soy player activo me muestra solo la mía").
    bool playing_here = false;
    for (uint32_t console = 1; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        playing_here = playing_here || local_pad_on_port(app, console_port(app, console));
    }
    for (uint32_t console = 1; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        bool away = app_second_linked(app) &&
                    (taken[console] || ((playing_here || any_taken) && played[console - 1] &&
                                        !local_pad_on_port(app, console_port(app, console))));
        // GO HEADLESS's stay as white noise, so whoever is left here sees the
        // player is still there (Andrés, 2026-12-25). With a player here, the
        // guests' leave as without it: only their own console shows.
        app_second_set_away(app, console, away, taken[console] || !playing_here);
        // A console that stays on piccolo's screen still shows a device
        // joining or leaving it (Andrés, 2026-12-18: "cuando no estoy
        // jugando y estoy dejando todos los slots libres igual quiero que en
        // los cuadros que alguien se conecta/desconecta salga la animación").
        uint32_t source = console - 1;
        if (app_second_linked(app) && !away && source < NET_SERVICE_MAX_SOURCES)
        {
            if (joined[source])
            {
                app_second_pulse(app, console, LinkConsoleSignal::connecting);
            }
            else if (left[source])
            {
                app_second_pulse(app, console, LinkConsoleSignal::back);
            }
        }
    }
}

// The console a streaming device may start (Andrés, 2026-12-16, Q1: a
// device whose port has no console sees console 1, and ▶ GBA N): its first
// pad's port N - 1 (port 2 up), while the link cable is offered, console N
// is stopped and the cable takes that many. Only the owner's paired devices:
// an invited guest never starts a console (Andrés, 2026-12-16; multitap-net
// drops its 81 too). 0 = none.
static uint32_t net_peer_offer(const App* app, uint32_t peer)
{
    if (peer >= NET_MAX_PEERS || app->net_service.access.peers[peer].state != NetAccessPeerState::authorized ||
        app->net_service.stream.flags[peer] == 0 || !app_second_supported(app))
    {
        return 0;
    }
    int32_t port = input_net_peer_port(&app->net.input_net, &app->input, peer);
    uint32_t console = port == INPUT_NO_PORT ? 0 : static_cast<uint32_t>(port) + 1;
    bool free = console >= 2 && console <= app_second_max_consoles(app) &&
                app_second_state(app, console) == LinkConsoleState::stopped && net_peer_console(app, peer) == 1;
    return free ? console : 0;
}

// stream_start / stream_stop / keyframe_request (net_stream.h; net_access let
// them through only for STREAM devices).
void net_stream_message(App* app, const NetAccessEvent* event, const char* device)
{
    if (event->size == 0)
    {
        return;
    }
    uint8_t type = event->data[0];
    uint8_t flags = 0;
    bool headless_on = false;
    std::string user_name;
    if (net_stream_read_start(event->data, event->size, &flags))
    {
        net_service_set_stream(&app->net_service, event->peer, flags);
        app->remote.stream_frame_owed = true;
        SDL_Log("Network: %s started remote play%s%s", device, (flags & NET_STREAM_WANT_VIDEO) != 0 ? " (video)" : "",
                (flags & NET_STREAM_WANT_AUDIO) != 0 ? " (audio)" : "");
    }
    else if (type == NET_STREAM_STOP && event->size == 1)
    {
        headless_peer_gone(app, event->peer, true);   // it no longer sees the game
        net_service_set_stream(&app->net_service, event->peer, 0);
        if (event->peer < NET_MAX_PEERS)
        {
            app->remote.stream_tuning_set[event->peer] = false;
        }
        SDL_Log("Network: %s stopped remote play", device);
    }
    else if (net_stream_read_user_name(event->data, event->size, &user_name))
    {
        // (In a public room every guest keeps the made-up name multitap-net
        // gave it, also one that came by the link.)
        const NetAccessPeer* guest = net_access_guest(&app->net_service.access, event->peer);
        if (event->peer < NET_MAX_PEERS && (guest == nullptr || !app->net_service.access.public_open))
        {
            std::snprintf(app->remote.user_name[event->peer], sizeof(app->remote.user_name[event->peer]), "%s", user_name.c_str());
        }
    }
    else if (type == NET_STREAM_KEYFRAME_REQUEST && event->size == 1)
    {
        net_service_request_keyframe(&app->net_service, event->peer);
        app->remote.stream_frame_owed = true;
    }
    else if (net_stream_read_go_headless(event->data, event->size, &headless_on))
    {
        // Each device takes its own console (Andrés, 2026-12-25), while it
        // streams a running game, and gives it back. Only the owner's own
        // (paired) devices, never an invited guest (Andrés, 2026-12-16).
        // The window follows (headless_follow).
        bool streaming = event->peer < NET_MAX_PEERS && app->net_service.stream.flags[event->peer] != 0;
        bool owner = event->peer < NET_MAX_PEERS &&
                     app->net_service.access.peers[event->peer].state == NetAccessPeerState::authorized;
        if (headless_on && game_running(app) && streaming && owner)
        {
            app->remote.headless_asked[event->peer] = true;
            headless_take_port1(app, event->peer);
            SDL_Log("Headless: %s took its console", device);
        }
        else if (!headless_on && event->peer < NET_MAX_PEERS && app->remote.headless_asked[event->peer])
        {
            app->remote.headless_asked[event->peer] = false;
            app->remote.headless_given_back = true;
        }
        headless_tell(app);   // the asker learns the result either way
    }
    else if (type == NET_STREAM_CONSOLE_START)
    {
        // ▶ GBA N from a paired device: only the console it was offered, still
        // free (net_peer_offer: never a guest).
        uint32_t console = 0;
        if (net_stream_read_console_start(event->data, event->size, &console) && console == net_peer_offer(app, event->peer))
        {
            SDL_Log("Network: %s starts console %u on its port", device, console);
            if (app_second_start(app, console, nullptr, 0))
            {
                app_second_set_port(app, console, console - 1);
            }
        }
    }
    else if (event->peer < NET_MAX_PEERS &&
             net_stream_read_tuning(event->data, event->size, NET_STREAM_TUNING, &app->remote.stream_tuning_asked[event->peer]))
    {
        app->remote.stream_tuning_set[event->peer] = true;
        app->remote.stream_tuning_order[event->peer] = ++app->remote.stream_tuning_count;
        app->remote.stream_tuning_told[event->peer] = false;   // answered with what applies, below
        SDL_Log("Network: %s asks for frame delay mode %u (%u ms), run-ahead %u", device,
                static_cast<unsigned>(app->remote.stream_tuning_asked[event->peer].delay),
                static_cast<unsigned>(app->remote.stream_tuning_asked[event->peer].delay_ms),
                static_cast<unsigned>(app->remote.stream_tuning_asked[event->peer].run_ahead));
    }
}

void net_follow_console_offers(App* app)
{
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        uint32_t offer = net_peer_offer(app, peer);
        if (offer == app->remote.console_offer_sent[peer])
        {
            continue;
        }
        NetStreamConsole offered;
        offered.number = offer;
        if (offer != 0)
        {
            char text[NET_STREAM_CONSOLE_NAME_MAX + 1];
            app_link_ui_console_name(app, offer, false, text, sizeof(text));
            offered.short_name = text;
            app_link_ui_console_name(app, offer, true, text, sizeof(text));
            offered.full_name = text;
        }
        uint8_t message[2 * NET_STREAM_CONSOLE_NAME_MAX + 16];
        size_t size = net_stream_write_console_offer(message, sizeof(message), &offered);
        if (size > 0)
        {
            net_access_send(&app->net_service.access, peer, NetChannel::control, message, size);
        }
        app->remote.console_offer_sent[peer] = offer;
    }
}

// The link cable consoles someone streams: each one's newest picture and
// its sound to its source. Their timing is the game's (one core, one
// system); their run owns their host, so it isn't read here.
static void net_stream_consoles(App* app, bool owed)
{
    const LibretroHost* game = app->session.host;
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        uint32_t source = console - 1;
        uint64_t* serial = &app->remote.console_serial[console - 2];
        if (!app->remote.source_watched[source])
        {
            continue;
        }
        if (owed)
        {
            *serial = 0;   // a keyframe asked for: its picture goes again
        }
        AppConsoleStream* take = &app->remote.console_stream;
        if (!app_second_take_stream(app, console, serial, take))
        {
            continue;
        }
        if (!take->sound.empty())
        {
            const std::vector<int16_t>* sound = &take->sound;
            if (core_session_slow_motion(&app->session))
            {
                app->remote.console_slowed.clear();
                core_session_add_slowed(take->sound.data(), take->sound.size() / 2, &app->remote.console_slowed);
                sound = &app->remote.console_slowed;
            }
            net_service_submit_audio(&app->net_service, source, sound->data(), sound->size() / 2, app->remote.stream_loop);
        }
        if (!take->new_picture)
        {
            continue;
        }
        NetStreamInfo info;
        info.width = take->width;
        info.height = take->height;
        info.format = FramePixelFormat::xrgb8888;
        info.aspect = static_cast<double>(take->aspect);
        info.fps = game->av_info.timing.fps;
        info.sample_rate = game->av_info.timing.sample_rate;
        net_service_submit_frame(&app->net_service, source, take->pixels.data(), take->width, take->height,
                                 FramePixelFormat::xrgb8888, app->remote.stream_loop, &info);
    }
}

// The room each watched source needs, made before its first frame so handing
// frames over doesn't allocate: the core's largest picture and a tenth of a
// second of sound. Again when a game with a larger picture starts.
static void net_reserve_streams(App* app)
{
    const retro_system_av_info* av = &app->session.host->av_info;
    size_t picture = static_cast<size_t>(av->geometry.max_width) * av->geometry.max_height * 4;
    size_t audio = av->timing.sample_rate > 0.0 ? static_cast<size_t>(av->timing.sample_rate / 10.0) : 0;
    for (uint32_t source = 0; source < NET_SERVICE_MAX_SOURCES; source++)
    {
        if (app->remote.source_watched[source])
        {
            net_service_reserve_source(&app->net_service, source, picture, audio);
        }
    }
}

// After the frames of this loop ran: the frame shown and the audio heard go
// to the network thread (it codes and sends; this loop never waits for it).
// With run-ahead (later) this stays the shown frame and the real timeline's
// audio, numbered by this loop.
// Also called when no frame ran but one is owed (a stream started or asked
// for a keyframe while paused): the network thread codes keyframes only
// from a frame handed over after the request, so the last shown frame goes
// again, or a paused game would show that device nothing until it resumes.
void net_stream_frame(App* app)
{
    bool owed = app->remote.stream_frame_owed;
    app->remote.stream_frame_owed = false;
    if (!app->remote.streaming || !game_running(app))
    {
        app->session.captured_audio.clear();
        return;
    }
    if (owed)
    {
        app->remote.stream_serial = 0;   // the same core frame again (serials start at 1)
    }
    app->remote.stream_loop++;
    net_reserve_streams(app);
    net_stream_consoles(app, owed);
    if (!app->remote.source_watched[0])
    {
        app->session.captured_audio.clear();
        return;   // no device watches console 1: nothing of it is coded
    }
    const LibretroHost* host = app->session.host;
    if (!app->session.captured_audio.empty())
    {
        net_service_submit_audio(&app->net_service, 0, app->session.captured_audio.data(),
                                 app->session.captured_audio.size() / 2, app->remote.stream_loop);
        app->session.captured_audio.clear();
    }
    const LibretroVideoFrame* video = &host->video;
    if (video->format != RETRO_PIXEL_FORMAT_RGB565 && video->format != RETRO_PIXEL_FORMAT_0RGB1555 &&
        video->format != RETRO_PIXEL_FORMAT_XRGB8888)
    {
        return;   // the HDR formats aren't streamed
    }
    FramePixelFormat format = core_session_pixel_format(video->format);
    if (video->pixels == nullptr || video->width == 0 || video->height == 0 || video->serial == app->remote.stream_serial)
    {
        return;   // nothing new to show
    }
    app->remote.stream_serial = video->serial;
    NetStreamInfo info;
    info.width = video->width;
    info.height = video->height;
    info.format = format;
    info.aspect = static_cast<double>(host->av_info.geometry.aspect_ratio);
    info.fps = host->av_info.timing.fps;
    info.sample_rate = host->av_info.timing.sample_rate;
    // What each device's pad said when this frame ran: the device measures its
    // whole latency with it. Not for an old frame sent again, nor for the link
    // consoles (their frames run on their own).
    uint32_t inputs[NET_MAX_PEERS] = {};
    for (uint32_t peer = 0; peer < NET_MAX_PEERS && !owed; peer++)
    {
        inputs[peer] = input_net_peer_frame(&app->net.input_net, peer);
    }
    net_service_submit_frame(&app->net_service, 0, video->pixels, video->width, video->height, format,
                             app->remote.stream_loop, &info, inputs);
}

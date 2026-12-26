// REMOTE PLAY's guest links: the link, its card on the beacon, the window.

#include "app_guest.h"
#include "app_ui_modes.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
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
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "settings.h"

#include "app_game.h"
#include "app_net.h"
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

// REMOTE PLAY's window state, here and in the QUICK MENU and the browser's page.
// Under the network lock when `access` isn't nullptr (the network is off).
void guest_window_fill(App* app, const NetAccess* access, GuestWindowState* state)
{
    guest_window_state(state, access, &app->net.input_net, &app->input, game_running(app), net_enabled_now(app), app->net.port,
                       !app->net.beacon_applied.empty(), &app->strings);
}

void open_guest_window(App* app)
{
    guest_prepare(app);
    guest_window_open(&app->guest.guest_window);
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
    guest_session_make_link(&app->guest.session, &app->net_service.access, beacon.c_str(),
                            app->files.marker_core_path.c_str(), app->files.marker_content_path.c_str(), SDL_GetTicks());
}

// The session ends: STOP REMOTE PLAY, the game closed or changed, networking off, quitting.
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

// Once a frame under the network lock: the session follows its game, and
// each guest learns its port. Another game (or core) ends it, a guest can't
// control what's shown; a hard reset starts the same files again and keeps
// it (Andrés, 2026-11-25).
void guest_update_locked(App* app)
{
    GuestSession* session = &app->guest.session;
    NetAccess* access = &app->net_service.access;
    bool same_game = guest_session_same_game(session, app->files.marker_core_path.c_str(), app->files.marker_content_path.c_str());
    if (session->live && (!game_running(app) || !same_game))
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

// TOOLS > REMOTE PLAY and QUICK MENU > REMOTE PLAY > INVITE: what was done there.
void guest_apply(App* app, const GuestWindowAction* action)
{
    // ENABLE NETWORK / ENABLE INTERNET DISCOVERY in REMOTE PLAY: for this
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
        // A guest link (piccolo://join/...): guests play in piccoletto; piccolo
        // has no player of its own yet (it may get one), so it only says so
        // (Andrés, testing round 3: no more handing it to the browser).
        NetGuestLink guest;
        char beacon[NET_GUEST_MAX_BEACON];
        if (net_guest_link_parse(link.c_str(), &guest, beacon, sizeof(beacon)))
        {
            net_guest_link_wipe(&guest);
            set_status(app, piccolo_text(&app->strings, Str::status_guest_link));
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

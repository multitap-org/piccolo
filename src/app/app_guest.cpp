// REMOTE PLAY's guest links: the link, its card on the beacon, the window.

#include "app_guest.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

#include <SDL3/SDL.h>

#include "guest_card.h"
#include "guest_session.h"
#include "libretro.h"
#include "libretro_video.h"
#include "net_beacon.h"
#include "net_http.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "piccolo_version.h"
#include "settings.h"

#include "app_game.h"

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
    GuestCardPixels format = GuestCardPixels::xrgb8888;
    if (video->format == RETRO_PIXEL_FORMAT_RGB565)
    {
        format = GuestCardPixels::rgb565;
    }
    else if (video->format == RETRO_PIXEL_FORMAT_0RGB1555)
    {
        format = GuestCardPixels::xrgb1555;
    }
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

// The window opens with the game's name cleaned for the card and the frame
// shown now as its picture (a link already open keeps its own).
void open_guest_window(App* app)
{
    GuestSession* session = &app->guest.session;
    if (!session->live)
    {
        guest_session_title(app->game.game_name, app->game.core_name, session->title);
        guest_capture(app);
    }
    guest_window_open(&app->guest.guest_window);
}

// CREATE LINK (or REFRESH LINK: a fresh link, the guests in stay). Under the network lock.
void guest_make_link(App* app)
{
#if defined(PICCOLO_GUEST_CARD)
    // HTTP for the card, started here on the main thread (curl's setup isn't
    // thread safe): before, only the core downloader started it, so on
    // Windows (WinHTTP needs its session) every card failed until CORES had
    // run (Andrés's log: "WinHTTP is not initialized", 12172).
    net_http_init("piccolo/" PICCOLO_VERSION);
#endif
    std::string beacon = guest_beacon_host(app);
    guest_session_make_link(&app->guest.session, &app->net_service.access, beacon.c_str(),
                            app->files.marker_core_path, app->files.marker_content_path, SDL_GetTicks());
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
    bool same_game = guest_session_same_game(session, app->files.marker_core_path, app->files.marker_content_path);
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

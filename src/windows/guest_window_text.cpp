// TOOLS > NETPLAY's texts and what it shows (guest_window.h), with no GUI:
// the native window, the QUICK MENU (quick_menu_remote.cpp) and the
// browser's page (web_quick_remote.cpp) all say the same, so the browser's
// test builds these without the window's drawing.

#include "guest_window.h"

#include <cstdio>

#include "piccolo_text.h"

void guest_window_count(const GuestWindowState* state, int32_t players, int32_t spectators, char* out, size_t out_size)
{
    int32_t playing = 0;
    int32_t watching = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        const GuestWindowGuest* guest = &state->guests[peer];
        playing += guest->present && guest->port != INPUT_NO_PORT ? 1 : 0;
        watching += guest->present && guest->port == INPUT_NO_PORT ? 1 : 0;
    }
    const Localization* strings = state->strings;
    const char* of = piccolo_text(strings, Str::guests_of);
    bool full = playing + watching >= players + spectators;
    std::snprintf(out, out_size, "%s %d %s %d   %s %d %s %d%s%s", piccolo_text(strings, Str::guests_players),
                  static_cast<int>(playing), of, static_cast<int>(players), piccolo_text(strings, Str::guests_spectators),
                  static_cast<int>(watching), of, static_cast<int>(spectators), full ? "   " : "",
                  full ? piccolo_text(strings, Str::guests_full) : "");
}

bool guest_window_shows_link(const GuestSession* session, const GuestWindowState* state)
{
    if (session->live)
    {
        return session->netplay;
    }
    return guest_session_mode_now(session, state->link_offered) == GuestSessionMode::link;
}

bool guest_window_shows_mode(const GuestSession* session, const GuestWindowState* state)
{
    return state->link_offered || session->netplay;
}

GuestSessionMode guest_window_mode(const GuestSession* session, const GuestWindowState* state)
{
    if (session->live)
    {
        return session->netplay ? GuestSessionMode::link : GuestSessionMode::stream;
    }
    return guest_session_mode_now(session, state->link_offered);
}

void guest_window_mode_help(const GuestSession* session, const GuestWindowState* state, char* out, size_t out_size)
{
    const Localization* strings = state->strings;
    GuestSessionMode mode = guest_window_mode(session, state);
    std::snprintf(out, out_size, "%s%s%s",
                  piccolo_text(strings, mode == GuestSessionMode::link ? Str::guests_mode_link_help : Str::guests_mode_stream_help),
                  session->live ? " " : "", session->live ? piccolo_text(strings, Str::guests_mode_live_help) : "");
}

void guest_window_link_count(const GuestWindowState* state, char* out, size_t out_size)
{
    uint32_t seated = 0;
    for (uint32_t peer = 0; peer < NET_MAX_PEERS; peer++)
    {
        seated += state->guests[peer].present && state->guests[peer].netplay_seat != 0 ? 1u : 0u;
    }
    const Localization* strings = state->strings;
    bool full = seated >= NET_GUEST_NETPLAY_SEATS;
    std::snprintf(out, out_size, "%s %u %s %u%s%s", piccolo_text(strings, Str::guests_section), static_cast<unsigned>(seated),
                  piccolo_text(strings, Str::guests_of), static_cast<unsigned>(NET_GUEST_NETPLAY_SEATS), full ? "   " : "",
                  full ? piccolo_text(strings, Str::guests_full) : "");
}

void guest_window_link_role(const GuestWindowState* state, const GuestWindowGuest* guest, char* out, size_t out_size)
{
    const Localization* strings = state->strings;
    Str doing = guest->netplay_ready ? Str::guests_link_playing : Str::guests_link_picking;
    if (guest->netplay_seat == 0)
    {
        std::snprintf(out, out_size, "%s", piccolo_text(strings, doing));
        return;
    }
    std::snprintf(out, out_size, "%s %u · %s", piccolo_text(strings, Str::guests_console),
                  static_cast<unsigned>(guest->netplay_seat + 1u), piccolo_text(strings, doing));
}

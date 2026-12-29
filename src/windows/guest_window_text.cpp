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
    return guest_session_mode_now(session, &state->offered) != GuestSessionMode::stream;
}

bool guest_window_shows_mode(const GuestSession* session, const GuestWindowState* state)
{
    return state->offered.link || state->offered.rollback || session->netplay;
}

GuestSessionMode guest_window_mode(const GuestSession* session, const GuestWindowState* state)
{
    if (session->live)
    {
        return session->live_mode;
    }
    return guest_session_mode_now(session, &state->offered);
}

uint32_t guest_window_modes(const GuestSession* session, const GuestWindowState* state, GuestSessionMode modes[GUEST_WINDOW_MODES])
{
    const GuestSessionMode all[GUEST_WINDOW_MODES] = {GuestSessionMode::stream, GuestSessionMode::link, GuestSessionMode::rollback};
    GuestSessionMode now = guest_window_mode(session, state);
    uint32_t count = 0;
    for (uint32_t i = 0; i < GUEST_WINDOW_MODES; i++)
    {
        if (all[i] == now || guest_session_mode_offered(&state->offered, all[i]))
        {
            modes[count++] = all[i];
        }
    }
    return count;
}

Str guest_window_mode_name(GuestSessionMode mode)
{
    switch (mode)
    {
    case GuestSessionMode::link:
        return Str::guests_mode_link;
    case GuestSessionMode::rollback:
        return Str::guests_mode_rollback;
    case GuestSessionMode::stream:
        break;
    }
    return Str::guests_mode_stream;
}

Str guest_window_mode_text(GuestSessionMode mode)
{
    switch (mode)
    {
    case GuestSessionMode::link:
        return Str::guests_mode_link_help;
    case GuestSessionMode::rollback:
        return Str::guests_mode_rollback_help;
    case GuestSessionMode::stream:
        break;
    }
    return Str::guests_mode_stream_help;
}

Str guest_window_link_tip(const GuestSession* session)
{
    if (session->live_mode == GuestSessionMode::rollback)
    {
        return Str::guests_link_tip_rollback;
    }
    return session->netplay ? Str::guests_link_tip_netplay : Str::guests_link_tip;
}

void guest_window_set_room(const GuestSession* session, GuestWindowState* state)
{
    state->players = guest_window_mode(session, state) == GuestSessionMode::rollback;
    state->room_seats = state->players ? GUEST_SESSION_ROLLBACK_SEATS : NET_GUEST_NETPLAY_SEATS;
}

void guest_window_mode_help(const GuestSession* session, const GuestWindowState* state, char* out, size_t out_size)
{
    const Localization* strings = state->strings;
    GuestSessionMode mode = guest_window_mode(session, state);
    std::snprintf(out, out_size, "%s%s%s",
                  piccolo_text(strings, guest_window_mode_text(mode)),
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
    bool full = seated >= state->room_seats;
    std::snprintf(out, out_size, "%s %u %s %u%s%s", piccolo_text(strings, Str::guests_section), static_cast<unsigned>(seated),
                  piccolo_text(strings, Str::guests_of), static_cast<unsigned>(state->room_seats), full ? "   " : "",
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
    std::snprintf(out, out_size, "%s %u · %s", piccolo_text(strings, state->players ? Str::guests_player : Str::guests_console),
                  static_cast<unsigned>(guest->netplay_seat + 1u), piccolo_text(strings, doing));
}

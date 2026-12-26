#pragma once

// Who plays while a network session is on (Andrés, 2026-12-25, after Nintendo
// Switch Online's; mockup docs/mockups/session-widget): a small column at the
// top left, on the black beside the picture, or a row under the picture on a
// screen held upright. One player per port: the initial on the port's color
// (the theme's players'), P1 and, for one that plays from another device, its
// connection's bars (port_indicators.h's). Who watches from another device,
// with no port, comes after them on grey, with TV for a port. Somebody
// coming, leaving or changing port shows the names for a few seconds.
//
// It shows while a remote device plays or watches. When the only player is the
// owner, on another device of theirs, it goes after a few seconds more: they
// know what they are doing (Andrés, 2026-12-25). SHOW PLAYERS (F12) brings it
// at any time, over a game with no session too: names, small, gone.
//
// Who is where and the pings are PORT MANAGER's own columns (ports_view.h), so
// both say the same. The names are people's, not controllers' (Andrés,
// 2026-12-25): each device's USERNAME, or its own name without one. No
// avatars: arbitrary pictures invite abuse.
//
// Split like every widget: session_widget_update follows the ports and the
// clock (no GUI), session_widget_draw draws it.

#include <cstdint>

#include "device_name.h"
#include "ports_view.h"
#include "retro_ui_font.h"

constexpr uint64_t SESSION_WIDGET_NAMES_MS = 4000;    // the names stay this long after a change
constexpr uint64_t SESSION_WIDGET_SMALL_MS = 10000;   // ...and, where it goes, without them this long
constexpr size_t   SESSION_WIDGET_NAME_SIZE = NET_USER_NAME_SIZE;
constexpr uint32_t SESSION_WIDGET_WATCHERS_MAX = 4;   // badges; with more, the last one says how many

struct SessionWidgetPlayer
{
    bool     plays = false;
    bool     remote = false;       // from another device: its connection's bars
    bool     ping_known = false;
    uint32_t ping_ms = 0;
    char     name[SESSION_WIDGET_NAME_SIZE] = {};
};

// Who is on another device, by name.
struct SessionWidgetPeople
{
    char     players[PORTS_VIEW_MAX_PORTS][SESSION_WIDGET_NAME_SIZE] = {};   // by port ("": nobody)
    bool     playing = false;   // one of them has a port
    uint32_t watching = 0;   // those that get the picture and have no port: may be more than the names kept
    char     watchers[SESSION_WIDGET_WATCHERS_MAX][SESSION_WIDGET_NAME_SIZE] = {};
    bool     guests = false;   // an invited guest plays or watches: a lone player isn't the owner
};

struct SessionWidget
{
    bool                shown = false;
    bool                names = false;   // with the names
    bool                asked = false;   // it shows because SHOW PLAYERS was pressed
    bool                session = false; // a remote device plays or watches
    SessionWidgetPlayer players[PORTS_VIEW_MAX_PORTS];   // by port
    uint32_t            watching = 0;
    char                watchers[SESSION_WIDGET_WATCHERS_MAX][SESSION_WIDGET_NAME_SIZE] = {};
    uint64_t            changed_ms = 0;  // who plays changed: the names from here
    uint64_t            asked_ms = 0;    // SHOW PLAYERS was pressed (0: not since it went)
};

// One more who plays on `port`, or who watches.
void session_widget_add_player(SessionWidgetPeople* people, uint32_t port, const char* name);
void session_widget_add_watcher(SessionWidgetPeople* people, const char* name);
// Every frame, after the ports' columns are up to date. `here`: the name of
// whoever plays on this machine.
void session_widget_update(SessionWidget* widget, const PortsView* ports, const SessionWidgetPeople* people, const char* here,
                           uint64_t now_ms);
// SHOW PLAYERS.
void session_widget_show(SessionWidget* widget, uint64_t now_ms);

// What it shows from the rest of the program.
struct SessionWidgetView
{
    bool        shown = false;
    const char* port = "P%u";         // the port's short name, in the player's language
    const char* watching = "TV";      // ...and what one that watches has there
    bool        row = false;          // side by side (upright), else under each other
    float       top = 0.0f;           // window pixels: where it starts
    float       width = 0.0f;         // the screen's
    float       picture_left = 0.0f;  // the picture starts here: over it, the badges are see-through
};

void session_widget_draw(const SessionWidget* widget, const SessionWidgetView* view, RetroUiFont* pixel_font, int32_t scale);

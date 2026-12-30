// Who the session widget shows (session_widget.h), with no window: nothing
// while everyone plays here; a remote device on a port, or one that watches,
// brings it, with the players here too; a port shows the remote device before
// who plays there from here; everybody by their own name, never a
// controller's; the names show again when somebody comes or leaves, not when
// a ping changes; a long name is cut between characters. Alone on another
// device it goes after 14 s; SHOW PLAYERS brings it for as long.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstring>
#include <string>

#include "session_widget.h"
#include "test_check.h"

constexpr const char* HERE = "PC-1";

static void add(PortsView* ports, uint32_t port, uint32_t key, const char* controller, bool remote)
{
    PortsViewChip chip;
    chip.key = key;
    chip.label = controller;
    chip.has_ping = remote;
    ports->ports[port].chips.push_back(chip);
}

static bool named(const SessionWidget* widget, uint32_t port, const char* name)
{
    return widget->players[port].plays && std::strcmp(widget->players[port].name, name) == 0;
}

// NETPLAY: a guest's room stays small for as long as somebody else plays, here pressed START or not.
static void test_netplay_stays()
{
    SessionWidget widget;
    PortsView ports;
    SessionWidgetPeople people;
    ports.port_count = 2;
    add(&ports, 0, 0xFFFFFF00u, "PC-2", true);
    session_widget_add_player(&people, 0, "PC-2");
    people.guests = true;
    session_widget_update(&widget, &ports, &people, HERE, 1000);
    check(widget.shown && widget.names && named(&widget, 0, "PC-2"), "netplay: the host shows on port 1, names first");
    add(&ports, 1, 1, "Gamepad", false);
    session_widget_update(&widget, &ports, &people, HERE, 2000);
    check(named(&widget, 1, HERE), "netplay: we are on port 2");
    session_widget_update(&widget, &ports, &people, HERE, 3600000);
    check(widget.shown && !widget.names, "netplay: small an hour later");
    people = SessionWidgetPeople{};
    ports.ports[0].chips.clear();
    session_widget_update(&widget, &ports, &people, HERE, 3600050);
    check(!widget.shown, "netplay: gone with the other player");
}

static void test_who()
{
    SessionWidget widget;
    PortsView ports;
    SessionWidgetPeople people;
    ports.port_count = 4;
    add(&ports, 0, 1, "Keyboard", false);
    session_widget_update(&widget, &ports, &people, HERE, 1000);
    check(!widget.shown, "who: nothing while everyone plays here");

    add(&ports, 1, 2, "Gamepad", true);
    session_widget_add_player(&people, 1, "Camila");
    session_widget_update(&widget, &ports, &people, HERE, 2000);
    check(widget.shown && widget.names && widget.changed_ms == 2000, "who: a remote device brings it, names first");
    check(named(&widget, 0, HERE) && !widget.players[0].remote, "who: port 1 is who plays here, not the keyboard");
    check(named(&widget, 1, "Camila") && widget.players[1].remote, "who: port 2 is the remote player");
    check(!widget.players[2].plays, "who: nobody on port 3");

    ports.ports[1].chips[0].ping_known = true;
    ports.ports[1].chips[0].ping_ms = 20;
    session_widget_update(&widget, &ports, &people, HERE, 9000);
    check(widget.players[1].ping_ms == 20 && widget.changed_ms == 2000, "who: a ping brings no names");

    add(&ports, 0, 3, "Gamepad", true);
    session_widget_add_player(&people, 0, "Leo");
    session_widget_update(&widget, &ports, &people, HERE, 10000);
    check(named(&widget, 0, "Leo") && widget.changed_ms == 10000, "who: a remote device goes before who plays here");

    ports.ports[0].chips.pop_back();
    ports.ports[1].chips[0].gone = true;
    session_widget_update(&widget, &ports, &people, HERE, 11000);
    check(!widget.shown && !widget.players[1].plays, "who: the last remote device leaves, it goes");
}

static void test_name()
{
    SessionWidgetPeople people;
    std::string name(SESSION_WIDGET_NAME_SIZE - 2, 'A');
    name += "\xC3\x91";   // two bytes: only one is left
    session_widget_add_player(&people, 0, name.c_str());
    check(std::strlen(people.players[0]) == SESSION_WIDGET_NAME_SIZE - 2, "name: cut between characters");
    session_widget_add_player(&people, PORTS_VIEW_MAX_PORTS, "X");   // (no such port: nothing)
}

static void test_times()
{
    // The owner alone on another device: names, small, gone; a second player keeps it.
    SessionWidget widget;
    PortsView ports;
    SessionWidgetPeople people;
    ports.port_count = 4;
    add(&ports, 0, 1, "Gamepad", true);
    session_widget_add_player(&people, 0, "Ana");
    session_widget_update(&widget, &ports, &people, HERE, 1000);
    check(widget.shown && widget.names, "alone: the names first");
    session_widget_update(&widget, &ports, &people, HERE, 6000);
    check(widget.shown && !widget.names, "alone: then small");
    session_widget_update(&widget, &ports, &people, HERE, 15000);
    check(!widget.shown, "alone: gone 14 s later");
    people.guests = true;
    session_widget_update(&widget, &ports, &people, HERE, 15100);
    check(widget.shown && !widget.names, "alone: a guest's stays");
    people.guests = false;
    session_widget_show(&widget, 20000);
    session_widget_update(&widget, &ports, &people, HERE, 20000);
    check(widget.shown && widget.names && widget.asked, "SHOW PLAYERS: the names");
    session_widget_update(&widget, &ports, &people, HERE, 25000);
    check(widget.shown && !widget.names, "SHOW PLAYERS: small");
    session_widget_update(&widget, &ports, &people, HERE, 34000);
    check(!widget.shown && !widget.asked, "SHOW PLAYERS: gone");
    add(&ports, 1, 2, "Gamepad", true);
    session_widget_add_player(&people, 1, "Leo");
    session_widget_update(&widget, &ports, &people, HERE, 40000);
    session_widget_update(&widget, &ports, &people, HERE, 90000);
    check(widget.shown && !widget.names, "two players: it stays");

    // No session: only when asked.
    PortsView here;
    SessionWidgetPeople nobody;
    here.port_count = 4;
    add(&here, 0, 3, "Pad", false);
    session_widget_update(&widget, &here, &nobody, HERE, 100000);
    check(!widget.shown, "no session: nothing");
    session_widget_show(&widget, 101000);
    session_widget_update(&widget, &here, &nobody, HERE, 101000);
    check(widget.shown && widget.names && named(&widget, 0, HERE), "no session: SHOW PLAYERS shows who plays here");
}

static void test_watchers()
{
    SessionWidget widget;
    PortsView ports;
    SessionWidgetPeople people;
    SessionWidgetPeople nobody;
    ports.port_count = 4;
    add(&ports, 0, 1, "Pad", false);
    people.guests = true;
    session_widget_add_watcher(&people, "Moto G");
    session_widget_update(&widget, &ports, &people, HERE, 1000);
    check(widget.shown && widget.names && widget.watching == 1 && std::strcmp(widget.watchers[0], "Moto G") == 0,
          "watchers: one brings it, with its name");
    session_widget_update(&widget, &ports, &people, HERE, 60000);
    check(widget.shown && !widget.names, "watchers: it stays, small");
    for (uint32_t i = 0; i < SESSION_WIDGET_WATCHERS_MAX; i++)
    {
        session_widget_add_watcher(&people, "iPad");
    }
    session_widget_update(&widget, &ports, &people, HERE, 61000);
    check(widget.names && widget.watching == SESSION_WIDGET_WATCHERS_MAX + 1, "watchers: all counted, past the names kept");
    session_widget_update(&widget, &ports, &nobody, HERE, 62000);
    check(!widget.shown, "watchers: the last one leaves, it goes");
}

int main()
{
    test_who();
    test_netplay_stays();
    test_name();
    test_times();
    test_watchers();
    return test_result("session widget");
}

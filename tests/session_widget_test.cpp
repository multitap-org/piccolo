// Who the session widget shows (session_widget.h), with no window: nothing
// while everyone plays here; a remote device on a port brings it, with the
// players here too; a port says the remote device before the pad, the pad
// before the keyboard; the names show again when somebody comes or leaves,
// not when a ping changes; a long name is cut between characters.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstring>
#include <string>

#include "session_widget.h"
#include "test_check.h"

static void add(PortsView* ports, uint32_t port, uint32_t key, const char* name, bool remote, bool keyboard)
{
    PortsViewChip chip;
    chip.key = key;
    chip.label = name;
    chip.has_ping = remote;
    chip.adds = keyboard;
    ports->ports[port].chips.push_back(chip);
}

static void test_who()
{
    SessionWidget widget;
    PortsView ports;
    ports.port_count = 4;
    add(&ports, 0, 1, "Keyboard", false, true);
    add(&ports, 0, 2, "Pad", false, false);
    session_widget_update(&widget, &ports, 1000);
    check(!widget.shown, "who: nothing while everyone plays here");

    add(&ports, 1, 3, "Pixel 8", true, false);
    session_widget_update(&widget, &ports, 2000);
    check(widget.shown && widget.changed_ms == 2000, "who: a remote device brings it, names first");
    check(widget.players[0].plays && !widget.players[0].remote && std::strcmp(widget.players[0].name, "Pad") == 0,
          "who: port 1 is the pad, not the keyboard");
    check(widget.players[1].remote && std::strcmp(widget.players[1].name, "Pixel 8") == 0, "who: port 2 is the device");
    check(!widget.players[2].plays, "who: nobody on port 3");

    ports.ports[1].chips[0].ping_known = true;
    ports.ports[1].chips[0].ping_ms = 20;
    session_widget_update(&widget, &ports, 9000);
    check(widget.players[1].ping_ms == 20 && widget.changed_ms == 2000, "who: a ping brings no names");

    add(&ports, 0, 4, "Tablet", true, false);
    session_widget_update(&widget, &ports, 10000);
    check(widget.players[0].remote && widget.changed_ms == 10000, "who: a remote device goes before the pad");

    ports.ports[0].chips.pop_back();
    ports.ports[1].chips[0].gone = true;
    session_widget_update(&widget, &ports, 11000);
    check(!widget.shown && !widget.players[1].plays, "who: the last remote device leaves, it goes");
}

static void test_name()
{
    SessionWidget widget;
    PortsView ports;
    ports.port_count = 1;
    std::string name(SESSION_WIDGET_NAME_MAX - 2, 'A');
    name += "\xC3\x91\xC3\x91";   // two of two bytes: only one byte of room is left
    add(&ports, 0, 1, name.c_str(), true, false);
    session_widget_update(&widget, &ports, 1000);
    check(std::strlen(widget.players[0].name) == SESSION_WIDGET_NAME_MAX - 2, "name: cut between characters");
}

int main()
{
    test_who();
    test_name();
    return test_result("session widget");
}

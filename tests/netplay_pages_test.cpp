// NETPLAY's pages in the one panel (netplay_pages.h), no GUI: where BACK goes,
// and the page following what this device is doing.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstring>

#include "netplay_pages.h"
#include "test_check.h"

static bool on(const NetplayPanel* panel, NetplayPage page, NetplayPage from)
{
    return panel->page == page && panel->from == from;
}

static void test_back()
{
    NetplayPanel panel;
    netplay_panel_open(&panel, NetplayPage::host);
    check(panel.opening && !netplay_panel_back(&panel), "HOST THIS GAME: BACK leaves NETPLAY");
    netplay_panel_show(&panel, NetplayPage::mode);
    check(panel.page_changed && on(&panel, NetplayPage::mode, NetplayPage::none), "MODE: from its first row");
    check(netplay_panel_back(&panel) && on(&panel, NetplayPage::host, NetplayPage::mode), "... and back on MODE's row");

    netplay_panel_open(&panel, NetplayPage::rooms);
    netplay_panel_show(&panel, NetplayPage::filter);
    netplay_panel_show(&panel, NetplayPage::filter_core);
    check(netplay_panel_lists_rooms(&panel), "the lists are asked for in FILTER too");
    check(netplay_panel_back(&panel) && on(&panel, NetplayPage::filter, NetplayPage::filter_core), "CORE: FILTER");
    check(netplay_panel_back(&panel) && on(&panel, NetplayPage::rooms, NetplayPage::filter), "FILTER: the rooms");
    check(!netplay_panel_back(&panel), "the rooms: out");
}

static void test_follow()
{
    NetplayPanel panel;
    netplay_panel_open(&panel, NetplayPage::none);
    netplay_panel_follow(&panel, NetplayView::looking, true);
    check(panel.page == NetplayPage::rooms, "nothing up: JOIN A ROOM");

    netplay_panel_open(&panel, NetplayPage::host);
    netplay_panel_show(&panel, NetplayPage::mode);
    panel.page_changed = false;
    netplay_panel_follow(&panel, NetplayView::looking, true);
    check(panel.page == NetplayPage::mode && !panel.page_changed, "a page that fits stays");
    check(!netplay_panel_lists_rooms(&panel), "no lists there");
    netplay_panel_follow(&panel, NetplayView::looking, false);
    check(panel.page == NetplayPage::rooms, "the game closed: nothing to host");

    netplay_panel_open(&panel, NetplayPage::host);
    netplay_panel_follow(&panel, NetplayView::hosting, true);
    check(on(&panel, NetplayPage::our_room, NetplayPage::none), "the room is created: YOUR ROOM");
    netplay_panel_show(&panel, NetplayPage::seats);
    netplay_panel_follow(&panel, NetplayView::hosting, true);
    check(panel.page == NetplayPage::seats, "its pages stay");
    netplay_panel_follow(&panel, NetplayView::looking, true);
    check(panel.page == NetplayPage::host, "it was closed: HOST THIS GAME");

    netplay_panel_open(&panel, NetplayPage::rooms);
    netplay_panel_follow(&panel, NetplayView::joining, false);
    check(panel.page == NetplayPage::joining, "a room is picked");
    netplay_panel_follow(&panel, NetplayView::looking, false);
    check(panel.page == NetplayPage::rooms, "CANCEL: the rooms again");
    netplay_panel_follow(&panel, NetplayView::guest, true);
    check(panel.page == NetplayPage::their_room, "in the room");
    netplay_panel_follow(&panel, NetplayView::looking, true);
    check(panel.page == NetplayPage::rooms, "LEAVE ROOM: the rooms again");
}

static void test_player()
{
    static NetplayRoomState room;
    NetplayPanel panel;
    netplay_panel_open(&panel, NetplayPage::our_room);
    check(netplay_panel_guest(&panel, &room) == nullptr, "no player yet");
    room.guests[2].present = true;
    std::memset(room.guests[2].key, 7, NET_KEY_SIZE);
    netplay_panel_show_player(&panel, 2, room.guests[2].key);
    check(panel.page == NetplayPage::player && netplay_panel_guest(&panel, &room) == &room.guests[2], "its page");
    room.guests[2].key[0] = 8;
    check(netplay_panel_guest(&panel, &room) == nullptr, "another device took its place: not that one");
    room.guests[2].key[0] = 7;
    room.guests[2].present = false;
    check(netplay_panel_guest(&panel, &room) == nullptr, "it left");
    check(netplay_panel_back(&panel) && on(&panel, NetplayPage::our_room, NetplayPage::player), "BACK: its row");
}

int main()
{
    test_back();
    test_follow();
    test_player();
    return test_result("netplay pages");
}

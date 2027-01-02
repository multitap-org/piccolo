// NETPLAY's pages in the one panel (netplay_pages.h).

#include "netplay_pages.h"

#include <cstring>

NetplayPage netplay_page_parent(NetplayPage page)
{
    switch (page)
    {
    case NetplayPage::mode:
    case NetplayPage::place:
        return NetplayPage::host;
    case NetplayPage::filter:
        return NetplayPage::rooms;
    case NetplayPage::filter_game:
    case NetplayPage::filter_core:
    case NetplayPage::filter_mode:
    case NetplayPage::filter_ping:
        return NetplayPage::filter;
    case NetplayPage::qr:
    case NetplayPage::seats:
    case NetplayPage::player:
        return NetplayPage::our_room;
    case NetplayPage::none:
    case NetplayPage::host:
    case NetplayPage::rooms:
    case NetplayPage::joining:
    case NetplayPage::our_room:
    case NetplayPage::their_room:
        break;
    }
    return NetplayPage::none;
}

// The page a page belongs to: HOST THIS GAME, JOIN A ROOM, or a room's.
static NetplayPage root_of(NetplayPage page)
{
    NetplayPage parent = netplay_page_parent(page);
    while (parent != NetplayPage::none)
    {
        page = parent;
        parent = netplay_page_parent(page);
    }
    return page;
}

void netplay_panel_open(NetplayPanel* panel, NetplayPage page)
{
    panel->page = page;
    panel->from = NetplayPage::none;
    panel->opening = true;
    panel->join_focus = NetplayJoinFocus::none;
}

void netplay_panel_show(NetplayPanel* panel, NetplayPage page)
{
    // The focus goes to the row of the page left only on the way up to it.
    panel->from = netplay_page_parent(panel->page) == page ? panel->page : NetplayPage::none;
    panel->page = page;
    panel->page_changed = true;
}

void netplay_panel_show_player(NetplayPanel* panel, uint32_t peer, const uint8_t* key)
{
    panel->peer = peer;
    std::memcpy(panel->peer_key, key, NET_KEY_SIZE);
    netplay_panel_show(panel, NetplayPage::player);
}

const NetplayRoomGuest* netplay_panel_guest(const NetplayPanel* panel, const NetplayRoomState* room)
{
    if (panel->peer >= NET_MAX_PEERS)
    {
        return nullptr;
    }
    const NetplayRoomGuest* guest = &room->guests[panel->peer];
    bool same = guest->present && std::memcmp(guest->key, panel->peer_key, NET_KEY_SIZE) == 0;
    return same ? guest : nullptr;
}

bool netplay_panel_back(NetplayPanel* panel)
{
    NetplayPage parent = netplay_page_parent(panel->page);
    if (parent == NetplayPage::none)
    {
        return false;
    }
    netplay_panel_show(panel, parent);
    return true;
}

void netplay_panel_follow(NetplayPanel* panel, NetplayView view, bool game)
{
    NetplayPage root = root_of(panel->page);
    NetplayPage wanted = root;
    switch (view)
    {
    case NetplayView::looking:
        if (root == NetplayPage::our_room)
        {
            wanted = NetplayPage::host;   // it was closed: it may be created again
        }
        else if (root != NetplayPage::host)
        {
            wanted = NetplayPage::rooms;
        }
        if (wanted == NetplayPage::host && !game)
        {
            wanted = NetplayPage::rooms;
        }
        break;
    case NetplayView::joining:
        wanted = NetplayPage::joining;
        break;
    case NetplayView::hosting:
        wanted = NetplayPage::our_room;
        break;
    case NetplayView::guest:
        wanted = NetplayPage::their_room;
        break;
    }
    if (wanted != root)
    {
        netplay_panel_show(panel, wanted);
    }
}

bool netplay_panel_lists_rooms(const NetplayPanel* panel)
{
    return root_of(panel->page) == NetplayPage::rooms;
}

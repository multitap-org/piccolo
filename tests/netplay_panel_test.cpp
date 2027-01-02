// NETPLAY's pages drawn in the one panel (netplay_panel.h) and driven by keys
// (as a gamepad's are), with ImGui and no window or GPU: every page puts the
// focus on a row, and what a press does.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <vector>

#include "headless_imgui.h"
#include "imgui.h"
#include "netplay_panel.h"
#include "test_check.h"

struct Shown
{
    Localization       strings;
    NetplayWindow      window;
    NetplayWindowState state;
    GuestSession       session;
    std::vector<GameRoom> rooms;
    NetplayWindowAction   action;   // the last frame's with something in it
};

static bool says_something(const NetplayWindowAction* action)
{
    return action->press != NetplayWindowPress::none || action->hosted.press != NetplayRoomPress::none ||
           action->hosted.seats_changed || action->hosted.mode_changed || action->hosted.public_changed || action->hosted.kick ||
           action->hosted.answer || action->level_tab >= 0;
}

static void frame(Shown* shown)
{
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::NewFrame();
    NetplayWindowAction action;
    netplay_panel_draw(&shown->window, &shown->state, ImGui::GetFont(), 1, &action);
    ImGui::Render();
    if (says_something(&action))
    {
        shown->action = action;
    }
}

static void settle(Shown* shown)
{
    for (uint32_t i = 0; i < 4; i++)
    {
        frame(shown);
    }
}

static void press(Shown* shown, ImGuiKey key)
{
    shown->action = NetplayWindowAction{};
    ImGui::GetIO().AddKeyEvent(key, true);
    frame(shown);
    ImGui::GetIO().AddKeyEvent(key, false);
    settle(shown);
}

static void open_page(Shown* shown, NetplayPage page)
{
    shown->window.open = true;
    shown->window.panel.on = true;
    netplay_panel_open(&shown->window.panel, page);
    settle(shown);
}

static void fill(Shown* shown)
{
    NetplayWindowState* state = &shown->state;
    state->strings = &shown->strings;
    state->session = &shown->session;
    state->rooms = &shown->rooms;
    state->rooms_offered = true;
    std::snprintf(shown->session.title, sizeof(shown->session.title), "A GAME");
    state->running_game = "A GAME";
    state->running_core = "A CORE";
    state->room.strings = &shown->strings;
    state->room.network = true;
    state->room.network_enabled = true;
    state->room.game = true;
    state->room.internet = true;
    GameRoom room;
    std::snprintf(room.host, sizeof(room.host), "HOST");
    room.seats_free = 1;
    shown->rooms.push_back(room);
    NetplayRoomGuest* guest = &state->room.guests[1];
    guest->present = true;
    guest->port = 1;
    std::memset(guest->key, 5, NET_KEY_SIZE);
    std::snprintf(guest->name, sizeof(guest->name), "GUEST");
    std::snprintf(state->join.host, sizeof(state->join.host), "HOST");
    std::snprintf(state->join.room.core.library_name, sizeof(state->join.room.core.library_name), "A CORE");
    state->join.room_known = true;
    state->join.core = NetplayCoreStep::missing;
    state->guest.room.seats = 1;
}

static void test_focus(Shown* shown)
{
    const NetplayPage pages[] = {NetplayPage::host, NetplayPage::mode, NetplayPage::place, NetplayPage::rooms,
                                 NetplayPage::filter, NetplayPage::filter_game, NetplayPage::filter_core, NetplayPage::filter_mode,
                                 NetplayPage::filter_ping, NetplayPage::joining, NetplayPage::our_room, NetplayPage::seats,
                                 NetplayPage::their_room};
    for (uint32_t i = 0; i < sizeof(pages) / sizeof(pages[0]); i++)
    {
        open_page(shown, pages[i]);
        char what[64];
        std::snprintf(what, sizeof(what), "page %u: a row has the focus", static_cast<unsigned>(pages[i]));
        check(shown->window.panel.page == pages[i] && !shown->window.panel.side.focus_first, what);
    }
}

static void test_host(Shown* shown)
{
    NetplayPanel* panel = &shown->window.panel;
    open_page(shown, NetplayPage::host);
    press(shown, ImGuiKey_Enter);
    check(panel->page == NetplayPage::mode, "MODE opens its list");
    press(shown, ImGuiKey_Enter);
    check(panel->page == NetplayPage::host && shown->action.hosted.mode_changed, "a mode is chosen: HOST THIS GAME again");
    press(shown, ImGuiKey_DownArrow);
    press(shown, ImGuiKey_RightArrow);
    check(shown->action.hosted.seats_changed && shown->action.hosted.players == shown->session.players + 1, "RIGHT: one player more");
    press(shown, ImGuiKey_LeftArrow);
    check(shown->action.hosted.seats_changed && shown->action.hosted.players == shown->session.players - 1, "LEFT: one less");
    press(shown, ImGuiKey_Enter);
    check(!shown->action.hosted.seats_changed, "A: nothing to open");
    press(shown, ImGuiKey_DownArrow);
    press(shown, ImGuiKey_DownArrow);
    press(shown, ImGuiKey_DownArrow);
    press(shown, ImGuiKey_Enter);
    check(shown->action.hosted.press == NetplayRoomPress::create, "CREATE ROOM is under ROOM");
}

static void test_room(Shown* shown)
{
    NetplayPanel* panel = &shown->window.panel;
    open_page(shown, NetplayPage::our_room);
    for (uint32_t i = 0; i < 3; i++)
    {
        press(shown, ImGuiKey_DownArrow);   // SHOW QR, this device, the guest
    }
    press(shown, ImGuiKey_Enter);
    check(panel->page == NetplayPage::player && panel->peer == 1, "a guest opens its page");
    press(shown, ImGuiKey_Enter);
    check(shown->action.hosted.kick && shown->action.hosted.kick_peer == 1 && panel->page == NetplayPage::our_room, "KICK, and the room again");
    shown->state.room.guests[1].present = false;
    netplay_panel_show_player(panel, 1, shown->state.room.guests[1].key);
    settle(shown);
    check(panel->page == NetplayPage::our_room && !panel->side.focus_first, "it left: the room, with the focus on a row");
}

static void test_join(Shown* shown)
{
    open_page(shown, NetplayPage::rooms);
    press(shown, ImGuiKey_DownArrow);
    press(shown, ImGuiKey_Enter);
    check(shown->action.press == NetplayWindowPress::pick_room && std::strcmp(shown->action.room.host, "HOST") == 0, "a room opens with one press");

    NetplayJoinState* join = &shown->state.join;
    open_page(shown, NetplayPage::joining);
    press(shown, ImGuiKey_Enter);
    check(shown->action.press == NetplayWindowPress::get_core, "the core first");
    join->core = NetplayCoreStep::outdated;
    join->core_here = true;
    join->may_pick = true;
    settle(shown);
    press(shown, ImGuiKey_Enter);
    check(shown->action.press == NetplayWindowPress::pick_game, "a core of another version joins: the game's turn");
    press(shown, ImGuiKey_DownArrow);
    press(shown, ImGuiKey_Enter);
    check(shown->action.press == NetplayWindowPress::get_core, "...with its UPDATE under it");
    join->core = NetplayCoreStep::failed;
    press(shown, ImGuiKey_UpArrow);
    press(shown, ImGuiKey_Enter);
    check(shown->action.press == NetplayWindowPress::pick_game, "...also when the update failed");
    open_page(shown, NetplayPage::joining);
    join->core = NetplayCoreStep::ready;
    join->core_here = false;
    settle(shown);
    press(shown, ImGuiKey_Enter);
    check(shown->action.press == NetplayWindowPress::pick_game, "with the host's core too");
    std::snprintf(join->game, sizeof(join->game), "A GAME");
    join->may_join = true;
    settle(shown);
    press(shown, ImGuiKey_Enter);
    check(shown->action.press == NetplayWindowPress::join, "then JOIN ROOM");
}

int main()
{
    headless_imgui_begin(480.0f, 400.0f);
    static Shown shown;
    fill(&shown);
    open_page(&shown, NetplayPage::host);
    press(&shown, ImGuiKey_DownArrow);   // the keys drive from now on
    test_focus(&shown);
    test_host(&shown);
    test_join(&shown);
    test_room(&shown);
    return test_result("netplay panel");
}

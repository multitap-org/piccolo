// Checks the QUICK MENU's sublists (quick_menu_pages.cpp), no GUI: where BACK
// goes, PAIRING's pages following the process, and which style draws it.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>

#include "quick_menu.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void test_back()
{
    static QuickMenu menu;
    menu = QuickMenu{};
    menu.open = true;
    menu.page = QuickMenuPage::picture;
    check(!quick_menu_has_back(&menu) && !quick_menu_back(&menu), "a tab: BACK closes the panel");
    quick_menu_open_sub(&menu, QuickMenuSub::settings);
    quick_menu_open_picker(&menu, QuickMenuPicker::filter, 0);
    check(quick_menu_back(&menu) && menu.picker == QuickMenuPicker::none && menu.sub == QuickMenuSub::settings,
          "the list first");
    check(menu.back_to == QuickMenuPicker::filter, "the focus goes back to its row");
    check(quick_menu_back(&menu) && menu.sub == QuickMenuSub::none && menu.sub_from == QuickMenuSub::settings, "then the sublist");

    menu.page = QuickMenuPage::remote;
    menu.ask_from = QuickMenuSub::device;
    const QuickMenuSub subs[] = {QuickMenuSub::unsigned_build, QuickMenuSub::device, QuickMenuSub::pairing, QuickMenuSub::none};
    quick_menu_open_sub(&menu, subs[0]);
    for (uint32_t i = 1; i < 4; i++)
    {
        quick_menu_back(&menu);
        check(menu.sub == subs[i], "the question, the device, PAIRING, the tab");
    }
    quick_menu_open_sub(&menu, QuickMenuSub::guest);
    quick_menu_back(&menu);
    check(menu.sub == QuickMenuSub::invite, "a guest: INVITE");
    check(!menu.pair_cancel, "nothing of a pairing was left");
}

static void test_pairing()
{
    static QuickMenu menu;
    menu = QuickMenu{};
    PairWindow window;
    Pairing pairing;
    menu.open = true;
    menu.page = QuickMenuPage::remote;
    quick_menu_open_sub(&menu, QuickMenuSub::pairing);
    check(quick_menu_pairing_up(&menu) && !quick_menu_pair_process_up(&menu), "PAIRING: the devices, no process");
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::pairing, "nothing to follow there");

    quick_menu_open_sub(&menu, QuickMenuSub::discover);
    window.panel = true;
    window.mode = PairMode::device;
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::discover, "PAIR A DEVICE: its list");
    pairing.try_.step = NetPairStep::typing;
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::typing, "a device picked: its code");
    pairing.try_.step = NetPairStep::checking;
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::typing, "checking: the same page");

    check(quick_menu_back(&menu) && menu.sub == QuickMenuSub::discover && menu.pair_cancel, "BACK there gives the try up");
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::discover, "... and stays on the list until it is");
    menu.pair_cancel = false;

    pairing.try_.step = NetPairStep::done;
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::paired, "paired");
    menu.ask_from = QuickMenuSub::paired;
    quick_menu_open_sub(&menu, QuickMenuSub::unsigned_build);
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::unsigned_build && quick_menu_pair_process_up(&menu), "the question over it stays");
    pairing.try_.step = NetPairStep::list;
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::discover, "the try ended under the question: it goes");

    window.mode = PairMode::code;
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::code, "a device paired with us: GENERATE PAIRING CODE's page");
    window.panel = false;
    quick_menu_follow_pairing(&menu, &window, &pairing);
    check(menu.sub == QuickMenuSub::pairing, "PAIR's window took it, or it ended: PAIRING");
    quick_menu_open_sub(&menu, QuickMenuSub::code);
    menu.page = QuickMenuPage::list;
    check(!quick_menu_pair_process_up(&menu), "another tab: the process isn't shown");
}

static void test_typing()
{
    PairWindow window;
    for (uint32_t i = 0; i < NET_PAIR_CODE_DIGITS + 3; i++)
    {
        quick_menu_type_digit(&window, i % 10);
    }
    check(std::strlen(window.typed) == NET_PAIR_CODE_DIGITS && window.typed[1] == '1', "nine digits, no more");
    quick_menu_type_digit(&window, 12);
    quick_menu_type_delete(&window);
    check(std::strlen(window.typed) == NET_PAIR_CODE_DIGITS - 1, "DELETE takes the last");
    window.typed[0] = '\0';
    quick_menu_type_delete(&window);
    quick_menu_type_digit(&window, 10);
    check(window.typed[0] == '\0', "nothing to delete, and not a digit");
}

// The desktop's window; the panel on a phone, a console or a TV, and on the
// desktop when MENU > DEBUG asks for it.
static void test_style()
{
    check(quick_menu_window_style(false, false, false), "style: the desktop has the window");
    check(!quick_menu_window_style(false, false, true), "style: MENU > DEBUG's PANEL on the desktop");
    check(!quick_menu_window_style(true, false, false), "style: the phone UI has the panel");
    check(!quick_menu_window_style(false, true, false), "style: a console or TV has the panel");
    check(!quick_menu_window_style(true, true, false), "style: a phone UI on a console, the panel");
}

int main()
{
    test_back();
    test_pairing();
    test_typing();
    test_style();
    if (g_failures == 0)
    {
        std::printf("quick menu pages: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

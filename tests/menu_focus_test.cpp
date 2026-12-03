// The main menu by keys (as a gamepad's are), with ImGui and no window or GPU:
// entering a submenu puts the focus on its first entry, on the phone's sidebar
// (mobile_home) and on the desktop's menu bar (retro_ui_menu_bar).

#include <cstdint>
#include <cstdio>

#include "imgui.h"
#include "mobile_home.h"
#include "retro_ui.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

static void no_callback(const ImDrawList* list, const ImDrawCmd* command)
{
    (void)list;
    (void)command;
}

static const RetroUiMenuItem RECENT[] = {{"A GAME", 100, true}};
static const RetroUiMenuItem MANY[] = {{"ONE", 1, true}, {"TWO", 2, true}, {"THREE", 3, true}, {"FOUR", 4, true}};
static const RetroUiMenuItem FEW[] = {{"GREYED", 5, false}, {"DEBUG", 6, true}, {"DEEPER", 0, true, 3}};
static const RetroUiMenuItem INNER[] = {{"FIRST", 7, true}, {"INMOST", 0, true, 4}};
static const RetroUiMenuItem INMOST[] = {{"LAST", 8, true}};

struct Page
{
    bool       desktop = false;
    MobileHome home;
    RetroUiMenu menus[5] = {};   // three on the bar, two that items open
    bool       open_first = false;
    int32_t    picked = RETRO_UI_MENU_NONE;   // kept until read
};

static void frame(Page* page)
{
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::NewFrame();
    if (page->desktop)
    {
        int32_t picked = retro_ui_menu_bar(ImGui::GetFont(), 1, page->menus, 3, page->open_first);
        page->open_first = false;
        page->picked = picked != RETRO_UI_MENU_NONE ? picked : page->picked;
    }
    else
    {
        static Localization strings;
        MobileHomeState state;
        state.strings = &strings;
        state.home_shown = true;
        state.menu_shown = page->home.menu_open;
        state.menus = page->menus;
        state.menu_count = 3;
        MobileHomeAction action;
        mobile_home_draw(&page->home, &state, ImGui::GetFont(), 1, &action);
        mobile_home_apply(&page->home, &action);
        page->picked = action.picked != RETRO_UI_MENU_NONE ? action.picked : page->picked;
    }
    ImGui::Render();
}

static void press(Page* page, ImGuiKey key)
{
    ImGui::GetIO().AddKeyEvent(key, true);
    frame(page);
    ImGui::GetIO().AddKeyEvent(key, false);
    for (int i = 0; i < 6; i++)
    {
        frame(page);
    }
}

int main()
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(400.0f, 400.0f);
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;   // nothing is drawn
    ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest = no_callback;
    ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear = no_callback;
    io.Fonts->AddFontDefault();

    static Page page;
    page.menus[0].label = "RECENT";
    page.menus[0].items = RECENT;
    page.menus[0].item_count = 1;
    page.menus[1].label = "MANY";
    page.menus[1].items = MANY;
    page.menus[1].item_count = 4;
    page.menus[2].label = "FEW";
    page.menus[2].items = FEW;
    page.menus[2].item_count = 3;
    page.menus[3].label = "DEEPER";
    page.menus[3].items = INNER;
    page.menus[3].item_count = 2;
    page.menus[4].label = "INMOST";
    page.menus[4].items = INMOST;
    page.menus[4].item_count = 1;

    // The phone: the second menu's row has the focus; its first usable entry takes it.
    page.home.menu_open = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.home.submenu == 2, "phone: down and A open the second menu");
    press(&page, ImGuiKey_Space);
    check(page.picked == 6, "phone: the focus is on its first usable entry");

    check(page.home.menu_open, "phone: a pick leaves the menu open under what it opens");

    // A menu inside a menu, two levels, and back one at a time.
    page.picked = RETRO_UI_MENU_NONE;
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.home.submenu == 3 && page.picked == RETRO_UI_MENU_NONE, "phone: an item opens its menu");
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.home.submenu == 4, "phone: and one inside it opens its own");
    press(&page, ImGuiKey_Space);
    check(page.picked == 8, "phone: its first entry has the focus");
    check(mobile_home_page_up(&page.home) && page.home.submenu == 3, "phone: back, up one page");
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.home.submenu == 4, "phone: back is on the row that opened it");
    check(mobile_home_page_up(&page.home) && mobile_home_page_up(&page.home) && page.home.submenu == 2,
          "phone: back again, the menu");
    check(mobile_home_page_up(&page.home) && page.home.submenu == 0 && !mobile_home_page_up(&page.home),
          "phone: then the names, the first page: nothing");
    page.home = MobileHome{};

    // The same from a long menu, after moving down in it and coming back.
    page.picked = RETRO_UI_MENU_NONE;
    page.home.menu_open = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.home.submenu == 1, "phone: the menu opens on its first entry");
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_DownArrow);
    mobile_home_page_up(&page.home);   // BACK (app_ui_modes.cpp)
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.home.submenu == 1, "phone: back is on the menu it was in");
    press(&page, ImGuiKey_Space);
    check(page.picked == 1, "phone: in again, the first entry, not the one left");

    // The desktop's bar: down in one menu, then the menu beside it.
    page.desktop = true;
    page.picked = RETRO_UI_MENU_NONE;
    page.menus[0] = page.menus[1];
    page.menus[1] = page.menus[2];
    page.open_first = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_RightArrow);   // to its title
    press(&page, ImGuiKey_Space);        // open
    press(&page, ImGuiKey_Space);
    check(page.picked == 6, "desktop: the menu beside opens on its first usable entry");

    // A menu inside a menu on the bar.
    page.picked = RETRO_UI_MENU_NONE;
    page.menus[0] = page.menus[1];   // the one with DEEPER first
    page.open_first = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_RightArrow);   // into DEEPER
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_RightArrow);   // into INMOST
    press(&page, ImGuiKey_Space);
    check(page.picked == 8, "desktop: a menu inside a menu inside a menu");

    ImGui::DestroyContext();
    if (g_failures == 0)
    {
        std::printf("menu focus: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

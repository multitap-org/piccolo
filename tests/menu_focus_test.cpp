// The main menu by keys (as a gamepad's are), with ImGui and no window or GPU:
// on the phone's one panel (mobile_home: MAIN MENU and TOOLS) the focus starts
// on the first usable row and the foot's tabs switch the level; on the
// desktop's menu bar (retro_ui_menu_bar) entering a submenu puts the focus
// on its first entry.

#include <cstdint>
#include <cstdio>

#include "imgui.h"
#include "menus.h"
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
static const RetroUiMenuItem MANY[] = {{"ONE", 1, true}, {"TWO", 2, true}, {"THREE", 3, true}, {"FOUR", 4, true},
                                       {"CORES", static_cast<int32_t>(MenuAction::cores), true}};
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
    PanelLevel foot = PanelLevel::none;       // ... and the foot tab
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
        state.keys = true;   // the keys drive (a gamepad's)
        MobileHomeAction action;
        mobile_home_draw(&page->home, &state, ImGui::GetFont(), 1, &action);
        mobile_home_apply(&page->home, &action);
        page->picked = action.picked != RETRO_UI_MENU_NONE ? action.picked : page->picked;
        page->foot = action.foot != PanelLevel::none ? action.foot : page->foot;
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
    page.menus[1].item_count = 5;
    page.menus[2].label = "FEW";
    page.menus[2].items = FEW;
    page.menus[2].item_count = 3;
    page.menus[3].label = "DEEPER";
    page.menus[3].items = INNER;
    page.menus[3].item_count = 2;
    page.menus[4].label = "INMOST";
    page.menus[4].items = INMOST;
    page.menus[4].item_count = 1;

    // The phone's MAIN MENU: the menus' items in one list, the focus on the first.
    page.home.menu_open = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.picked == 1, "phone: MAIN MENU opens with the focus on its first row");
    check(page.home.menu_open, "phone: a pick leaves the panel open under what it opens");
    page.picked = RETRO_UI_MENU_NONE;
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.picked == 2, "phone: down, the next row");
    page.picked = RETRO_UI_MENU_NONE;
    for (int i = 0; i < 3; i++)
    {
        press(&page, ImGuiKey_DownArrow);   // THREE, FOUR, then FEW's first: greyed
    }
    press(&page, ImGuiKey_Space);
    check(page.picked == RETRO_UI_MENU_NONE, "phone: a greyed row takes the focus and does nothing (CORES is TOOLS')");
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.picked == 6, "phone: the next menu's rows follow after its heading");

    // The foot: LEFT to the strip (MAIN MENU's tab, lit), down to SETTINGS.
    page.picked = RETRO_UI_MENU_NONE;
    press(&page, ImGuiKey_LeftArrow);
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.foot == PanelLevel::settings, "phone: the foot's SETTINGS tab");

    // TOOLS: the tools alone, the focus on the first.
    mobile_home_show_level(&page.home, true);
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.picked == static_cast<int32_t>(MenuAction::cores), "phone: TOOLS lists the tools, the first has the focus");
    page.home = MobileHome{};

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

// The main menu by keys (as a gamepad's are), with ImGui and no window or GPU:
// on the phone's one panel (mobile_home: MAIN MENU, TOOLS, SETTINGS) the
// focus starts on the first usable row, MAIN MENU keeps LOAD GAME, CLOSE
// GAME, QUIT and PICCOLO's rows only, and the foot's tabs switch the level;
// on the desktop's menu bar (retro_ui_menu_bar) entering a submenu puts the
// focus on its first entry. The levels' lists (panel_levels.h) too. A page
// drawn inside the panel (SETTINGS' on a phone, RetroUiHost): it has the
// focus, LEFT at its edge goes to the strip's open tab, RIGHT back into it.

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "imgui.h"
#include "imgui_internal.h"   // the windows' order
#include "menus.h"
#include "mobile_home.h"
#include "panel_levels.h"
#include "panel_strip.h"
#include "piccolo_settings.h"   // PICCOLO_STATISTICS_OFF
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "test_check.h"

static void no_callback(const ImDrawList* list, const ImDrawCmd* command)
{
    (void)list;
    (void)command;
}

static const RetroUiMenuItem RECENT[] = {{"A GAME", 100, true}};
static int32_t id_of(MenuAction action)
{
    return static_cast<int32_t>(action);
}

static const RetroUiMenuItem MANY[] = {{"LOAD GAME", id_of(MenuAction::load_game), true},
                                       {"RESET", id_of(MenuAction::reset), true},
                                       {"CLOSE GAME", id_of(MenuAction::close_game), true},
                                       {"QUIT", id_of(MenuAction::quit), true},
                                       {"CORES", id_of(MenuAction::cores), true}};
static const RetroUiMenuItem FEW[] = {{"ABOUT", id_of(MenuAction::about), false},
                                      {"DEBUG", id_of(MenuAction::debug_window), true},
                                      {"DEEPER", 0, true, 3}};
static const RetroUiMenuItem INNER[] = {{"FIRST", 1007, true}, {"INMOST", 0, true, 4}};
static const RetroUiMenuItem INMOST[] = {{"LAST", 1008, true}};
static const RetroUiMenuItem PLAYING[] = {{"RESUME", id_of(MenuAction::resume), true},
                                          {"CLOSE GAME", id_of(MenuAction::close_game), true}};

struct Page
{
    bool       desktop = false;
    MobileHome home;
    RetroUiMenu menus[5] = {};   // three on the bar, two that items open
    int32_t    open_menu = RETRO_UI_MENU_NONE;
    int32_t    picked = RETRO_UI_MENU_NONE;   // kept until read
    PanelLevel foot = PanelLevel::none;       // ... and the foot tab
    bool       hosted = false;   // a page drawn in the panel: two buttons
    int32_t    page_pressed = 0; // ... the one pressed (1, 2), kept until read
    bool       covered = false;  // another window in its place (one at a time: ui.cpp's window_shown)
    bool       was_covered = false;
};

static void frame(Page* page)
{
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::NewFrame();
    if (page->desktop)
    {
        int32_t picked = retro_ui_menu_bar(ImGui::GetFont(), 1, page->menus, 3, page->open_menu, RETRO_UI_MENU_NONE, nullptr);
        page->open_menu = RETRO_UI_MENU_NONE;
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
        state.hosted = page->hosted && !page->covered;
        state.hosted_title = "VIDEO";
        state.menu_shown = state.menu_shown || state.hosted;
        MobileHomeAction action;
        mobile_home_draw(&page->home, &state, ImGui::GetFont(), 1, &action);
        if (page->covered)
        {
            RetroUiWindow window;
            window.id = "picker";
            window.title = "CHOOSE FOLDER";
            window.full_screen = true;
            retro_ui_push_theme(ImGui::GetFont(), 1);
            if (retro_ui_window_begin(&window, 1, nullptr))
            {
                retro_ui_button("A FOLDER");
            }
            retro_ui_window_end();
            retro_ui_pop_theme();
        }
        else if (page->hosted)
        {
            retro_ui_window_returns(page->was_covered);
            retro_ui_push_theme(ImGui::GetFont(), 1);
            RetroUiWindow window;
            window.id = "hosted_page";
            window.title = "VIDEO";
            window.host = &page->home.host;
            if (retro_ui_window_begin(&window, 1, nullptr))
            {
                page->page_pressed = retro_ui_button("ONE") ? 1 : page->page_pressed;
                page->page_pressed = retro_ui_button("TWO") ? 2 : page->page_pressed;
            }
            retro_ui_window_end();
            retro_ui_pop_theme();
        }
        page->was_covered = page->covered;
        mobile_home_draw_end(&page->home, ImGui::GetFont(), 1);
        mobile_home_apply(&page->home, &action);
        page->picked = action.picked != RETRO_UI_MENU_NONE ? action.picked : page->picked;
        page->foot = action.foot != PanelLevel::none ? action.foot : page->foot;
    }
    ImGui::Render();
}

// Where a window is among those drawn, back to front (-1: not there).
static int depth_of(const char* name)
{
    const ImGuiContext* context = ImGui::GetCurrentContext();
    for (int i = 0; i < context->Windows.Size; i++)
    {
        if (std::strstr(context->Windows[i]->Name, name) != nullptr)
        {
            return i;
        }
    }
    return -1;
}

static bool panel_over_home()
{
    return depth_of("##mobile_home") >= 0 && depth_of("##mobile_home") < depth_of("##mobile_menu") &&
           depth_of("##mobile_menu") < depth_of("hosted_page");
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

    // GAME > STATISTICS opens SETTINGS' levels, in the setting's order (app_menus counts on it).
    int32_t levels = -1;
    for (int32_t item = 0; item < menus_item_count(MENU_GAME); item++)
    {
        levels = menus_item_label(MENU_GAME, item) == Str::setting_statistics ? menus_item_submenu(MENU_GAME, item) : levels;
    }
    check(levels >= menus_count() && levels < menus_total() && menus_label(levels) == Str::setting_statistics &&
              menus_item_count(levels) == static_cast<int32_t>(PICCOLO_STATISTICS_TIMING) + 1,
          "GAME > STATISTICS opens its four levels");
    check(levels >= 0 && menus_item_action(levels, static_cast<int32_t>(PICCOLO_STATISTICS_OFF)) == MenuAction::statistics_off &&
              menus_item_action(levels, static_cast<int32_t>(PICCOLO_STATISTICS_FPS)) == MenuAction::statistics_fps &&
              menus_item_action(levels, static_cast<int32_t>(PICCOLO_STATISTICS_DETAILED)) == MenuAction::statistics_detailed &&
              menus_item_action(levels, static_cast<int32_t>(PICCOLO_STATISTICS_TIMING)) == MenuAction::statistics_timing,
          "the levels are in the setting's order");
    // The levels' lists: MAIN MENU's and TOOLS' rows on a phone, SETTINGS' pages.
    check(panel_main_menu_listed(MenuAction::load_game) && panel_main_menu_listed(MenuAction::close_game) &&
              panel_main_menu_listed(MenuAction::quit) && panel_main_menu_listed(MenuAction::about) &&
              panel_main_menu_listed(MenuAction::help) &&
              panel_main_menu_listed(MenuAction::debug_window),
          "levels: MAIN MENU keeps LOAD GAME, CLOSE GAME, QUIT and PICCOLO's rows");
    check(!panel_main_menu_listed(MenuAction::reset) && !panel_main_menu_listed(MenuAction::game_core_settings) &&
              !panel_main_menu_listed(MenuAction::general),
          "levels: MAIN MENU drops the game's actions, CORE SETTINGS and the settings (the QUICK MENU and SETTINGS have them)");
    check(panel_tool_listed(MenuAction::cores) && !panel_tool_listed(MenuAction::pair),
          "levels: TOOLS lists CORES, not PAIR (the QUICK MENU's)");
    PanelSettingsRow settings_rows[PANEL_SETTINGS_ROWS_MAX];
    uint32_t settings_count = panel_settings_rows(settings_rows);
    check(settings_count == 7 && settings_rows[0].action == MenuAction::general &&
              settings_rows[2].action == MenuAction::picture && settings_rows[settings_count - 1].action == MenuAction::input,
          "levels: SETTINGS lists its pages, GENERAL first, VIDEO third, INPUT last");

    // The strip's toggle (panel_strip.h): only when the tabs and the foot don't fit together.
    SidePanelFrame low;
    low.strip_bottom = 200.0f;
    SidePanelFrame tall;
    tall.strip_bottom = 400.0f;
    check(!panel_strip_needs_toggle(&tall, 20.0f, 6, 24.0f), "strip: six tabs and the foot fit in 380, no toggle");
    check(panel_strip_needs_toggle(&low, 20.0f, 6, 24.0f), "strip: six tabs and the foot don't fit in 180: the toggle");
    check(!panel_strip_needs_toggle(&low, 20.0f, 0, 24.0f), "strip: no tabs above (HOME's ☰ without a game): never");
    PanelStripGroup group;
    ImGui::NewFrame();
    check(!panel_strip_foot_group(&group, PanelLevel::none), "strip: the QUICK MENU starts on its own tabs");
    ImGui::EndFrame();
    ImGui::NewFrame();
    check(panel_strip_foot_group(&group, PanelLevel::main_menu), "strip: MAIN MENU starts on the foot's tabs");
    ImGui::EndFrame();

    // A page before the panel was ever up (--menu PICTURE): HOME, the panel over it, the page.
    page.hosted = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    check(panel_over_home(), "page: at start, the panel is over HOME and the page over the panel");
    page.hosted = false;
    page.home = MobileHome{};

    // The phone's MAIN MENU: the menus' items it keeps in one list, the focus on the first.
    page.home.menu_open = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.picked == id_of(MenuAction::load_game), "phone: MAIN MENU opens with the focus on its first row");
    check(page.home.menu_open, "phone: a pick leaves the panel open under what it opens");
    page.picked = RETRO_UI_MENU_NONE;
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.picked == id_of(MenuAction::close_game), "phone: down, the next row kept (RESET is the QUICK MENU's)");
    page.picked = RETRO_UI_MENU_NONE;
    press(&page, ImGuiKey_DownArrow);   // FEW's first: greyed (CORES is TOOLS')
    press(&page, ImGuiKey_Space);
    check(page.picked == RETRO_UI_MENU_NONE, "phone: a greyed row takes the focus and does nothing");
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.picked == id_of(MenuAction::debug_window), "phone: the next menu's rows follow after its heading");
    page.picked = RETRO_UI_MENU_NONE;
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.picked == id_of(MenuAction::quit), "phone: QUIT ends the list");

    // The foot: LEFT to the strip (MAIN MENU's tab, lit), down to SETTINGS.
    page.picked = RETRO_UI_MENU_NONE;
    press(&page, ImGuiKey_LeftArrow);
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.foot == PanelLevel::settings, "phone: the foot's SETTINGS tab");

    // TOOLS: the tools alone, the focus on the first.
    page.picked = RETRO_UI_MENU_NONE;
    mobile_home_show_level(&page.home, PanelLevel::tools);
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.picked == static_cast<int32_t>(MenuAction::cores), "phone: TOOLS lists the tools, the first has the focus");

    // SETTINGS: its pages, the focus on the first (GENERAL).
    page.picked = RETRO_UI_MENU_NONE;
    mobile_home_show_level(&page.home, PanelLevel::settings);
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.picked == id_of(MenuAction::general), "phone: SETTINGS lists its pages, GENERAL has the focus");

    // A page in the panel: it has the focus, its first row.
    page.picked = RETRO_UI_MENU_NONE;
    page.foot = PanelLevel::none;
    page.hosted = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    check(page.home.host.on && page.home.host.width > 0.0f, "page: the panel gives it the list's place");
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.page_pressed == 2 && page.picked == RETRO_UI_MENU_NONE, "page: the arrows are the page's, not the panel's");
    page.page_pressed = 0;
    press(&page, ImGuiKey_LeftArrow);
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_Space);
    check(page.foot == PanelLevel::tools && page.page_pressed == 0,
          "page: LEFT at its edge, the strip's open tab (SETTINGS), down to TOOLS");
    page.foot = PanelLevel::none;
    press(&page, ImGuiKey_RightArrow);
    press(&page, ImGuiKey_Space);
    check(page.page_pressed == 2, "page: RIGHT from the strip, back on the row it had");

    // CHOOSE FOLDER opened from it, then closed: the page again, as it was.
    page.page_pressed = 0;
    page.covered = true;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    page.covered = false;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    check(panel_over_home(), "page: back from another window, over the panel, over HOME");
    press(&page, ImGuiKey_Space);
    check(page.page_pressed == 2, "page: ... on the row it had");
    page.hosted = false;
    page.home = MobileHome{};

    // The desktop's bar: down in one menu, then the menu beside it.
    page.desktop = true;
    page.picked = RETRO_UI_MENU_NONE;
    page.menus[0] = page.menus[1];
    page.menus[1] = page.menus[2];
    page.open_menu = 0;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_RightArrow);   // to its title
    press(&page, ImGuiKey_Space);        // open
    press(&page, ImGuiKey_Space);
    check(page.picked == id_of(MenuAction::debug_window), "desktop: the menu beside opens on its first usable entry");

    // A menu inside a menu on the bar.
    page.picked = RETRO_UI_MENU_NONE;
    page.menus[0] = page.menus[1];   // the one with DEEPER first
    page.open_menu = 0;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_RightArrow);   // into DEEPER
    press(&page, ImGuiKey_DownArrow);
    press(&page, ImGuiKey_RightArrow);   // into INMOST
    press(&page, ImGuiKey_Space);
    check(page.picked == 1008, "desktop: a menu inside a menu inside a menu");

    // Another menu than the first, opened at once on its first item (the menu key's GAME).
    page.menus[2].label = "GAME";
    page.menus[2].items = PLAYING;
    page.menus[2].item_count = 2;
    page.picked = RETRO_UI_MENU_NONE;
    page.open_menu = 2;
    for (int i = 0; i < 6; i++)
    {
        frame(&page);
    }
    press(&page, ImGuiKey_Space);
    check(page.picked == id_of(MenuAction::resume), "desktop: any menu opens at once, on its first item");

    ImGui::DestroyContext();
    return test_result("menu focus");
}

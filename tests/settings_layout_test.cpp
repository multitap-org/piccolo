// SETTINGS and INPUT draw the rows settings_layout.h lists (what the web page
// and a paired device show), in its order: every page drawn headless on RESET
// ALL's frame, where each row hands out its key, folded sections too.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "imgui.h"

#include "app_paths.h"
#include "game_mode.h"
#include "input_window.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"
#include "retro_ui.h"
#include "settings_layout.h"
#include "settings_ui.h"
#include "settings_window.h"
#include "test_check.h"

static Settings     g_settings;
static Localization g_strings;
static ImFont*      g_font = nullptr;
static AppPaths     g_paths;

// What SETTINGS asks of the window: a desktop's, not KMS/DRM.
bool piccolo_window_kms_drm()
{
    return false;
}

static void no_callback(const ImDrawList* list, const ImDrawCmd* command)
{
    (void)list;
    (void)command;
}

static bool listed(const std::vector<std::string>* keys, const char* key)
{
    for (size_t i = 0; i < keys->size(); i++)
    {
        if ((*keys)[i] == key)
        {
            return true;
        }
    }
    return false;
}

static void take_keys(const SettingsUiEdit* edit, std::vector<std::string>* keys)
{
    for (size_t i = 0; i < edit->resets.size(); i++)
    {
        if (!listed(keys, edit->resets[i].key.c_str()))
        {
            keys->push_back(edit->resets[i].key);
        }
    }
}

// Every setting has a value at GLOBAL, so that every row can be reset: its
// default, "x" where that is empty, and what the pages look at to show more.
static void set_everything()
{
    for (uint32_t i = 0; i < g_settings.descriptor_count; i++)
    {
        const SettingDescriptor* descriptor = &g_settings.descriptors[i];
        const char* value = descriptor->default_value;
        settings_set(&g_settings, SettingLayer::global, descriptor->key, value[0] != '\0' ? value : "x");
    }
    settings_set_enum(&g_settings, SettingLayer::global, PICCOLO_STATISTICS, PICCOLO_STATISTICS_FPS);
    settings_set_bool(&g_settings, SettingLayer::global, PICCOLO_EXPERIMENTAL_RUN_AHEAD, true);
}

static void begin_frame()
{
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::NewFrame();
    settings_ui_set_reset(false, true);
}

// The keys of the rows SETTINGS' `page` draws, in order.
static void page_keys(SettingsPage page, std::vector<std::string>* keys)
{
    static SettingsWindow window;
    static NetWindow network_window;
    SettingLayer scope = SettingLayer::global;
    SettingsWindowNotes notes;
    NetWindowState network;
    network.settings = &g_settings;
    network.strings = &g_strings;
    settings_window_open(&window, page);
    for (int i = 0; i < 4; i++)   // the tabs come up on the frame after they're asked for
    {
        SettingsWindowState state;
        settings_window_state(&state, &scope, &g_settings, &g_strings, &g_paths, "", "", &notes, nullptr, &network);
        SettingsWindowAction action;
        begin_frame();
        settings_window_draw(&window, &network_window, &state, g_font, 2, nullptr, &action);
        ImGui::Render();
        keys->clear();
        take_keys(&action.setting, keys);
        take_keys(&action.network.setting, keys);
    }
    window.open = false;
}

static void input_keys(int tab, std::vector<std::string>* keys)
{
    static InputWindow window;
    static BindCapture capture;
    static InputSystem input;
    SettingLayer scope = SettingLayer::global;
    InputWindowState state;
    state.input = &input;
    state.settings = &g_settings;
    state.strings = &g_strings;
    state.scope = &scope;
    input_window_open(&window);
    window.open_tab = tab;
    for (int i = 0; i < 4; i++)
    {
        InputWindowAction action;
        begin_frame();
        input_window_draw(&window, &capture, &state, g_font, 2, nullptr, &action);
        ImGui::Render();
        keys->clear();
        take_keys(&action.setting, keys);
    }
    window.open = false;
}

// The rows a page has in the window alone, or in the layout alone.
static bool window_only(const char* key)
{
    return std::strcmp(key, PICCOLO_PATH_CORES) == 0 || std::strcmp(key, PICCOLO_PATH_SYSTEM) == 0 ||
           std::strcmp(key, PICCOLO_PATH_SAVES) == 0 || std::strcmp(key, PICCOLO_PATH_STATES) == 0 ||
           std::strcmp(key, PICCOLO_PATH_SCREENSHOTS) == 0;   // FOLDERS: chosen in piccolo
}

static bool layout_only(const SettingsLayoutRow* row, bool fixed)
{
    if (std::strcmp(row->section, "crop") == 0)
    {
        return true;   // PICTURE SETTINGS has it
    }
    // WINDOW MODE shows its own rows: ASPECT and HEIGHT (FIXED), or SCALE.
    return fixed ? std::strcmp(row->key, PICCOLO_WINDOW_SCALE) == 0
                 : std::strcmp(row->key, PICCOLO_WINDOW_ASPECT) == 0 || std::strcmp(row->key, PICCOLO_WINDOW_HEIGHT) == 0;
}

static void compare_page(const std::vector<SettingsLayoutRow>* rows, const char* name, SettingsPage page, bool fixed)
{
    std::vector<std::string> drawn;
    page_keys(page, &drawn);
    std::vector<std::string> window;
    for (size_t i = 0; i < drawn.size(); i++)
    {
        if (!window_only(drawn[i].c_str()))
        {
            window.push_back(drawn[i]);
        }
    }
    std::vector<std::string> layout;
    for (size_t i = 0; i < rows->size(); i++)
    {
        const SettingsLayoutRow* row = &(*rows)[i];
        if (std::strcmp(row->page, name) == 0 && !layout_only(row, fixed))
        {
            layout.push_back(row->key);
        }
    }
    bool same = window.size() == layout.size() && !layout.empty();
    for (size_t i = 0; i < window.size() || i < layout.size(); i++)
    {
        const char* in_window = i < window.size() ? window[i].c_str() : "-";
        const char* in_layout = i < layout.size() ? layout[i].c_str() : "-";
        if (std::strcmp(in_window, in_layout) != 0)
        {
            std::printf("%s, row %zu: the window has %s, settings_layout %s\n", name, i, in_window, in_layout);
            same = false;
            break;
        }
    }
    check(same, "the page draws the rows settings_layout lists, in its order");
}

// SETTINGS closed from outside (BACK held) leaves its question's flag up: opened again, it asks nothing.
static void test_open_asks_nothing()
{
    SettingsWindow window;
    window.cache_clear_open = true;
    window.save_theme_open = true;
    settings_window_open(&window, SettingsPage::general);
    check(window.open && !window.cache_clear_open && !window.save_theme_open, "opening asks nothing by itself");
}

int main()
{
    test_open_asks_nothing();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;   // nothing is drawn
    ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest = no_callback;
    ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear = no_callback;
    pixel_font_init();
    g_font = pixel_font_imgui_add();
    check(settings_init(&g_settings, piccolo_settings_table(), piccolo_settings_count()), "the table is valid");
    check(localization_init(&g_strings, piccolo_strings_table(), text_id(Str::count)), "the English texts");
    set_everything();

    SettingsLayoutSystem system;
    system.game_mode = game_mode_supported();
    system.network = true;
    system.input = true;
    system.run_ahead = true;
    std::vector<SettingsLayoutRow> rows;
    settings_layout(&system, &rows);
    for (int fixed = 0; fixed < 2; fixed++)
    {
        settings_set_enum(&g_settings, SettingLayer::global, PICCOLO_WINDOW_MODE,
                          fixed == 1 ? PICCOLO_WINDOW_FIXED : PICCOLO_WINDOW_DYNAMIC);
        compare_page(&rows, "display", SettingsPage::display, fixed == 1);
    }
    compare_page(&rows, "general", SettingsPage::general, false);
    compare_page(&rows, "interface", SettingsPage::interface, false);
    compare_page(&rows, "picture", SettingsPage::picture, false);
    compare_page(&rows, "latency", SettingsPage::latency, false);
    compare_page(&rows, "sound", SettingsPage::sound, false);
    compare_page(&rows, "network", SettingsPage::network, false);
    compare_page(&rows, "streaming", SettingsPage::streaming, false);

    // INPUT's page of the layout is two of the window's tabs, without the rows
    // that are only for the pad drawn in the window.
    std::vector<std::string> tabs[2];
    input_keys(INPUT_TAB_GENERAL, &tabs[0]);
    input_keys(INPUT_TAB_OVERLAY, &tabs[1]);
    for (size_t i = 0; i < rows.size(); i++)
    {
        if (std::strcmp(rows[i].page, "input") == 0)
        {
            check(listed(&tabs[0], rows[i].key) || listed(&tabs[1], rows[i].key), rows[i].key);
        }
    }
    ImGui::DestroyContext();
    return test_result("settings layout");
}

// MAP CONTROLLER's texts stay inside its window: every role (STEP 3), every
// button STEP 2 asks for and every refused one, in English and Spanish, on a
// phone upright and sideways and on the desktop, at each scale. ImGui with no
// window or GPU.

#include <cfloat>
#include <cstdint>
#include <cstdio>
#include <string>

#include "imgui.h"
#include "imgui_internal.h"   // the window's contents, measured

#include "input_layouts.h"
#include "input_window.h"
#include "map_result.h"
#include "map_window.h"
#include "piccolo_text.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "test_check.h"

// What map_window asks input_window for, on STEP 1 (its labels aren't the point here).
InputHotkeyMode input_window_hotkey_mode_at(uint32_t m)
{
    return static_cast<InputHotkeyMode>(m);
}

const char* input_window_hotkey_mode_label(const Localization* strings, InputHotkeyMode mode)
{
    (void)strings;
    (void)mode;
    return "";
}

static int g_checked = 0;

static void no_callback(const ImDrawList* list, const ImDrawCmd* command)
{
    (void)list;
    (void)command;
}

struct Screen
{
    const char* name;
    float       width;
    float       height;
    int32_t     scale;
    bool        page;
};

static const Screen SCREENS[] = {
    {"phone upright 1x", 195.0f, 422.0f, 1, true},    {"phone upright 2x", 390.0f, 816.0f, 2, true},
    {"phone upright 5x", 1080.0f, 2340.0f, 5, true},  {"phone sideways 2x", 900.0f, 420.0f, 2, true},
    {"1080p sideways", 1920.0f, 1080.0f, 5, true},    {"desktop 1x", 640.0f, 360.0f, 1, false},
    {"desktop 2x", 1280.0f, 720.0f, 2, false},        {"desktop 3x", 1920.0f, 1080.0f, 3, false},
};

// How far the window's contents go past their room, right and down, in pixels.
static ImVec2 overflow()
{
    const ImGuiContext* context = ImGui::GetCurrentContext();
    for (int i = 0; i < context->Windows.Size; i++)
    {
        ImGuiWindow* window = context->Windows[i];
        if (std::string(window->Name).find("###map_controller") != std::string::npos && window->Active)
        {
            return ImVec2(window->DC.CursorMaxPos.x - window->WorkRect.Max.x, window->DC.CursorMaxPos.y - window->WorkRect.Max.y);
        }
    }
    return ImVec2(10000.0f, 10000.0f);   // not drawn
}

static void check(MapWindow* window, const Screen* screen, const Localization* strings, const InputLayouts* layouts,
                  const char* language, const char* what)
{
    ImGui::GetIO().DisplaySize = ImVec2(screen->width, screen->height);
    retro_ui_set_page_mode(screen->page);
    ImVec2 past;
    for (int i = 0; i < 3; i++)
    {
        ImGui::GetIO().DeltaTime = 0.016f;
        ImGui::NewFrame();
        MapWindowState state;
        state.strings = strings;
        state.layouts = layouts;
        state.now_ms = 1000;
        MapWindowAction action;
        map_window_draw(window, &state, ImGui::GetFont(), screen->scale, &action);
        past = overflow();
        ImGui::Render();
    }
    g_checked++;
    if (past.x > 0.5f || past.y > 0.5f)
    {
        std::printf("FAIL %s, %s, %s: %.0f px past the right, %.0f past the bottom\n", screen->name, language, what,
                    static_cast<double>(past.x), static_cast<double>(past.y));
        g_test_failures++;
    }
}

static MapWindow mapping_window()
{
    MapWindow window;
    window.name = "8BITDO SN30 PRO";
    window.stage = MapStage::mapping;
    window.drawn_stage = MapStage::mapping;
    window.interface_intro_done = true;
    window.mapper.active = true;
    window.mapper.role_count = MAP_RESULT_ROLE_COUNT;
    // The ring shows: something is being held.
    window.mapper.holding = "b5";
    window.mapper.holding_since_ms = 600;
    return window;
}

static void check_language(const Screen* screen, const Localization* strings, const InputLayouts* layouts, const char* language)
{
    for (uint32_t r = 0; r < MAP_RESULT_ROLE_COUNT; r++)
    {
        MapWindow window = mapping_window();
        window.mapper.step = INPUT_MAP_CONTROL_COUNT + r;
        char what[32];
        std::snprintf(what, sizeof(what), "role %u", static_cast<unsigned>(r));
        check(&window, screen, strings, layouts, language, what);
    }
    for (uint32_t c = 0; c < INPUT_MAP_CONTROL_COUNT; c++)
    {
        MapWindow window = mapping_window();
        window.mapper.step = c;
        char what[32];
        std::snprintf(what, sizeof(what), "button %u", static_cast<unsigned>(c));
        check(&window, screen, strings, layouts, language, what);
        // ... refused, as a button, an axis and a hat.
        static const char* const ELEMENTS[3] = {"b14", "+a10", "h0.1"};
        for (uint32_t e = 0; e < 3; e++)
        {
            window.mapper.taken_by = static_cast<int32_t>(c);
            window.mapper.taken = ELEMENTS[e];
            std::snprintf(what, sizeof(what), "refused %u %s", static_cast<unsigned>(c), ELEMENTS[e]);
            check(&window, screen, strings, layouts, language, what);
        }
    }
    static const MapStage PAGES[] = {MapStage::offer, MapStage::intro_buttons, MapStage::intro_interface, MapStage::extras_guide,
                                     MapStage::extras_paddles, MapStage::extras_shoulders, MapStage::extras_others,
                                     MapStage::summary};
    for (uint32_t p = 0; p < sizeof(PAGES) / sizeof(PAGES[0]); p++)
    {
        MapWindow window = mapping_window();
        window.stage = PAGES[p];
        window.roles_done = true;
        char what[32];
        std::snprintf(what, sizeof(what), "page %u", static_cast<unsigned>(p));
        for (size_t l = 0; l < (PAGES[p] == MapStage::summary ? layouts->layouts.size() : 1); l++)
        {
            window.layout = layouts->layouts[l].id;   // the summary names it
            check(&window, screen, strings, layouts, language, what);
        }
    }
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("FAIL the source folder is missing\n");
        return 1;
    }
    std::string root = argv[1];
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;   // nothing is drawn
    ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest = no_callback;
    ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear = no_callback;
    pixel_font_init();
    ImFont* font = pixel_font_imgui_add();

    static InputLayouts layouts;
    input_layouts_load_directory(&layouts, (root + "/layouts").c_str());
    static Localization english;
    static Localization spanish;
    localization_init(&english, piccolo_strings_table(), text_id(Str::count));
    localization_init(&spanish, piccolo_strings_table(), text_id(Str::count));
    piccolo_text_load_language(&spanish, 1, root.c_str());
    if (layouts.layouts.empty() || std::string(piccolo_text(&spanish, Str::map_role_up)) != "ARRIBA")
    {
        std::printf("FAIL the layouts or the Spanish texts weren't loaded\n");
        return 1;
    }
    // The real letters: 6 wide at 1x (measured with others, everything would fit).
    ImGui::GetIO().DeltaTime = 0.016f;
    ImGui::GetIO().DisplaySize = ImVec2(640.0f, 360.0f);
    ImGui::NewFrame();
    float letter = font->CalcTextSizeA(PIXEL_FONT_IMGUI_UNIT, FLT_MAX, 0.0f, "M").x;
    ImGui::EndFrame();
    if (letter != static_cast<float>(PIXEL_FONT_ADVANCE))
    {
        std::printf("FAIL the pixel font isn't the one measured (%.1f)\n", static_cast<double>(letter));
        return 1;
    }
    for (size_t s = 0; s < sizeof(SCREENS) / sizeof(SCREENS[0]); s++)
    {
        check_language(&SCREENS[s], &english, &layouts, "en");
        check_language(&SCREENS[s], &spanish, &layouts, "es");
    }
    ImGui::DestroyContext();
    if (g_test_failures == 0)
    {
        std::printf("map text: all checks passed (%d)\n", g_checked);
    }
    return g_test_failures > 0 ? 1 : 0;
}

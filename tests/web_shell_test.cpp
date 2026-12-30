// Checks SETTINGS in the browser's page (src/ui/web_shell.h) with no browser:
// what the documents say at each SCOPE, when their revisions go up, and that
// the page's commands change the settings by the window's rules.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "web_shell.h"
#include "test_check.h"
#include "ui_themes.h"

constexpr int32_t SCHEMA = static_cast<int32_t>(WebShellDocument::schema);
constexpr int32_t VALUES = static_cast<int32_t>(WebShellDocument::values);
constexpr int32_t LIVE = static_cast<int32_t>(WebShellDocument::live);
constexpr int32_t GLOBAL = 0;
constexpr int32_t CORE = 1;

struct Page
{
    Settings      settings;
    Localization  strings;
    SettingsScope scope;
    WebShell      shell;
    WebShellView  view;
    UiThemePick   theme;
    std::vector<UiThemeFile> themes;
    std::vector<std::string>      devices;
    UiSizeLabels  sizes;
    QuickMenu      menu;
    QuickMenuState quick_state;
    WebQuickView   quick;
    uint64_t      now = 1000;
};

static void page_open(Page* page, const char* core, const char* game)
{
    check(settings_init(&page->settings, piccolo_settings_table(), piccolo_settings_count()), "piccolo's settings");
    check(localization_init(&page->strings, piccolo_strings_table(), text_id(Str::count)), "piccolo's texts");
    settings_set_context(&page->settings, core, game);
    settings_view_scope(&page->settings, &page->scope);
    SettingsLayoutSystem system;
    system.browser = true;
    system.network = true;
    system.input = true;
    web_shell_init(&page->shell, &system);
    page->view.settings = &page->settings;
    page->view.strings = &page->strings;
    page->view.scope = &page->scope;
    page->view.core_name = core;
    page->view.game_name = game;
    page->view.theme = &page->theme;
    page->view.themes = &page->themes;
    page->view.audio_devices = &page->devices;
    page->view.ui_size = &page->sizes;
    page->quick_state.strings = page->view.strings;
    page->quick_state.core_name = core;
    page->quick_state.game_name = game;
    page->quick.menu = &page->menu;
    page->quick.state = &page->quick_state;
    page->quick.running = game[0] != '\0';
    page->view.quick = &page->quick;
    const int32_t scales[UI_SIZE_STEPS] = {1, 1, 1, 1, 2, 3, 4, 5};   // the smaller ones are all 1X
    ui_size_labels_make(scales, "AUTO (%dX)", "%dX", &page->sizes);
}

static WebShellAction frame(Page* page)
{
    // The page asks for all of them while its sidebar is open.
    bool asked = page->shell.asked[SCHEMA] || page->shell.asked[VALUES] || page->shell.asked[LIVE];
    for (int32_t i = 0; asked && i < WEB_SHELL_DOCUMENTS; i++)
    {
        web_shell_revision(&page->shell, i);
    }
    WebShellAction action;
    web_shell_run(&page->shell, &page->view, &page->settings, &page->scope, &action);
    web_shell_write(&page->shell, &page->view, page->now);
    page->now += 16;
    return action;
}

static void send(Page* page, WebShellCommand command, int32_t scope, const char* key, const char* text)
{
    check(web_shell_command(&page->shell, static_cast<int32_t>(command), scope, 0, key, text), "the command is queued");
}

static bool says(const Page* page, int32_t document, const char* text)
{
    return std::strstr(web_shell_document(&page->shell, document), text) != nullptr;
}

// A key's object in the values document.
static std::string value_of(const Page* page, const char* key)
{
    std::string text = web_shell_document(&page->shell, VALUES);
    std::string start = std::string("\"") + key + "\":{";
    size_t at = text.find(start);
    return at == std::string::npos ? std::string() : text.substr(at, text.find('}', at) - at + 1);
}

static void test_documents()
{
    Page page;
    page_open(&page, "", "");
    frame(&page);
    check(web_shell_document(&page.shell, SCHEMA)[0] == '\0', "nothing is written before the page asks");
    check(web_shell_revision(&page.shell, SCHEMA) == 0, "no revision before the first document");
    check(web_shell_revision(&page.shell, 99) == 0 && web_shell_document(&page.shell, -1)[0] == '\0', "no such document");
    frame(&page);
    check(web_shell_revision(&page.shell, SCHEMA) == 1 && web_shell_revision(&page.shell, VALUES) == 1 &&
              web_shell_revision(&page.shell, LIVE) == 1,
          "the three documents, once asked for");
    check(says(&page, SCHEMA, "{\"rev\":1,\"pages\":[{\"id\":\"general\",\"label\":\"GENERAL\",\"sections\":["), "GENERAL first");
    check(says(&page, SCHEMA, "\"id\":\"rewind\",\"label\":\"SAVING\""), "its SAVING section");
    check(says(&page, SCHEMA, "\"key\":\"" ) && !says(&page, SCHEMA, "\"key\":\"rewind_measure_again\""),
          "rows, and no MEASURE AGAIN without a game");
    check(!says(&page, SCHEMA, PICCOLO_GAME_MODE), "no GAME MODE where the system has none");
    check(!says(&page, SCHEMA, PICCOLO_STATISTICS_POSITION), "no STATISTICS POSITION: the page's card is dragged");
    check(says(&page, VALUES, "\"scope\":\"global\",\"scopes\":[{\"id\":\"global\",\"label\":\"GLOBAL\"}]"),
          "no game: GLOBAL only");

    page.now += WEB_SHELL_INTERVAL_MS;
    frame(&page);
    check(web_shell_revision(&page.shell, SCHEMA) == 1 && web_shell_revision(&page.shell, VALUES) == 1,
          "nothing changed: the same revisions");

    page.view.rewind_memory = "64 MB";
    page.view.rewind_can_measure = true;
    page.now += WEB_SHELL_INTERVAL_MS;
    frame(&page);
    check(value_of(&page, PICCOLO_REWIND_MEMORY).find("\"note\":\"64 MB\"") != std::string::npos, "MEMORY's note");
    check(web_shell_revision(&page.shell, SCHEMA) == 2 && says(&page, SCHEMA, "\"key\":\"rewind_measure_again\",\"type\":\"action\""),
          "MEASURE AGAIN is there: another schema");
    send(&page, WebShellCommand::run, 0, "rewind_measure_again", nullptr);
    check(frame(&page).rewind_measure_again, "MEASURE AGAIN runs");
}

static void test_commands()
{
    Page page;
    page_open(&page, "", "");
    web_shell_revision(&page.shell, SCHEMA);
    frame(&page);

    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_PAUSE_IN_MENU, "false");
    check(frame(&page).changed && !settings_get_bool(&page.settings, PICCOLO_PAUSE_IN_MENU), "a switch is set");
    check(value_of(&page, PICCOLO_PAUSE_IN_MENU).find("\"value\":\"false\"") != std::string::npos, "and the page reads it");

    int32_t revision = web_shell_revision(&page.shell, VALUES);
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_PAUSE_IN_MENU, "maybe");
    check(!frame(&page).changed && web_shell_revision(&page.shell, VALUES) == revision + 1,
          "a refused value changes nothing, and the page reads the real one again");

    const SettingDescriptor* length = settings_find(&page.settings, PICCOLO_REWIND_LENGTH);
    check(length != nullptr && length->type == SettingType::integer, "REWIND LENGTH is a number");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_REWIND_LENGTH, "100000");
    frame(&page);
    check(settings_get_int(&page.settings, PICCOLO_REWIND_LENGTH) == length->max, "a number out of range is clamped");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_REWIND_LENGTH, "12abc");
    check(!frame(&page).changed, "half a number isn't one");

    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_STATISTICS, "detailed");
    frame(&page);
    check(!says(&page, SCHEMA, PICCOLO_STATISTICS_POSITION), "statistics on: still no POSITION");

    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_PATH_SAVES, "/tmp");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_NET_PORT, "3000");
    send(&page, WebShellCommand::set, CORE, PICCOLO_PAUSE_IN_MENU, "true");
    check(!frame(&page).changed, "refused: a folder, a setting not in the schema, a scope that isn't there");

    send(&page, WebShellCommand::reset_page, GLOBAL, "general", nullptr);
    check(frame(&page).changed && settings_get_bool(&page.settings, PICCOLO_PAUSE_IN_MENU) &&
              settings_get_layer(&page.settings, SettingLayer::global, PICCOLO_REWIND_LENGTH) == nullptr,
          "RESET ALL: the page's rows are back at their defaults");
}

static void test_scopes()
{
    Page page;
    page_open(&page, "core", "game");
    web_shell_revision(&page.shell, SCHEMA);
    frame(&page);
    check(says(&page, VALUES, "\"scope\":\"global\""), "a game runs: SCOPE still at GLOBAL (SETTINGS opens there)");
    send(&page, WebShellCommand::set_scope, CORE, nullptr, nullptr);
    frame(&page);
    check(says(&page, VALUES, "\"scope\":\"core\""), "CORE picked");
    check(says(&page, LIVE, "\"game\":\"game\",\"core\":\"core\""), "what runs");
    check(value_of(&page, PICCOLO_LOG_LEVEL).find("\"enabled\":false") != std::string::npos,
          "only GLOBAL sets LOG LEVEL");
    send(&page, WebShellCommand::set, CORE, PICCOLO_LOG_LEVEL, "debug");
    check(!frame(&page).changed, "... and CORE can't");

    // One of GENERAL's that a core can have.
    const char* key = nullptr;
    for (size_t i = 0; i < page.shell.rows.size(); i++)
    {
        const SettingDescriptor* row = settings_find(&page.settings, page.shell.rows[i].key);
        if (row->overridable && row->type == SettingType::enumeration && row->value_count > 1)
        {
            key = page.shell.rows[i].key;
        }
    }
    check(key != nullptr, "GENERAL has an overridable choice");
    if (key == nullptr)
    {
        return;
    }
    const SettingDescriptor* descriptor = settings_find(&page.settings, key);
    const char* other = std::strcmp(descriptor->default_value, descriptor->values[0].key) == 0 ? descriptor->values[1].key
                                                                                               : descriptor->values[0].key;
    send(&page, WebShellCommand::set, CORE, key, other);
    check(frame(&page).changed, "set for the core");
    std::string value = value_of(&page, key);
    check(value.find("\"set_in\":[\"core\"]") != std::string::npos && value.find("\"can_reset\":true") != std::string::npos,
          "the C box");
    check(value.find(std::string("\"value\":\"") + other + "\"") != std::string::npos, "the core's value at CORE");

    send(&page, WebShellCommand::set_scope, GLOBAL, nullptr, nullptr);
    frame(&page);
    value = value_of(&page, key);
    check(page.scope.layer == SettingLayer::global && says(&page, VALUES, "\"scope\":\"global\""), "the app's SCOPE moves");
    check(value.find(std::string("\"value\":\"") + descriptor->default_value + "\"") != std::string::npos &&
              value.find("\"set_in\":[\"core\"]") != std::string::npos,
          "at GLOBAL: the global value, with the C box");

    send(&page, WebShellCommand::reset, CORE, key, nullptr);
    check(frame(&page).changed && value_of(&page, key).find("\"set_in\":[]") != std::string::npos, "a click on the box clears it");
}

// A key's row in the schema document.
static std::string row_of(const Page* page, const char* key)
{
    std::string text = web_shell_document(&page->shell, SCHEMA);
    size_t at = text.find(std::string("{\"key\":\"") + key + "\"");
    if (at == std::string::npos)
    {
        return "";
    }
    size_t end = text.find("{\"key\":", at + 1);
    return text.substr(at, end == std::string::npos ? std::string::npos : end - at);
}

static bool has(const std::string& text, const char* part)
{
    return text.find(part) != std::string::npos;
}

// INTERFACE: UI SIZE's sizes, the themes, SAVE THEME. All of it is GLOBAL.
static void test_interface()
{
    Page page;
    page_open(&page, "core", "game");
    UiThemeFile mine;
    mine.name = "MINE";
    mine.file = "mine-custom.cfg";
    mine.custom = true;
    mine.palette = *retro_ui_theme_palette(RetroUiTheme::purple);
    mine.palette.background = 0xFF123456u;
    mine.palette.hd_font = false;   // (else its name is listed with "(HD)")
    page.themes.push_back(mine);
    web_shell_revision(&page.shell, SCHEMA);
    frame(&page);
    check(says(&page, SCHEMA, "\"id\":\"interface\""), "the INTERFACE page");
    std::string size = row_of(&page, PICCOLO_INTERFACE_SIZE);
    check(has(size, "\"label\":\"AUTO (3X)\"") && has(size, "\"label\":\"5X\"") &&
              size.find("\"label\":\"1X\"") == size.rfind("\"label\":\"1X\""),
          "UI SIZE: each size once, by its scale");

    std::string theme = row_of(&page, "interface:theme");
    check(has(theme, "\"type\":\"enum\"") && has(theme, "{\"value\":\"custom\",\"label\":\"CUSTOM\"}]") && !has(theme, "MINE"),
          "THEME: the shipped ones, then CUSTOM");
    check(has(row_of(&page, "interface:custom_theme"), "\"label\":\"MINE\""), "CUSTOM THEME: the user's own");

    std::string purple = ui_themes_id(RetroUiTheme::purple);
    send(&page, WebShellCommand::set, CORE, "interface:theme", purple.c_str());
    check(frame(&page).changed && ui_themes_current(&page.settings) == RetroUiTheme::purple &&
              purple == settings_get_text(&page.settings, PICCOLO_UI_THEME),
          "THEME sets its colors, and piccolo.cfg's theme");
    check(has(value_of(&page, "interface:theme"), ("\"value\":\"" + purple + "\"").c_str()), "... and shows it");
    check(has(value_of(&page, "interface:custom_theme"), "\"enabled\":false"), "CUSTOM THEME is grey while THEME isn't CUSTOM");

    std::string own = ui_themes_file_id(&page.themes[0]);
    send(&page, WebShellCommand::set, GLOBAL, "interface:custom_theme", own.c_str());
    check(!frame(&page).changed, "CUSTOM THEME refuses while THEME isn't CUSTOM");
    send(&page, WebShellCommand::set, GLOBAL, "interface:theme", "custom");
    check(!frame(&page).changed && has(value_of(&page, "interface:theme"), "\"value\":\"custom\"") &&
              has(value_of(&page, "interface:custom_theme"), "\"text\":\"UNSAVED\",\"enabled\":true"),
          "THEME at CUSTOM: the colors stay");
    send(&page, WebShellCommand::set, GLOBAL, "interface:custom_theme", own.c_str());
    check(frame(&page).changed && page.theme.name == "MINE" &&
              has(value_of(&page, "interface:custom_theme"), "\"text\":\"MINE\""),
          "a theme of the user's own");
    check(has(row_of(&page, "interface:save_theme"), "\"ask\":{\"label\":\"NAME\",\"value\":\"MINE\",\"max_length\":47,\"taken\":[\"MINE\"]"),
          "SAVE THEME asks for a name, starting on the theme in use");
    send(&page, WebShellCommand::run, 0, "interface:save_theme", "  night owl ");
    check(frame(&page).save_theme_name == "NIGHT OWL", "the name in capitals, without spaces around it");
    send(&page, WebShellCommand::run, 0, "interface:save_theme", "   ");
    check(frame(&page).save_theme_name.empty(), "no name: nothing is saved");

    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_SCREEN_EFFECTS, "false");
    frame(&page);
    check(has(value_of(&page, PICCOLO_SCREEN_EFFECT_REWIND), "\"enabled\":false"), "effects off: each one is grey");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_SCREEN_EFFECT_REWIND, "true");
    check(!frame(&page).changed, "... and refused");
}

// VIDEO's two pages, SOUND and INPUT.
static void test_other_pages()
{
    Page page;
    page_open(&page, "core", "game");
    page.devices.push_back("SPEAKERS");
    page.view.audio_latency_note = "TARGET NOW: 64 MS";
    web_shell_revision(&page.shell, SCHEMA);
    frame(&page);
    check(says(&page, SCHEMA, "\"id\":\"picture\",\"label\":\"PICTURE\",\"group\":\"VIDEO\"") &&
              says(&page, SCHEMA, PICCOLO_VIDEO_SCALING) &&
              std::strstr(std::strstr(web_shell_document(&page.shell, SCHEMA), "\"quick\":["), PICCOLO_VIDEO_CROP_TOP) ==
                  std::strstr(web_shell_document(&page.shell, SCHEMA), PICCOLO_VIDEO_CROP_TOP),
          "PICTURE, without the crop (QUICK MENU > PICTURE has it)");
    // SYNC is part of DISPLAY (Andrés, 2026-12-20); the browser's page owns
    // the window and the full screen, so DISPLAY has only the timing there.
    check(says(&page, SCHEMA, "\"id\":\"display\"") && !says(&page, SCHEMA, "\"id\":\"sync\"") &&
              says(&page, SCHEMA, PICCOLO_VIDEO_TIMING) && says(&page, SCHEMA, PICCOLO_VIDEO_CATCH_UP) &&
              !says(&page, SCHEMA, PICCOLO_LATENCY_WAIT_FOR_PRESENT),
          "DISPLAY in the browser: VIDEO TIMING and CATCH UP");
    check(!says(&page, SCHEMA, PICCOLO_LATENCY_RUN_AHEAD), "RUN-AHEAD only with INTERNAL RUN-AHEAD CALLBACK");

    check(has(row_of(&page, PICCOLO_AUDIO_DEVICE), "\"type\":\"enum\"") &&
              has(row_of(&page, PICCOLO_AUDIO_DEVICE), "{\"value\":\"SPEAKERS\",\"label\":\"SPEAKERS\"}]"),
          "SOUND: the devices connected now");
    check(has(value_of(&page, PICCOLO_AUDIO_LATENCY), "\"note\":\"TARGET NOW: 64 MS\""), "AUDIO LATENCY's note");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_AUDIO_DEVICE, "HEADPHONES");
    check(!frame(&page).changed, "a device that isn't there is refused");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_AUDIO_DEVICE, "SPEAKERS");
    check(frame(&page).changed, "one that is there is set");
    page.devices.clear();
    page.now += WEB_SHELL_INTERVAL_MS;
    web_shell_revision(&page.shell, VALUES);
    send(&page, WebShellCommand::set_scope, GLOBAL, nullptr, nullptr);
    frame(&page);
    check(has(value_of(&page, PICCOLO_AUDIO_DEVICE), "\"text\":\"SPEAKERS ("), "unplugged: its name, and that it's missing");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_AUDIO_RATE_CONTROL, "false");
    frame(&page);
    check(has(value_of(&page, PICCOLO_AUDIO_MAX_DEVIATION), "\"enabled\":false"), "no rate control: MAX DEVIATION is grey");

    check(says(&page, SCHEMA, "\"id\":\"input\",\"label\":\"INPUT\"") && says(&page, SCHEMA, PICCOLO_INPUT_HOLD_TIME) &&
              !says(&page, SCHEMA, PICCOLO_TOUCH_PAD_SLIDE_GRACE),
          "INPUT, with what the page's touch pad has");
    check(!settings_get_bool(&page.settings, PICCOLO_TOUCH_PAD_LOOK_SET), "the theme's pad at first");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_TOUCH_PAD_OPACITY, "20");
    check(frame(&page).changed && settings_get_bool(&page.settings, PICCOLO_TOUCH_PAD_LOOK_SET),
          "an opacity changed wins over the theme's");
    std::printf("the schema: %zu bytes in English\n", std::strlen(web_shell_document(&page.shell, SCHEMA)));
}

// The QUICK MENU: what the page is told and what it may press.
static void test_quick_menu()
{
    Page page;
    page_open(&page, "core", "game");
    page.quick_state.ports = true;
    web_shell_revision(&page.shell, SCHEMA);
    web_shell_revision(&page.shell, VALUES);
    web_shell_revision(&page.shell, LIVE);
    frame(&page);
    check(says(&page, SCHEMA, "\"quick\":[{\"id\":\"game\"") && says(&page, SCHEMA, "{\"id\":\"options\",\"label\":\"CORE SETTINGS\""),
          "the tabs");
    check(says(&page, SCHEMA, "quick:ports") && !says(&page, SCHEMA, "quick:screen_manager"), "only the widgets that open");
    check(says(&page, LIVE, "\"running\":true") && says(&page, LIVE, "\"open\":false"), "a game, and the menu closed");
    send(&page, WebShellCommand::run, 0, "quick:save", nullptr);
    check(frame(&page).quick.press == QuickMenuPress::none, "closed: nothing can be pressed");
    send(&page, WebShellCommand::run, 0, "quick:open", nullptr);
    check(frame(&page).quick.open, "the page opens it");

    page.menu.open = true;
    page.menu.page_draws = true;
    page.quick.on_top = true;
    page.menu.slots[2].used = true;
    std::snprintf(page.quick_state.labels[2], QUICK_MENU_LABEL_MAX, "2 at 10:30");
    page.now += WEB_SHELL_INTERVAL_MS;
    web_shell_revision(&page.shell, LIVE);
    web_shell_revision(&page.shell, VALUES);
    frame(&page);
    check(says(&page, LIVE, "\"open\":true") && says(&page, LIVE, "{\"id\":2,\"label\":\"2 at 10:30\",\"used\":true"), "the slots");
    check(has(value_of(&page, "state:load"), "\"enabled\":false"), "slot 1 is empty: no LOAD");
    send(&page, WebShellCommand::run, 1, "state:load", "");
    check(frame(&page).quick.press == QuickMenuPress::none, "... and it is refused");
    send(&page, WebShellCommand::run, 2, "state:load", "2 at 09:00");
    check(frame(&page).quick.press == QuickMenuPress::none, "another state there by now: refused");
    send(&page, WebShellCommand::run, 2, "state:load", "2 at 10:30");
    WebShellAction loaded = frame(&page);
    check(loaded.quick.press == QuickMenuPress::load && loaded.quick.slot_picked && loaded.quick.slot == 2, "LOAD slot 2");
    send(&page, WebShellCommand::run, 12, "state:pick", "");
    check(!frame(&page).quick.slot_picked, "there is no slot 12");
    send(&page, WebShellCommand::run, 0, "quick:tab", "remote");
    WebShellAction tab = frame(&page);
    check(tab.quick.tab && tab.quick.press == QuickMenuPress::invite, "NETPLAY: the link's title and picture are asked for");
    send(&page, WebShellCommand::run, 0, "quick:tab", "picture");
    tab = frame(&page);
    check(tab.quick.tab && tab.quick.page == QuickMenuPage::picture, "a tab of the page's");
    page.quick.on_top = false;
    send(&page, WebShellCommand::run, 0, "quick:close_game", nullptr);
    check(frame(&page).quick.press == QuickMenuPress::none, "covered by a widget: nothing can be pressed");

    page.quick.running = false;
    page.now += WEB_SHELL_INTERVAL_MS;
    web_shell_revision(&page.shell, SCHEMA);
    web_shell_revision(&page.shell, LIVE);
    frame(&page);
    check(says(&page, SCHEMA, "\"quick\":[]") && says(&page, LIVE, "\"running\":false,"), "no game, no menu");
}

// The QUICK MENU's PICTURE: settings at SCOPE, under the menu's own names.
static void test_quick_picture()
{
    Page page;
    page_open(&page, "core", "game");
    page.menu.open = true;
    page.menu.page_draws = true;
    page.menu.page = QuickMenuPage::picture;
    page.quick.on_top = true;
    page.scope.layer = SettingLayer::core;
    page.menu.presets.push_back(QuickMenuPreset{"crt/easy.glslp", "easy"});
    web_shell_revision(&page.shell, SCHEMA);
    web_shell_revision(&page.shell, VALUES);
    web_shell_revision(&page.shell, LIVE);
    frame(&page);
    check(says(&page, LIVE, "\"tab\":\"picture\""), "the tab that is up");
    check(says(&page, SCHEMA, "\"reset\":\"quick:picture\""), "its own RESET ALL");
    check(says(&page, SCHEMA, "{\"value\":\"crt/easy.glslp\",\"label\":\"easy\"}"), "the presets");
    check(has(row_of(&page, PICCOLO_VIDEO_GEOMETRY), "Geometry settings"), "the menu's name for it");
    check(!says(&page, SCHEMA, "picture:screen_layout") && !says(&page, SCHEMA, PICCOLO_SCREEN_GAP), "one screen: no layout");
    check(has(value_of(&page, "picture:params"), "\"enabled\":false"), "no shader: no PARAMETERS");

    send(&page, WebShellCommand::set, 1, PICCOLO_VIDEO_SHADER_PRESET, "crt/easy.glslp");
    check(frame(&page).changed, "a preset picked");
    check(std::strcmp(settings_get_at(&page.settings, SettingLayer::core, PICCOLO_VIDEO_SHADER_PRESET, nullptr), "crt/easy.glslp") == 0,
          "... at the core's scope");
    send(&page, WebShellCommand::set, 1, PICCOLO_VIDEO_SHADER_PRESET, "/etc/passwd");
    check(!frame(&page).changed, "a file that isn't listed is refused");
    send(&page, WebShellCommand::set, 1, PICCOLO_IMAGE_COLOR, "false");
    frame(&page);
    check(has(value_of(&page, PICCOLO_IMAGE_COLOR_PROFILE), "\"enabled\":false"), "COLOR off: no profile");
    send(&page, WebShellCommand::set, 1, PICCOLO_IMAGE_COLOR_PROFILE, "none");
    check(!frame(&page).changed, "... nor from the page");
    send(&page, WebShellCommand::set, 3, PICCOLO_VIDEO_SHADER_PRESET, "");
    frame(&page);
    const char* none = settings_get_layer(&page.settings, SettingLayer::game, PICCOLO_VIDEO_SHADER_PRESET);
    check(none != nullptr && none[0] == '\0', "NONE is kept at the game, over the core's");
    send(&page, WebShellCommand::reset_page, 1, "quick:picture", nullptr);
    frame(&page);
    check(settings_get_layer(&page.settings, SettingLayer::core, PICCOLO_VIDEO_SHADER_PRESET) == nullptr &&
              settings_get_layer(&page.settings, SettingLayer::core, PICCOLO_IMAGE_COLOR) == nullptr,
          "RESET ALL: off the core");

    // ADVANCED: PICTURE SETTINGS, a page under it.
    check(says(&page, SCHEMA, "\"reset\":\"quick:image\",\"parent\":\"picture\",\"opens\":\"picture:advanced\""), "ADVANCED's page");
    check(!row_of(&page, PICCOLO_IMAGE_BRIGHTNESS).empty() && !row_of(&page, PICCOLO_VIDEO_CROP_TOP).empty(), "its rows");
    send(&page, WebShellCommand::set, 1, PICCOLO_VIDEO_CROP_TOP, "8");
    check(frame(&page).changed, "a crop");
    send(&page, WebShellCommand::set, 1, PICCOLO_VIDEO_GEOMETRY, "false");
    frame(&page);
    check(has(value_of(&page, PICCOLO_VIDEO_CROP_TOP), "\"enabled\":false"), "GEOMETRY off: no crop");
    send(&page, WebShellCommand::reset_page, 1, "quick:image", nullptr);
    frame(&page);
    check(settings_get_layer(&page.settings, SettingLayer::core, PICCOLO_VIDEO_GEOMETRY) == nullptr &&
              settings_get_layer(&page.settings, SettingLayer::core, PICCOLO_VIDEO_CROP_TOP) != nullptr,
          "RESET ALL: a greyed row is kept");

    page.quick.running = false;
    send(&page, WebShellCommand::set, 0, PICCOLO_VIDEO_SHADER_PRESET, "crt/easy.glslp");
    check(!frame(&page).changed, "no game, no PICTURE");
}

// CORE SETTINGS and CONTROLS: the core's own options and devices.
static void test_quick_core()
{
    Page page;
    page_open(&page, "core", "game");
    static LibretroHost host;   // (big)
    const retro_variable variables[] = {{"core_region", "Region; Auto|NTSC|PAL"}, {"core_speed", "Speed; 1|2"}, {nullptr, nullptr}};
    libretro_options_register_v0(&host.options, variables);
    host.game_loaded = true;
    host.input_info.port_count = 2;
    host.input_info.ports[0].count = 2;
    host.input_info.ports[0].types[0].id = 1;
    host.input_info.ports[0].types[1].id = 2;
    std::snprintf(host.input_info.ports[0].types[0].description, LIBRETRO_INPUT_TEXT_MAX, "PAD");
    std::snprintf(host.input_info.ports[0].types[1].description, LIBRETRO_INPUT_TEXT_MAX, "MOUSE");
    host.port_devices[0] = 1;
    CoreOptionsStore store;
    core_options_store_set_context(&store, "core", "", "game");
    core_options_store_set(&store, CoreOptionLayer::game, "core_region", "PAL", "Auto");
    CoreOptionsUi options_ui;
    CoreOptionsUiState options;
    options.strings = page.view.strings;
    options.store = &store;
    options.options = &host.options;
    options.has_game = true;
    page.quick.options_ui = &options_ui;
    page.quick.options = &options;
    page.quick.host = &host;
    page.quick.ports = 2;
    page.quick.on_top = true;
    page.menu.open = true;
    page.menu.page_draws = true;
    page.menu.page = QuickMenuPage::options;
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        web_shell_revision(&page.shell, i);
    }
    frame(&page);
    check(has(row_of(&page, "option:core_region"), "\"layer\":\"options:save_to\""), "an option goes to SAVE TO's layer");
    check(has(value_of(&page, "option:core_region"), "\"value\":\"Auto\",\"set_in\":[\"game\"],\"can_reset\":false"),
          "at the core: its default, and the game has its own");
    send(&page, WebShellCommand::set, 1, "option:core_region", "NTSC");
    WebShellAction action = frame(&page);
    check(action.quick.option.set && std::strcmp(action.quick.option.value, "NTSC") == 0, "an option set");
    check(!action.changed, "... which is no setting");
    send(&page, WebShellCommand::set, 1, "option:core_region", "MOON");
    check(!frame(&page).quick.option.set, "a value it doesn't have");
    send(&page, WebShellCommand::reset, 3, "option:core_region", nullptr);
    check(frame(&page).quick.option.clear == 2, "its G box: off the game");
    send(&page, WebShellCommand::set, 0, "options:save_to", "folder");
    frame(&page);
    check(options_ui.layer == CoreOptionLayer::core, "no folder to save to");
    send(&page, WebShellCommand::set, 0, "options:save_to", "game");
    frame(&page);
    check(has(value_of(&page, "option:core_region"), "\"value\":\"PAL\""), "SAVE TO the game: its value");

    page.menu.page = QuickMenuPage::controls;
    page.now += WEB_SHELL_INTERVAL_MS;
    frame(&page);
    check(!says(&page, SCHEMA, "option:core_region"), "the options only while their tab is up");
    check(has(value_of(&page, "controls:device:0"), "\"value\":\"1\",\"text\":\"PAD\",\"enabled\":true"), "a port's device");
    check(has(value_of(&page, "controls:device:1"), "\"enabled\":false"), "a port with nothing to choose");
    send(&page, WebShellCommand::set, 0, "controls:device:0", "2");
    action = frame(&page);
    check(action.quick.device_picked && action.quick.port == 0 && action.quick.device == 2, "the mouse on port 1");
    send(&page, WebShellCommand::set, 0, "controls:device:0", "9");
    check(!frame(&page).quick.device_picked, "a device it doesn't have");
    libretro_options_free(&host.options);
}

// The HUD: STATISTICS' numbers, for the page's card.
static void test_hud()
{
    Page page;
    page_open(&page, "core", "game");
    FpsMeter meter;
    meter.has_numbers = true;
    meter.core_fps = 59.7;
    meter.screen_hz = 120.0;
    meter.work_ms = 6.14;
    page.quick.hud.meter = &meter;
    page.quick.hud.target_fps = 59.73;
    page.quick.hud.statistics = PICCOLO_STATISTICS_DETAILED;
    FpsMeterFacts facts;
    facts.target_fps = 59.73;
    facts.period_ms = 10.0;
    FpsMeterWords words;
    FpsMeterCard card;
    fps_meter_card(&meter, FpsMeterLevel::detailed, &facts, &words, &card);
    page.quick.hud.card = &card;
    web_shell_revision(&page.shell, LIVE);
    web_shell_revision(&page.shell, SCHEMA);
    frame(&page);
    check(says(&page, LIVE, "\"level\":\"detailed\"") && says(&page, LIVE, "\"bars\":4") && says(&page, LIVE, "\"title\":\"59.7 FPS\""), "at full speed");
    check(says(&page, LIVE, "{\"label\":\"WORK\",\"text\":\"6.1 MS\",\"tone\":0}"), "DETAILED has the three numbers");
    check(!says(&page, LIVE, "\"graph\""), "and no graph");
    check(!says(&page, SCHEMA, PICCOLO_STATISTICS_POSITION), "its card is dragged: no POSITION");
    meter.times_ms[0] = 30.0f;   // three periods: red, and the graph's whole height
    meter.times_next = 1;
    meter.times_count = 1;
    meter.missed = 2;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    page.quick.hud.statistics = PICCOLO_STATISTICS_TIMING;
    page.now += WEB_SHELL_INTERVAL_MS;
    web_shell_revision(&page.shell, LIVE);
    frame(&page);
    check(says(&page, LIVE, "\"level\":\"timing\"") && says(&page, LIVE, "\"after\":3") && says(&page, LIVE, "\"period\":\"10.0 MS\""), "TIMING has the graph");
    check(says(&page, LIVE, "{\"height\":100,\"tone\":2}"), "a frame of three periods is red and fills it");
    check(says(&page, LIVE, "\"text\":\"2\",\"tone\":2}") && says(&page, LIVE, "\"trouble\":true"), "what went wrong has its color");
    page.quick.hud.statistics = PICCOLO_STATISTICS_OFF;
    page.quick.hud.card = nullptr;
    meter.core_fps = 40.0;
    page.now += WEB_SHELL_INTERVAL_MS;
    web_shell_revision(&page.shell, LIVE);
    frame(&page);
    check(says(&page, LIVE, "\"level\":\"off\"") && says(&page, LIVE, "\"bars\":1") && !says(&page, LIVE, "\"lines\""), "OFF: the square's bars alone, and a slow game");
    send(&page, WebShellCommand::set, 0, PICCOLO_STATISTICS, "fps");
    frame(&page);
    check(piccolo_settings_statistics(&page.settings) == PICCOLO_STATISTICS_FPS, "the square is STATISTICS' switch");
}

// NETPLAY: MODE, the link, its seats and the guests.
static void test_quick_remote()
{
    Page page;
    page_open(&page, "core", "game");
    static GuestSession session;
    static NetplayRoomState guests;
    guests.network = true;
    guests.network_enabled = true;
    guests.internet = true;
    guests.game = true;
    guests.strings = page.view.strings;
    page.quick.remote.session = &session;
    page.quick.remote.guest = &guests;
    page.quick.on_top = true;
    page.menu.open = true;
    page.menu.page_draws = true;
    page.menu.page = QuickMenuPage::remote;
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        web_shell_revision(&page.shell, i);
    }
    frame(&page);
    check(has(value_of(&page, "remote:link"), "NO LINK YET") && !says(&page, SCHEMA, "remote:copy"), "no link yet");
    check(says(&page, SCHEMA, "\"value\":\"stream\",\"label\":\"STREAM\",\"enabled\":true") &&
              says(&page, SCHEMA, "\"value\":\"link\",\"label\":\"PASSTHROUGH\",\"enabled\":false") &&
              says(&page, SCHEMA, "TURN ON NETPLAY IN EXPERIMENTAL FEATURES") && says(&page, SCHEMA, "remote:players"),
          "without NETPLAY: only STREAM can be chosen, and MODE says why");
    send(&page, WebShellCommand::run, 0, "remote:create", nullptr);
    check(frame(&page).quick.guest.press == NetplayRoomPress::create, "CREATE ROOM");
    page.quick.remote.blocked = "NETWORKING IS OFF";
    send(&page, WebShellCommand::run, 0, "remote:create", nullptr);
    check(frame(&page).quick.guest.press == NetplayRoomPress::none, "... not while something is missing");
    check(has(value_of(&page, "remote:link"), "NETWORKING IS OFF"), "... which it says");
    page.quick.remote.blocked = nullptr;
    check(has(value_of(&page, "remote:room"), "\"private\""), "ROOM: PRIVATE, a STREAM room too");
    check(says(&page, SCHEMA, "ON ANY LIST") && !says(&page, SCHEMA, "DEVICES ON THE LOCAL NETWORK SEE"),
          "... which no list has, and ROOM says so");
    send(&page, WebShellCommand::set, 0, "remote:room", "public");
    WebShellAction room = frame(&page);
    check(room.quick.guest.public_changed && room.quick.guest.is_public, "ROOM to PUBLIC");
    send(&page, WebShellCommand::set, 0, "remote:room", "everyone");
    check(!frame(&page).quick.guest.public_changed, "... and nothing else");

    session.live = true;
    std::snprintf(session.link_text, sizeof(session.link_text), "https://example.test/j/abc");
    page.quick.remote.qr = "101/010/111";
    guests.guests[1].present = true;
    guests.guests[1].port = 1;
    guests.guests[1].key[0] = 0xAB;
    std::snprintf(guests.guests[1].name, sizeof(guests.guests[1].name), "Jolly");
    page.now += WEB_SHELL_INTERVAL_MS;
    frame(&page);
    check(has(value_of(&page, "remote:copy"), "https://example.test/j/abc"), "the link, for the page to copy");
    check(has(value_of(&page, "remote:guest:1"), "PLAYER, PORT 2"), "a guest and its port");
    send(&page, WebShellCommand::set, 0, "remote:spectators", "3");
    WebShellAction action = frame(&page);
    check(action.quick.guest.seats_changed && action.quick.guest.players == 2 && action.quick.guest.spectators == 3, "the seats");
    send(&page, WebShellCommand::set, 0, "remote:players", "999");
    check(!frame(&page).quick.guest.seats_changed, "more seats than there are");
    send(&page, WebShellCommand::run, 1, "remote:kick", "0000000000000000");
    check(!frame(&page).quick.guest.kick, "another guest there by now: nobody is kicked");
    send(&page, WebShellCommand::run, 1, "remote:kick", "ab00000000000000");
    action = frame(&page);
    check(action.quick.guest.kick && !action.quick.guest.ban && action.quick.guest.kick_peer == 1, "KICK");
    // A PUBLIC room: its name on the list, and a device from it that waits for an answer.
    session.want_public = true;
    session.is_public = true;
    std::snprintf(guests.public_name, sizeof(guests.public_name), "Lively Lynx");
    guests.ask_count = 1;
    guests.asks[0].peer = 4;
    guests.asks[0].key[0] = 0xCD;
    std::snprintf(guests.asks[0].name, sizeof(guests.asks[0].name), "Sleepy");
    page.now += WEB_SHELL_INTERVAL_MS;
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        web_shell_revision(&page.shell, i);   // (the page still asks: a while went by)
    }
    frame(&page);
    check(has(value_of(&page, "remote:listed"), "PUBLIC · Lively Lynx") && !says(&page, SCHEMA, "remote:room"), "PUBLIC, by its name");
    check(has(value_of(&page, "remote:ask:4"), "WANTS TO JOIN"), "a device that asks");
    send(&page, WebShellCommand::run, 4, "remote:accept", "ab00000000000000");
    check(!frame(&page).quick.guest.answer, "another device there by now: nobody is let in");
    send(&page, WebShellCommand::run, 4, "remote:accept", "cd00000000000000");
    action = frame(&page);
    check(action.quick.guest.answer && action.quick.guest.answer_accept && action.quick.guest.answer_peer == 4 &&
              action.quick.guest.answer_key[0] == 0xCD, "ACCEPT");
    send(&page, WebShellCommand::run, 4, "remote:refuse", "cd00000000000000");
    action = frame(&page);
    check(action.quick.guest.answer && !action.quick.guest.answer_accept, "REFUSE");
    send(&page, WebShellCommand::set, 0, "remote:room", "private");
    check(!frame(&page).quick.guest.public_changed, "ROOM can't change while the room is there");
    guests.ask_count = 0;
    session.is_public = false;
    session.want_public = false;
    send(&page, WebShellCommand::run, 0, "remote:stop", nullptr);
    check(frame(&page).quick.guest.press == NetplayRoomPress::close, "CLOSE ROOM");

    // A PASSTHROUGH room (NETPLAY on, the core gave netpacket): MODE, the consoles
    // in place of PLAYERS and SPECTATORS, each guest by its console.
    guests.netplay = true;
    guests.offered.link = true;
    session.mode = GuestSessionMode::link;
    session.live_mode = GuestSessionMode::link;
    session.netplay = true;
    guests.guests[1].netplay_seat = 1;
    guests.guests[1].netplay_ready = true;
    page.now += WEB_SHELL_INTERVAL_MS;
    frame(&page);
    check(says(&page, SCHEMA, "remote:mode") && !says(&page, SCHEMA, "remote:players") &&
          !says(&page, SCHEMA, "remote:spectators"), "a PASSTHROUGH room: MODE, and no PLAYERS or SPECTATORS");
    check(has(value_of(&page, "remote:mode"), "\"link\""), "... MODE says so");
    check(has(value_of(&page, "remote:guest:1"), "CONSOLE 2"), "... a guest by its console");
    check(has(value_of(&page, "remote:count"), "GUESTS 1 OF 3"), "... and how many are in");
    send(&page, WebShellCommand::set, 0, "remote:mode", "stream");
    action = frame(&page);
    check(action.quick.guest.mode_changed && action.quick.guest.mode == GuestSessionMode::stream, "MODE to STREAM");
    send(&page, WebShellCommand::set, 0, "remote:mode", "link");
    check(!frame(&page).quick.guest.mode_changed, "... and the mode it is changes nothing");
    check(says(&page, SCHEMA, "\"value\":\"rollback\",\"label\":\"ROLLBACK\",\"enabled\":false"), "ROLLBACK isn't offered: greyed");
    send(&page, WebShellCommand::set, 0, "remote:mode", "rollback");
    check(!frame(&page).quick.guest.mode_changed, "... and nothing changes to it");

    // A ROLLBACK room: one console, its players.
    guests.offered.rollback = true;
    session.live_mode = GuestSessionMode::rollback;
    netplay_room_set_seats(&session, &guests);
    page.now += WEB_SHELL_INTERVAL_MS;
    frame(&page);
    check(has(value_of(&page, "remote:mode"), "\"rollback\""), "a ROLLBACK room: MODE says so");
    check(has(value_of(&page, "remote:guest:1"), "PLAYER 2"), "... a guest is a player");
    check(has(value_of(&page, "remote:count"), "GUESTS 1 OF 1"), "... and there is one seat");
}

// The sidebar closed: nothing is written, and what was sent still runs.
static void test_closed()
{
    Page page;
    page_open(&page, "", "");
    web_shell_revision(&page.shell, SCHEMA);
    frame(&page);
    page.now += WEB_SHELL_ASKED_MS + WEB_SHELL_INTERVAL_MS;
    check(!web_shell_busy(&page.shell, page.now), "not asked any more: nothing to do");
    send(&page, WebShellCommand::set, GLOBAL, PICCOLO_PAUSE_IN_MENU, "false");
    check(web_shell_busy(&page.shell, page.now) && frame(&page).changed, "a command runs anyway");
    check(has(value_of(&page, PICCOLO_PAUSE_IN_MENU), "\"value\":\"true\""), "... but nothing is written");
    web_shell_revision(&page.shell, VALUES);
    frame(&page);
    check(has(value_of(&page, PICCOLO_PAUSE_IN_MENU), "\"value\":\"false\""), "asked again: written again");
}

// NETWORK: nothing in it can be overridden, so it is at GLOBAL during a game too.
static void test_network()
{
    Page page;
    page_open(&page, "core", "game");
    page.view.device_id = "AB12";
    page.view.beacon_status = "READY";
    web_shell_revision(&page.shell, SCHEMA);
    frame(&page);
    check(says(&page, SCHEMA, "\"id\":\"network\"") && says(&page, SCHEMA, PICCOLO_NET_BEACON), "the NETWORK page");
    check(!says(&page, SCHEMA, PICCOLO_NET_PORT) && !says(&page, SCHEMA, "\"net_internet\""),
          "the browser: no port, and no switch for the internet");
    check(says(&page, SCHEMA, "\"key\":\"net_device_id\",\"type\":\"info\"") &&
              value_of(&page, "net_device_id").find("AB12") != std::string::npos &&
              value_of(&page, "net_beacon_status").find("READY") != std::string::npos,
          "DEVICE ID and STATUS");
    check(value_of(&page, PICCOLO_NET_NAME).find("\"enabled\":true") != std::string::npos, "changed during a game too");
    send(&page, WebShellCommand::set, CORE, PICCOLO_NET_NAME, "KITCHEN");
    check(frame(&page).changed && settings_get_layer(&page.settings, SettingLayer::global, PICCOLO_NET_NAME) != nullptr &&
              settings_get_layer(&page.settings, SettingLayer::core, PICCOLO_NET_NAME) == nullptr,
          "set at GLOBAL, whatever the SCOPE");
    send(&page, WebShellCommand::reset_page, CORE, "network", nullptr);
    check(frame(&page).changed && settings_get_layer(&page.settings, SettingLayer::global, PICCOLO_NET_NAME) == nullptr,
          "RESET ALL at GLOBAL");

    std::vector<SettingsLayoutRow> remote;
    SettingsLayoutSystem system;
    settings_layout(&system, &remote);
    bool listed = false;
    for (size_t i = 0; i < remote.size(); i++)
    {
        listed = listed || std::strcmp(remote[i].page, "network") == 0;
    }
    check(!listed, "a paired device never gets NETWORK");
}

// RECENT, FOLDERS, the CORE SETTINGS MANAGER and ABOUT.
static void test_system()
{
    Page page;
    page_open(&page, "core", "game");
    std::vector<std::string> recents = {"Sonic", "Mario"};
    CoreOptionsStore store;
    CoreOptionsCache cache;
    core_options_store_set_context(&store, "core", "", "game");
    core_options_store_set(&store, CoreOptionLayer::game, "core_region", "PAL", "Auto");
    CoreOptionsUi options_ui;
    CoreOptionsUiState options;
    options.strings = page.view.strings;
    options.store = &store;
    options.cache = &cache;
    options.running_core = "core";
    WebSystemView system;
    system.strings = page.view.strings;
    system.settings = &page.settings;
    system.recents = &recents;
    system.saves_folder = "/piccolo/saves";
    system.version = "1.2";
    std::snprintf(system.help_keys.names[static_cast<uint32_t>(InputAction::hotkey_save_state)].keyboard, sizeof(HelpKeyNames::keyboard), "F2");
    system.options_ui = &options_ui;
    system.options = &options;
    page.view.system = &system;
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        web_shell_revision(&page.shell, i);
    }
    frame(&page);
    check(has(row_of(&page, "recent:1"), "\"label\":\"Mario\"") && says(&page, SCHEMA, "\"tab\":true"), "RECENT's games");
    send(&page, WebShellCommand::run, 1, "recent:1", "Mario");
    check(frame(&page).system.recent == 1, "a game picked in RECENT");
    check(says(&page, VALUES, "CORE MANAGER lists them") && says(&page, VALUES, "\"value\":\"F2\""), "HELP: its texts and the keys bound now");
    check(!says(&page, SCHEMA, "THE TOUR") && !says(&page, VALUES, "The arrows of the first start"),
          "... without the tour: the browser has none");
    send(&page, WebShellCommand::run, 0, "recent:0", "Mario");
    check(frame(&page).system.recent == -1, "another game there by now: nothing starts");
    send(&page, WebShellCommand::run, 0, "recents:clear", nullptr);
    check(frame(&page).system.clear_recents, "CLEAR RECENT");

    check(says(&page, SCHEMA, "\"parent\":\"general\""), "FOLDERS, from GENERAL");
    check(has(value_of(&page, PICCOLO_PATH_SAVES), "\"value\":\"/piccolo/saves\""), "a folder's default");
    send(&page, WebShellCommand::set, 0, PICCOLO_PATH_SAVES, "/piccolo/mine");
    check(frame(&page).system.folders_changed && has(value_of(&page, PICCOLO_PATH_SAVES), "/piccolo/mine"), "a folder chosen");
    send(&page, WebShellCommand::set, 0, PICCOLO_PATH_SAVES, "mine");
    check(!frame(&page).system.folders_changed, "not a whole path");
    send(&page, WebShellCommand::reset, 0, PICCOLO_PATH_SAVES, nullptr);
    check(frame(&page).system.folders_changed && has(value_of(&page, PICCOLO_PATH_SAVES), "/piccolo/saves"), "its RESET");
    send(&page, WebShellCommand::set, 0, "folders:add_game", "/piccolo/games/nes");
    check(frame(&page).system.folders_changed && has(value_of(&page, PICCOLO_PATH_GAMES[0]), "/piccolo/games/nes"), "a game folder added");
    send(&page, WebShellCommand::set, 0, "folders:add_game", "/piccolo/games/nes");
    check(!frame(&page).system.folders_changed, "... not twice");
    send(&page, WebShellCommand::run, 0, "folders:remove_game", "/piccolo/games/nes");
    check(frame(&page).system.folders_changed && settings_get_text(&page.settings, PICCOLO_PATH_GAMES[0])[0] == '\0', "... and removed");

    check(has(value_of(&page, "manager:core"), "\"value\":\"core\""), "the manager's core");
    check(has(row_of(&page, "stored:0:0"), "core_region") && has(value_of(&page, "stored:0:0"), "PAL"), "a stored value");
    std::vector<std::string> sections;
    core_options_store_sections_of(&store, "core", &sections);
    check(sections.size() == 1, "the game's section");
    send(&page, WebShellCommand::run, 0, "manager:entry", (sections[0] + "\ncore_region").c_str());
    WebShellAction action = frame(&page);
    check(action.system.manager.press == CoreOptionsManagerPress::delete_entry && action.system.manager.section == sections[0] &&
          action.system.manager.key == "core_region", "its RESET");
    send(&page, WebShellCommand::run, 0, "stored_section:0", sections[0].c_str());
    check(frame(&page).system.manager.press == CoreOptionsManagerPress::delete_section, "a section's RESET");
    send(&page, WebShellCommand::run, 0, "manager:all", "other");
    check(frame(&page).system.manager.press == CoreOptionsManagerPress::none, "RESET ALL of another core");
    send(&page, WebShellCommand::run, 0, "manager:all", "core");
    check(frame(&page).system.manager.press == CoreOptionsManagerPress::delete_all, "RESET ALL");
    check(has(value_of(&page, "about:version"), "piccolo 1.2"), "ABOUT");
}

static void ask_all(Page* page)
{
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        web_shell_revision(&page->shell, i);
    }
}

// The documents again, after what they tell changed.
static void later(Page* page)
{
    page->now += WEB_SHELL_INTERVAL_MS;
    frame(page);
}

static void run(Page* page, const char* key, int32_t a, const char* text)
{
    check(web_shell_command(&page->shell, static_cast<int32_t>(WebShellCommand::run), a, 0, key, text), "the press is queued");
}

// NETWORK's DEVICES.
static void test_devices()
{
    Page page;
    page_open(&page, "core", "game");
    static NetWindowState net;
    net.devices_known = true;
    net.link_known = true;
    net.offers = NET_CAPS_ALL;
    net.uses = NET_CAP_SHARE;
    NetWindowDevice device;
    device.record.name = "KITCHEN PC";
    device.record.key[0] = 0xAB;
    device.record.grants = NET_CAP_STREAM;
    device.record.signed_build = false;
    net.devices.push_back(device);
    net.peers[2].connected = true;
    net.peers[2].key[0] = 0xAB;
    net.peers[2].name = "KITCHEN PC";
    WebNetworkView network;
    network.strings = page.view.strings;
    page.view.network = &network;
    ask_all(&page);
    frame(&page);
    check(says(&page, SCHEMA, "\"id\":\"network_devices\"") && !says(&page, SCHEMA, "KITCHEN PC"), "DEVICES is empty while it isn't up");
    network.net = &net;
    later(&page);
    char id[32];
    net_key_fingerprint(device.record.key, id, sizeof(id));
    std::string key = std::string("device:") + id + ":";
    check(has(row_of(&page, (key + "3").c_str()), "\"confirm\""), "FILE TRANSFER for an unsigned build asks first");
    check(has(value_of(&page, (key + "1").c_str()), "\"value\":\"true\""), "what it is granted");
    send(&page, WebShellCommand::set, 0, (key + "3").c_str(), "true");
    WebShellAction action = frame(&page);
    check(action.network.net.set_grants && action.network.net.grants == (NET_CAP_STREAM | NET_CAP_SHARE) && action.network.net.key[0] == 0xAB,
          "a permission, beside the others");
    check(!action.changed, "... which is no setting");
    run(&page, (key + "forget").c_str(), 0, "");
    check(frame(&page).network.net.forget, "FORGET");
    run(&page, (key + "connect").c_str(), 0, "");
    check(frame(&page).network.net.connect, "CONNECT");
    run(&page, "device:other:forget", 0, "");
    check(!frame(&page).network.net.forget, "a device that isn't there");
    run(&page, "network:disconnect", 0, (std::string("2/") + id).c_str());
    action = frame(&page);
    check(action.network.net.disconnect && action.network.net.disconnect_peer == 2, "DISCONNECT");
    run(&page, "network:disconnect", 0, (std::string("1/") + id).c_str());
    check(!frame(&page).network.net.disconnect, "... not another connection");
}

// NETWORK's PAIR: its steps.
static void test_pair()
{
    Page page;
    page_open(&page, "core", "game");
    static PairWindow window;
    static Pairing pairing;
    static PairWindowState state;
    static NetShareLinkStatus link;
    state.strings = page.view.strings;
    state.link = &link;
    state.network = true;
    window.panel = true;
    WebNetworkView network;
    network.strings = page.view.strings;
    network.window = &window;
    network.pairing = &pairing;
    network.pair = &state;
    page.view.network = &network;
    ask_all(&page);
    frame(&page);
    run(&page, "pair:enter", 0, "");
    WebShellAction action = frame(&page);
    check(action.network.enter_code && action.network.pair.press == PairWindowPress::pair, "ENTER A CODE");
    run(&page, "pair:submit", 0, "");
    check(frame(&page).network.pair.press == PairWindowPress::none, "no code is asked for yet");
    run(&page, "pair:generate", 0, "");
    check(frame(&page).network.generate_code, "GENERATE A CODE");

    pairing.try_.step = NetPairStep::typing;
    pairing.try_.internet = true;
    later(&page);
    send(&page, WebShellCommand::set, 0, "pair:code", "123 456-789");
    action = frame(&page);
    check(action.network.typed && action.network.code == "123456789", "a code, as it was pasted");
    run(&page, "pair:submit", 0, "");
    check(frame(&page).network.pair.press == PairWindowPress::submit, "PAIR");

    window.mode = PairMode::code;
    pairing.offer.shown = true;
    std::snprintf(pairing.offer.shown_code, sizeof(pairing.offer.shown_code), "123456789");
    later(&page);
    check(has(value_of(&page, "pair:shown_code"), "123 456 789"), "our code");
    send(&page, WebShellCommand::set, 0, "pair:shown:0", "true");
    action = frame(&page);
    check(action.network.pair.shown_grants && action.network.pair.shown_grants_value == NET_CAP_GAMEPAD, "what it will be allowed");

    pairing.offer.request = true;
    pairing.offer.request_peer = 3;
    pairing.offer.request_info.kind = NetAppKind::piccolo;
    pairing.offer.request_info.uses = NET_CAPS_ALL;
    std::snprintf(pairing.offer.request_info.name, sizeof(pairing.offer.request_info.name), "KITCHEN PC");
    later(&page);
    check(says(&page, SCHEMA, "KITCHEN PC"), "a device asks");
    send(&page, WebShellCommand::set, 0, "pair:request:2:0", "true");
    check(!frame(&page).network.pair.request_grants, "another request's permission");
    send(&page, WebShellCommand::set, 0, "pair:request:3:0", "true");
    action = frame(&page);
    check(action.network.pair.request_grants && action.network.pair.on_request && action.network.pair.request_peer == 3, "its permission");
    run(&page, "pair:cancel", 0, "");
    action = frame(&page);
    check(action.network.pair.press == PairWindowPress::cancel && action.network.pair.on_request, "CANCEL refuses it");
}

// INPUT's HOTKEYS and DEVICES, with a keyboard.
static void test_input()
{
    Page page;
    page_open(&page, "core", "game");
    static InputSystem input;
    static InputSdl sdl;
    static InputLayouts layouts;
    InputDevice keyboard;
    keyboard.id = 7;
    keyboard.kind = InputDeviceKind::keyboard;
    keyboard.name = "KEYBOARD";
    keyboard.connected = true;
    input.devices.devices.push_back(keyboard);
    InputBindingSet bindings = {};
    check(input_add_controller(&input, 7, "KEYBOARD", &bindings) == 0, "a keyboard");
    InputWindow window;
    BindCapture capture;
    InputWindowState state;
    input_window_state(&state, &input, &sdl, page.view.strings, &page.settings, "core", "game", &layouts, 1000);
    WebInputView view;
    view.page = WEB_PAGE_INPUT_HOTKEYS;
    view.state = &state;
    view.window = &window;
    view.capture = &capture;
    page.view.input = &view;
    ask_all(&page);
    frame(&page);
    const int32_t action_number = static_cast<int32_t>(InputAction::hotkey_rewind) * static_cast<int32_t>(INPUT_SOURCES_PER_ACTION);
    std::string key = "bind:" + std::to_string(static_cast<uint32_t>(InputAction::hotkey_rewind)) + ":0";
    check(has(value_of(&page, key.c_str()), "\"value\":\"NONE\""), "a hotkey with nothing");
    check(!says(&page, SCHEMA, "input:hotkey_mode"), "no HOTKEY MODE for a keyboard");
    run(&page, "input:set", action_number, "0/7");
    WebShellAction action = frame(&page);
    check(action.input.press == InputWindowPress::set && action.input.input_action == InputAction::hotkey_rewind && action.input.row == 0, "SET");
    run(&page, "input:set", action_number, "0/8");
    check(frame(&page).input.press == InputWindowPress::none, "another controller there by now");
    run(&page, "input:set", 0, "0/7");
    check(frame(&page).input.press == InputWindowPress::none, "an action of another page");
    run(&page, "input:bind_all", 0, "0/7");
    action = frame(&page);
    check(action.input.press == InputWindowPress::bind_all && action.input.input_action == InputAction::hotkey_enable &&
          action.input.last == InputAction::hotkey_help, "BIND ALL");
    input_window_apply(&window, &capture, &action.input, &input, &page.settings, 1000);
    later(&page);
    check(capture.active && has(row_of(&page, "input:cancel"), "CANCEL"), "... under way");
    run(&page, "input:defaults", 0, "0/7");
    check(frame(&page).input.press == InputWindowPress::none, "nothing else meanwhile");
    run(&page, "input:cancel", 0, "0/7");
    action = frame(&page);
    check(action.input.press == InputWindowPress::cancel, "CANCEL");
    input_window_apply(&window, &capture, &action.input, &input, &page.settings, 1000);

    view.page = WEB_PAGE_INPUT_DEVICES;
    later(&page);
    send(&page, WebShellCommand::set, 0, "input_name:0/7", "MY KEYS");
    action = frame(&page);
    check(action.input.rename && std::strcmp(action.input.name, "MY KEYS") == 0, "a controller's name");
    run(&page, "input_device:7:split", 0, "");
    action = frame(&page);
    check(action.input.press == InputWindowPress::add_player && action.input.device_id == 7, "SPLIT");
    input_window_apply(&window, &capture, &action.input, &input, &page.settings, 1000);
    later(&page);
    run(&page, "input_remove:1/7", 0, "1/7");
    action = frame(&page);
    check(action.input.press == InputWindowPress::remove_player && action.input.controller == 1, "... and that player removed");
}

// What piccolo asks by itself, and the page it wants seen.
static void test_question()
{
    Page page;
    page_open(&page, "", "");
    WebQuestion question;
    page.view.question = &question;
    ask_all(&page);
    frame(&page);
    check(!says(&page, LIVE, "\"question\""), "nothing is asked");
    question.id = "safe_start";
    question.title = "SAFE START";
    question.buttons = {"YES", "NO"};
    question.closed = 1;
    page.view.go = 1;
    page.view.go_page = "pair";
    later(&page);
    check(says(&page, LIVE, "\"question\":{\"id\":\"safe_start\"") && says(&page, LIVE, "\"go\":1,\"go_page\":\"pair\""), "a question");
    run(&page, "question:other", 0, "");
    check(frame(&page).answer.id.empty(), "the answer to another one");
    run(&page, "question:safe_start", 2, "");
    check(frame(&page).answer.id.empty(), "an answer it hasn't got");
    run(&page, "question:safe_start", 1, "text");
    WebShellAction action = frame(&page);
    check(action.answer.id == "safe_start" && action.answer.button == 1 && action.answer.text == "text", "its answer");
    run(&page, "page", 0, "pair");
    frame(&page);
    check(std::strcmp(page.shell.page, "pair") == 0, "the page that is up");
}

int main()
{
    test_devices();
    test_pair();
    test_input();
    test_question();
    test_system();
    test_network();
    test_interface();
    test_other_pages();
    test_quick_menu();
    test_quick_picture();
    test_quick_core();
    test_quick_remote();
    test_hud();
    test_closed();
    test_documents();
    test_commands();
    test_scopes();
    return test_result("web shell");
}

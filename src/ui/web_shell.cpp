#include "web_shell.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "host_log.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"

// The schema has every text in the app's language, the help too, and one
// section of the core's options (some cores have hundreds of values).
static const size_t DOCUMENT_SIZES[WEB_SHELL_DOCUMENTS] = {640 * 1024, 128 * 1024, 16 * 1024};
static const char* const DOCUMENT_NAMES[WEB_SHELL_DOCUMENTS] = {"schema", "values", "live"};

// In SETTINGS_SCOPE_LAYERS' order, which is the commands' numbers.
static const char* const SCOPE_IDS[SETTINGS_SCOPES] = {"global", "core", "folder", "game"};

// GENERAL's MEASURE AGAIN, an action row.
static const char* const ACTION_MEASURE_AGAIN = "rewind_measure_again";

// NETWORK's two lines that are only read.
static const char* const INFO_DEVICE_ID = "net_device_id";
static const char* const INFO_BEACON_STATUS = "net_beacon_status";

// INTERFACE's themes, which aren't settings themselves (ui_themes.h).
static const char* const ROW_THEME = "interface:theme";
static const char* const ROW_CUSTOM_THEME = "interface:custom_theme";
static const char* const ACTION_PAGE = "page";   // the page the sidebar is on now
static const char* const ACTION_SAVE_THEME = "interface:save_theme";
static const char* const THEME_CUSTOM = "custom";   // THEME's last choice (a theme's id is never this word)
constexpr int32_t THEME_NAME_MAX = 47;              // as the window's field

// The QUICK MENU's PICTURE, as quick_menu_window.cpp draws it. Its page's name
// in `reset_page`, apart from SETTINGS' PICTURE.
static const char* const QUICK_PICTURE = "quick:picture";
// Its ADVANCED: IMAGE SETTINGS, as image_window.cpp draws it.
static const char* const QUICK_IMAGE = "quick:image";

struct PictureRow
{
    const char* section;
    const char* key;
    Str         label;   // the menu's own name for it (count: the setting's)
    Str         help;
};

static const PictureRow PICTURE_ROWS[] = {
    {"", PICCOLO_SCREEN_GAP, Str::count, Str::count},
    {"settings", PICCOLO_VIDEO_FILTER, Str::count, Str::count},
    {"settings", PICCOLO_VIDEO_SCALING, Str::count, Str::count},
    {"settings", PICCOLO_VIDEO_GEOMETRY, Str::quick_menu_geometry, Str::quick_menu_geometry_help},
    {"settings", PICCOLO_IMAGE_COLOR, Str::quick_menu_color, Str::quick_menu_color_help},
    {"settings", PICCOLO_IMAGE_COLOR_PROFILE, Str::count, Str::count},
    {"shaders", PICCOLO_VIDEO_SHADER_PRESET, Str::quick_menu_shader_preset, Str::quick_menu_shader_preset_help},
};
constexpr size_t PICTURE_ROW_COUNT = sizeof(PICTURE_ROWS) / sizeof(PICTURE_ROWS[0]);

static WebShell* g_attached = nullptr;   // the exported functions carry no state of their own

void web_shell_attach(WebShell* shell)
{
    g_attached = shell;
}

WebShell* web_shell_attached()
{
    return g_attached;
}

static void add_image_row(std::vector<SettingsLayoutRow>* rows, const char* section, const char* key)
{
    SettingsLayoutRow row;
    row.page = QUICK_IMAGE;
    row.section = section;
    row.key = key;
    rows->push_back(row);
}

static void add_image_rows(std::vector<SettingsLayoutRow>* rows)
{
    static const char* const FIRST[] = {PICCOLO_IMAGE_COLOR, PICCOLO_VIDEO_GEOMETRY, PICCOLO_IMAGE_BRIGHTNESS,
                                        PICCOLO_IMAGE_CONTRAST, PICCOLO_IMAGE_SATURATION, PICCOLO_IMAGE_HUE};
    constexpr size_t FIRST_COUNT = sizeof(FIRST) / sizeof(FIRST[0]);
    for (size_t i = 0; i < FIRST_COUNT; i++)
    {
        add_image_row(rows, "", FIRST[i]);
    }
    add_image_row(rows, "profile", PICCOLO_IMAGE_COLOR_PROFILE);
    add_image_row(rows, "profile", PICCOLO_IMAGE_PROFILE_STRENGTH);
    for (uint32_t i = 0; i < PICCOLO_PASS0_CONTROL_COUNT; i++)
    {
        bool first = false;
        for (size_t j = 0; j < FIRST_COUNT; j++)
        {
            first = first || std::strcmp(FIRST[j], PICCOLO_PASS0_CONTROLS[i].key) == 0;
        }
        if (!first)
        {
            add_image_row(rows, "controls", PICCOLO_PASS0_CONTROLS[i].key);
        }
    }
    add_image_row(rows, "crop", PICCOLO_VIDEO_CROP_TOP);
    add_image_row(rows, "crop", PICCOLO_VIDEO_CROP_BOTTOM);
    add_image_row(rows, "crop", PICCOLO_VIDEO_CROP_LEFT);
    add_image_row(rows, "crop", PICCOLO_VIDEO_CROP_RIGHT);
}

void web_shell_init(WebShell* shell, const SettingsLayoutSystem* system)
{
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        shell->buffers[i].resize(DOCUMENT_SIZES[i] * 2);
        web_document_init(&shell->documents[i], shell->buffers[i].data(), shell->buffers[i].data() + DOCUMENT_SIZES[i],
                          DOCUMENT_SIZES[i]);
    }
    // PICTURE SETTINGS (the crop) opens from QUICK MENU > PICTURE only, with
    // the game on screen (Andrés, 2026-12-17): not in SETTINGS.
    std::vector<SettingsLayoutRow> all;
    settings_layout(system, &all);
    shell->rows.clear();
    for (size_t i = 0; i < all.size(); i++)
    {
        // (STATISTICS' POSITION neither: the page's card is dragged.)
        if (std::strcmp(all[i].section, "crop") != 0 && std::strcmp(all[i].key, PICCOLO_STATISTICS_POSITION) != 0)
        {
            shell->rows.push_back(all[i]);
        }
    }
    shell->picture.clear();
    for (size_t i = 0; i < PICTURE_ROW_COUNT; i++)
    {
        SettingsLayoutRow row;
        row.page = QUICK_PICTURE;
        row.section = PICTURE_ROWS[i].section;
        row.key = PICTURE_ROWS[i].key;
        shell->picture.push_back(row);
    }
    add_image_rows(&shell->picture);
}

// --- The lists the program fills --------------------------------------------

struct RowOption
{
    std::string value;
    std::string label;
};

// The choices of a row whose list isn't the setting's own: UI SIZE by the
// scale each gives now, the audio devices connected now, the shader presets
// found. False: not one.
static bool row_options(const WebShellView* view, const SettingDescriptor* descriptor, std::vector<RowOption>* options)
{
    options->clear();
    if (std::strcmp(descriptor->key, PICCOLO_INTERFACE_SIZE) == 0 && view->ui_size != nullptr)
    {
        for (uint32_t i = 0; i < descriptor->value_count && i < UI_SIZE_STEPS; i++)
        {
            if (ui_size_listed(view->ui_size, i))
            {
                options->push_back(RowOption{descriptor->values[i].key, view->ui_size->text[i]});
            }
        }
        return true;
    }
    if (std::strcmp(descriptor->key, PICCOLO_AUDIO_DEVICE) == 0)
    {
        options->push_back(RowOption{"", piccolo_text(view->strings, Str::audio_device_default)});
        for (size_t i = 0; view->audio_devices != nullptr && i < view->audio_devices->size(); i++)
        {
            options->push_back(RowOption{(*view->audio_devices)[i], (*view->audio_devices)[i]});
        }
        return true;
    }
    if (std::strcmp(descriptor->key, PICCOLO_VIDEO_SHADER_PRESET) == 0 && view->quick != nullptr)
    {
        options->push_back(RowOption{"", piccolo_text(view->strings, Str::shader_preset_none)});
        for (size_t i = 0; i < view->quick->menu->presets.size(); i++)
        {
            const QuickMenuPreset* preset = &view->quick->menu->presets[i];
            options->push_back(RowOption{preset->path, preset->label});
        }
        return true;
    }
    return false;
}

static bool offers(const std::vector<RowOption>* options, const char* value)
{
    for (size_t i = 0; i < options->size(); i++)
    {
        if ((*options)[i].value == value)
        {
            return true;
        }
    }
    return false;
}

static void write_options(WebDocument* document, const std::vector<RowOption>* options)
{
    web_document_open(document, "options", '[');
    for (size_t i = 0; i < options->size(); i++)
    {
        web_document_open(document, nullptr, '{');
        web_document_string(document, "value", (*options)[i].value.c_str());
        web_document_string(document, "label", (*options)[i].label.c_str());
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
}

// The layer a page's rows are at: the app's SCOPE, or GLOBAL on a page where
// nothing can be overridden, whatever the SCOPE (the window's rule too).
static SettingLayer page_layer(const WebShell* shell, const Settings* settings, const char* page, SettingLayer scope)
{
    if (std::strcmp(page, QUICK_PICTURE) == 0 || std::strcmp(page, QUICK_IMAGE) == 0)
    {
        return scope;
    }
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        const SettingDescriptor* descriptor = settings_find(settings, shell->rows[i].key);
        if (std::strcmp(shell->rows[i].page, page) == 0 && descriptor != nullptr && descriptor->overridable)
        {
            return scope;
        }
    }
    return SettingLayer::global;
}

// --- The schema -------------------------------------------------------------

static const char* type_name(SettingType type)
{
    switch (type)
    {
    case SettingType::boolean:     return "bool";
    case SettingType::enumeration: return "enum";
    case SettingType::integer:     return "int";
    case SettingType::real:        return "real";
    case SettingType::color:       return "color";
    case SettingType::path:
    case SettingType::text:        return "text";
    }
    return "text";
}

static void write_schema_row(WebDocument* document, const WebShellView* view, const SettingRowState* row)
{
    const Localization* strings = view->strings;
    const SettingDescriptor* descriptor = row->descriptor;
    std::vector<RowOption> options;
    bool listed = row_options(view, descriptor, &options);
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", row->key);
    web_document_string(document, "type", listed ? "enum" : type_name(descriptor->type));
    web_document_string(document, "label", row->label);
    web_document_string(document, "help", row->help);
    web_document_bool(document, "overridable", descriptor->overridable);
    if (listed)
    {
        write_options(document, &options);
        web_document_close(document, '}');
        return;
    }
    switch (descriptor->type)
    {
    case SettingType::integer:
        web_document_int(document, "min", descriptor->min);
        web_document_int(document, "max", descriptor->max);
        web_document_int(document, "step", descriptor->step);
        break;
    case SettingType::real:
        web_document_number(document, "min", descriptor->min_real);
        web_document_number(document, "max", descriptor->max_real);
        web_document_number(document, "step", descriptor->step_real);
        break;
    case SettingType::enumeration:
        web_document_open(document, "options", '[');
        for (uint32_t i = 0; i < descriptor->value_count; i++)
        {
            const SettingEnumValue* option = &descriptor->values[i];
            web_document_open(document, nullptr, '{');
            web_document_string(document, "value", option->key);
            web_document_string(document, "label",
                                option->label == SETTING_NO_TEXT ? option->key : piccolo_text_id(strings, option->label));
            web_document_close(document, '}');
        }
        web_document_close(document, ']');
        break;
    case SettingType::path:
    case SettingType::text:
        web_document_int(document, "max_length", descriptor->max);
        break;
    case SettingType::boolean:
    case SettingType::color:
        break;
    }
    web_document_close(document, '}');
}

static void write_info_row(WebDocument* document, const char* key, const char* label, const char* help)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", key);
    web_document_string(document, "type", "info");
    web_document_string(document, "label", label);
    web_document_string(document, "help", help);
    web_document_close(document, '}');
}

static void write_theme_row(WebDocument* document, const WebShellView* view, const char* key, Str label, Str help,
                            const std::vector<UiThemeChoice>* themes, bool custom)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", key);
    web_document_string(document, "type", "enum");
    web_document_string(document, "label", piccolo_text(view->strings, label));
    web_document_string(document, "help", piccolo_text(view->strings, help));
    web_document_bool(document, "overridable", false);
    std::vector<RowOption> options;
    for (size_t i = 0; i < themes->size(); i++)
    {
        options.push_back(RowOption{(*themes)[i].id, (*themes)[i].shown});
    }
    if (custom)
    {
        options.push_back(RowOption{THEME_CUSTOM, piccolo_text(view->strings, Str::preset_custom)});
    }
    write_options(document, &options);
    web_document_close(document, '}');
}

// SAVE THEME... asks for the name, starting on the custom theme in use: the
// same name replaces that theme, as the window's list does.
static void write_save_theme(WebDocument* document, const WebShellView* view, const UiThemeLists* lists)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", ACTION_SAVE_THEME);
    web_document_string(document, "type", "action");
    web_document_string(document, "label", piccolo_text(view->strings, Str::ui_theme_save));
    web_document_string(document, "help", piccolo_text(view->strings, Str::ui_theme_save_help));
    web_document_open(document, "ask", '{');
    web_document_string(document, "label", piccolo_text(view->strings, Str::ui_theme_save_name));
    const char* name = "";
    for (size_t i = 0; view->theme->custom && i < lists->custom.size(); i++)
    {
        name = lists->custom[i].name == view->theme->name ? lists->custom[i].name.c_str() : name;
    }
    web_document_string(document, "value", name);
    web_document_int(document, "max_length", THEME_NAME_MAX);
    web_document_open(document, "taken", '[');
    for (size_t i = 0; i < lists->custom.size(); i++)
    {
        web_document_string(document, nullptr, lists->custom[i].name.c_str());
    }
    web_document_close(document, ']');
    web_document_string(document, "taken_text", piccolo_text(view->strings, Str::ui_theme_save_replaces));
    web_document_close(document, '}');
    web_document_close(document, '}');
}

static bool has_themes(const WebShellView* view, const char* key)
{
    return std::strcmp(key, PICCOLO_HELP_TEXT_SIZE) == 0 && view->theme != nullptr;
}

// What the window draws after a row that isn't a setting: INTERFACE's themes,
// after HELP TEXT SIZE.
static void write_schema_after(WebDocument* document, const WebShellView* view, const char* key)
{
    if (!has_themes(view, key))
    {
        return;
    }
    UiThemeLists lists;
    ui_themes_list(view->settings, view->strings, view->themes, view->theme, &lists);
    write_theme_row(document, view, ROW_THEME, Str::ui_theme, Str::ui_theme_help, &lists.shipped, true);
    write_theme_row(document, view, ROW_CUSTOM_THEME, Str::ui_custom_theme, Str::ui_custom_theme_help, &lists.custom, false);
    write_save_theme(document, view, &lists);
}

// A section's end, as in the window: MEASURE AGAIN closes GENERAL's SAVE
// STATES, DEVICE ID and STATUS NETWORK's INTERNET.
static void end_section(WebDocument* document, const WebShellView* view, const char* section)
{
    if (std::strcmp(section, "rewind") == 0 && view->rewind_can_measure)
    {
        web_document_open(document, nullptr, '{');
        web_document_string(document, "key", ACTION_MEASURE_AGAIN);
        web_document_string(document, "type", "action");
        web_document_string(document, "label", piccolo_text(view->strings, Str::rewind_measure_again));
        web_document_string(document, "help", piccolo_text(view->strings, Str::rewind_measure_again_help));
        web_document_close(document, '}');
    }
    if (std::strcmp(section, "internet") == 0)
    {
        write_info_row(document, INFO_DEVICE_ID, piccolo_text(view->strings, Str::net_this_device),
                       piccolo_text(view->strings, Str::net_this_device_help));
        write_info_row(document, INFO_BEACON_STATUS, piccolo_text(view->strings, Str::net_beacon_status),
                       piccolo_text(view->strings, Str::net_beacon_status_help));
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void end_page(WebDocument* document)
{
    web_document_close(document, ']');
    web_document_close(document, '}');
}

// Is the QUICK MENU's PICTURE there, and this row of it?
static bool picture_shown(const WebShellView* view, const char* key)
{
    if (view->quick == nullptr || !view->quick->running)
    {
        return false;
    }
    return std::strcmp(key, PICCOLO_SCREEN_GAP) != 0 || view->quick->state->views_apart;
}

// SCREEN LAYOUT says the one in use, and opens SCREEN MANAGER.
static void write_screen_layout(WebDocument* document, const WebShellView* view)
{
    SettingRowState layout = {};
    if (!settings_view_row(view->settings, view->strings, view->scope->layer, PICCOLO_SCREEN_LAYOUT, &layout))
    {
        return;
    }
    const SettingEnumValue* value = &layout.descriptor->values[layout.enum_index];
    char text[96];
    std::snprintf(text, sizeof(text), "%s: %s", layout.label,
                  value->label == SETTING_NO_TEXT ? value->key : piccolo_text_id(view->strings, value->label));
    web_quick_button(document, view->quick, "picture:screen_layout", text, layout.help);
}

// The name and help the menu gives a row of PICTURE, where it has its own.
static void picture_names(const WebShellView* view, const SettingsLayoutRow* row, SettingRowState* state)
{
    for (size_t i = 0; std::strcmp(row->page, QUICK_PICTURE) == 0 && i < PICTURE_ROW_COUNT; i++)
    {
        const PictureRow* named = &PICTURE_ROWS[i];
        if (std::strcmp(named->key, row->key) == 0 && named->label != Str::count)
        {
            state->label = piccolo_text(view->strings, named->label);
            state->help = piccolo_text(view->strings, named->help);
        }
    }
}

static void write_picture_section(const WebShell* shell, WebDocument* document, const WebShellView* view, const char* page,
                                  const char* section, const char* label)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "id", section);
    web_document_string(document, "label", label);
    web_document_open(document, "rows", '[');
    bool tab = std::strcmp(page, QUICK_PICTURE) == 0;   // its buttons
    if (tab && section[0] == '\0')
    {
        write_screen_layout(document, view);
    }
    for (size_t i = 0; i < shell->picture.size(); i++)
    {
        const SettingsLayoutRow* row = &shell->picture[i];
        SettingRowState state = {};
        if (std::strcmp(row->page, page) != 0 || std::strcmp(row->section, section) != 0 || !picture_shown(view, row->key) ||
            !settings_view_row(view->settings, view->strings, view->scope->layer, row->key, &state))
        {
            continue;
        }
        picture_names(view, row, &state);
        write_schema_row(document, view, &state);
    }
    if (tab && std::strcmp(section, "settings") == 0)
    {
        web_quick_button(document, view->quick, "picture:advanced", nullptr, nullptr);
    }
    if (tab && std::strcmp(section, "shaders") == 0)
    {
        web_quick_button(document, view->quick, "picture:params", nullptr,
                         view->quick->state->params == nullptr ? piccolo_text(view->strings, Str::quick_menu_params_none) : nullptr);
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void open_quick_page(WebDocument* document, const char* id, const char* label, const char* reset)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "id", id);
    web_document_string(document, "label", label);
    web_document_bool(document, "form", true);
    web_document_string(document, "reset", reset);
}

// Not a tab: PICTURE's ADVANCED opens it (`opens`), and it goes back there (`parent`).
static void write_image_page(const WebShell* shell, WebDocument* document, const WebShellView* view)
{
    const Localization* strings = view->strings;
    open_quick_page(document, "image", piccolo_text(strings, Str::image_title), QUICK_IMAGE);
    web_document_string(document, "parent", "picture");
    web_document_string(document, "opens", "picture:advanced");
    web_document_open(document, "sections", '[');
    write_picture_section(shell, document, view, QUICK_IMAGE, "", "");
    write_picture_section(shell, document, view, QUICK_IMAGE, "profile", piccolo_text(strings, Str::image_section_profile));
    write_picture_section(shell, document, view, QUICK_IMAGE, "controls", piccolo_text(strings, Str::image_section_controls));
    write_picture_section(shell, document, view, QUICK_IMAGE, "crop", piccolo_text(strings, Str::image_section_crop));
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void write_quick(const WebShell* shell, WebDocument* document, const WebShellView* view)
{
    web_document_open(document, "quick", '[');
    for (uint32_t i = 0; view->quick->running && i < web_quick_tabs(); i++)
    {
        if (web_quick_tab_page(i) != QuickMenuPage::picture)
        {
            web_quick_tab(document, view->quick, i);
            continue;
        }
        open_quick_page(document, "picture", piccolo_text(view->strings, Str::quick_menu_tab_picture), QUICK_PICTURE);
        web_document_open(document, "sections", '[');
        write_picture_section(shell, document, view, QUICK_PICTURE, "", "");
        write_picture_section(shell, document, view, QUICK_PICTURE, "settings",
                              piccolo_text(view->strings, Str::quick_menu_picture_settings));
        write_picture_section(shell, document, view, QUICK_PICTURE, "shaders",
                              piccolo_text(view->strings, Str::quick_menu_shaders));
        web_document_close(document, ']');
        web_document_close(document, '}');
        write_image_page(shell, document, view);
    }
    web_document_close(document, ']');
}

// The pages that aren't settings, as they are now.
static void make_pages(const WebShellView* view, std::vector<WebPage>* pages)
{
    if (view->system != nullptr)
    {
        web_system_pages(view->system, pages);
    }
    if (view->network != nullptr)
    {
        web_network_pages(view->network, pages);
    }
    if (view->input != nullptr)
    {
        web_input_pages(view->input, pages);
    }
}

static void write_schema(const WebShell* shell, WebDocument* document, const WebShellView* view)
{
    web_document_open(document, "pages", '[');
    const SettingsLayoutRow* before = nullptr;
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        const SettingsLayoutRow* row = &shell->rows[i];
        SettingRowState state = {};
        if (!settings_layout_shown(view->settings, row->key) ||
            !settings_view_row(view->settings, view->strings, view->scope->layer, row->key, &state))
        {
            continue;
        }
        bool new_page = before == nullptr || std::strcmp(before->page, row->page) != 0;
        bool new_section = new_page || std::strcmp(before->section, row->section) != 0;
        if (new_section && before != nullptr)
        {
            end_section(document, view, before->section);
        }
        if (new_page)
        {
            if (before != nullptr)
            {
                end_page(document);
            }
            web_document_open(document, nullptr, '{');
            web_document_string(document, "id", row->page);
            web_document_string(document, "label", piccolo_text_id(view->strings, row->page_title));
            if (row->group_title != SETTING_NO_TEXT)
            {
                web_document_string(document, "group", piccolo_text_id(view->strings, row->group_title));
            }
            web_document_open(document, "sections", '[');
        }
        if (new_section)
        {
            web_document_open(document, nullptr, '{');
            web_document_string(document, "id", row->section);
            web_document_string(document, "label", row->section_title == SETTING_NO_TEXT
                                                       ? "" : piccolo_text_id(view->strings, row->section_title));
            web_document_open(document, "rows", '[');
        }
        write_schema_row(document, view, &state);
        write_schema_after(document, view, row->key);
        before = row;
    }
    if (before != nullptr)
    {
        end_section(document, view, before->section);
        end_page(document);
    }
    std::vector<WebPage> pages;
    make_pages(view, &pages);
    for (size_t i = 0; i < pages.size(); i++)
    {
        web_page_write_schema(document, &pages[i]);
    }
    web_document_close(document, ']');
    if (view->quick != nullptr)
    {
        write_quick(shell, document, view);
    }
}

// --- The values -------------------------------------------------------------

static Str scope_label(SettingLayer layer)
{
    switch (layer)
    {
    case SettingLayer::core:     return Str::scope_core;
    case SettingLayer::folder:   return Str::scope_folder;
    case SettingLayer::game:     return Str::scope_game;
    case SettingLayer::defaults:
    case SettingLayer::global:   return Str::scope_global;
    }
    return Str::scope_global;
}

static const char* row_note(const WebShellView* view, const char* key)
{
    if (std::strcmp(key, PICCOLO_REWIND) == 0)
    {
        return view->rewind_note;
    }
    if (std::strcmp(key, PICCOLO_REWIND_MEMORY) == 0)
    {
        return view->rewind_memory;
    }
    if (std::strcmp(key, PICCOLO_LATENCY_RUN_AHEAD) == 0)
    {
        return view->run_ahead_note;
    }
    if (std::strcmp(key, PICCOLO_AUDIO_LATENCY) == 0)
    {
        return view->audio_latency_note;
    }
    if (std::strcmp(key, PICCOLO_VIDEO_SHADER_PRESET) == 0)
    {
        return view->shader_note;
    }
    return "";
}

static void write_value(WebDocument* document, const WebShellView* view, SettingLayer layer, const SettingRowState* row)
{
    const char* value = row->value;
    if (std::strcmp(row->key, PICCOLO_INTERFACE_SIZE) == 0 && view->ui_size != nullptr)
    {
        value = row->descriptor->values[view->ui_size->as[row->enum_index]].key;   // a repeated size, as listed
    }
    web_document_open(document, row->key, '{');
    web_document_string(document, "value", value);
    std::vector<RowOption> options;
    if (row->descriptor->type == SettingType::text && row_options(view, row->descriptor, &options) &&
        !offers(&options, value))
    {
        // An audio device that isn't connected now.
        std::string text = std::string(value) + " (" + piccolo_text(view->strings, Str::audio_device_missing) + ")";
        web_document_string(document, "text", text.c_str());
    }
    if (row->descriptor->type == SettingType::path && row_options(view, row->descriptor, &options) &&
        !offers(&options, value))
    {
        web_document_string(document, "text", quick_menu_preset_label(value).c_str());   // one from another folder
    }
    // The unit, as the window's field shows it ("10 MIN").
    if (row->descriptor->type == SettingType::integer && row->descriptor->integer_format != nullptr)
    {
        char text[64];
        std::snprintf(text, sizeof(text), row->descriptor->integer_format, row->integer);
        web_document_string(document, "text", text);
    }
    const char* note = row_note(view, row->key);
    if (note[0] != '\0')
    {
        web_document_string(document, "note", note);
    }
    web_document_bool(document, "enabled", row->enabled && settings_layout_usable(view->settings, layer, row->key));
    web_document_open(document, "set_in", '[');
    for (int i = 0; i < 3; i++)
    {
        if (row->layer_set[i])
        {
            web_document_string(document, nullptr, SCOPE_IDS[i + 1]);   // layer_set has no GLOBAL
        }
    }
    web_document_close(document, ']');
    web_document_bool(document, "can_reset", row->can_reset);
    web_document_close(document, '}');
}

static void write_info(WebDocument* document, const char* key, const char* value)
{
    web_document_open(document, key, '{');
    web_document_string(document, "value", value);
    web_document_bool(document, "enabled", false);   // only read
    web_document_close(document, '}');
}

static void write_theme_value(WebDocument* document, const char* key, const char* value, const char* text, bool enabled)
{
    web_document_open(document, key, '{');
    web_document_string(document, "value", value);
    web_document_string(document, "text", text);
    web_document_bool(document, "enabled", enabled);
    web_document_close(document, '}');
}

static void write_values_after(WebDocument* document, const WebShellView* view, const char* key)
{
    if (!has_themes(view, key))
    {
        return;
    }
    UiThemeLists lists;
    ui_themes_list(view->settings, view->strings, view->themes, view->theme, &lists);
    write_theme_value(document, ROW_THEME,
                      lists.on_custom ? THEME_CUSTOM : lists.shipped[static_cast<size_t>(lists.shipped_current)].id.c_str(),
                      lists.theme_shown, true);
    // ("": none of them, the text says why.)
    bool matches = lists.on_custom && lists.custom_current >= 0;
    write_theme_value(document, ROW_CUSTOM_THEME,
                      matches ? lists.custom[static_cast<size_t>(lists.custom_current)].id.c_str() : "", lists.custom_shown,
                      lists.on_custom && !lists.custom.empty());
    web_document_open(document, ACTION_SAVE_THEME, '{');
    web_document_bool(document, "enabled", true);
    web_document_close(document, '}');
}

// Is `key` one of the first `count` rows?
static bool has_row(const std::vector<SettingsLayoutRow>* rows, size_t count, const char* key)
{
    for (size_t i = 0; i < count; i++)
    {
        if (std::strcmp((*rows)[i].key, key) == 0)
        {
            return true;
        }
    }
    return false;
}

static void write_values(const WebShell* shell, WebDocument* document, const WebShellView* view)
{
    const char* scope = SCOPE_IDS[0];
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        scope = SETTINGS_SCOPE_LAYERS[i] == view->scope->layer ? SCOPE_IDS[i] : scope;
    }
    web_document_string(document, "scope", scope);
    web_document_open(document, "scopes", '[');
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        if (settings_view_scope_exists_now(view->settings, SETTINGS_SCOPE_LAYERS[i]))
        {
            web_document_open(document, nullptr, '{');
            web_document_string(document, "id", SCOPE_IDS[i]);
            web_document_string(document, "label", piccolo_text(view->strings, scope_label(SETTINGS_SCOPE_LAYERS[i])));
            web_document_close(document, '}');
        }
    }
    web_document_close(document, ']');
    web_document_open(document, "values", '{');
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        SettingLayer layer = page_layer(shell, view->settings, shell->rows[i].page, view->scope->layer);
        SettingRowState row = {};
        if (settings_layout_shown(view->settings, shell->rows[i].key) &&
            settings_view_row(view->settings, view->strings, layer, shell->rows[i].key, &row))
        {
            write_value(document, view, layer, &row);
            write_values_after(document, view, shell->rows[i].key);
        }
    }
    for (size_t i = 0; i < shell->picture.size(); i++)
    {
        const char* key = shell->picture[i].key;
        SettingRowState row = {};
        // Some are SETTINGS' too, or on both pages: each once.
        if (picture_shown(view, key) && !has_row(&shell->rows, shell->rows.size(), key) && !has_row(&shell->picture, i, key) &&
            settings_view_row(view->settings, view->strings, view->scope->layer, key, &row))
        {
            write_value(document, view, view->scope->layer, &row);
        }
    }
    write_info(document, INFO_DEVICE_ID, view->device_id);
    write_info(document, INFO_BEACON_STATUS, view->beacon_status);
    std::vector<WebPage> pages;
    make_pages(view, &pages);
    for (size_t i = 0; i < pages.size(); i++)
    {
        web_page_write_values(document, &pages[i]);
    }
    if (view->quick != nullptr)
    {
        web_quick_values(document, view->quick);
    }
    web_document_close(document, '}');
}

// --- Writing ----------------------------------------------------------------

static void write_whole(const WebShell* shell, WebShellDocument which, WebDocument* document, const WebShellView* view,
                        int32_t revision)
{
    web_document_begin(document);
    web_document_int(document, "rev", revision);
    switch (which)
    {
    case WebShellDocument::schema:
        write_schema(shell, document, view);
        break;
    case WebShellDocument::values:
        write_values(shell, document, view);
        break;
    case WebShellDocument::live:
        if (view->quick != nullptr)
        {
            web_quick_live(document, view->quick);
        }
        web_document_int(document, "go", view->go);
        web_document_string(document, "go_page", view->go_page);
        if (view->question != nullptr && !view->question->id.empty())
        {
            web_question_write(document, view->question);
        }
        break;
    }
}

// Written with the revision the page has: the same text means nothing changed,
// and nothing is published. `force`: published anyway.
static void update_document(WebShell* shell, WebShellDocument which, const WebShellView* view, bool force)
{
    int32_t index = static_cast<int32_t>(which);
    WebDocument* document = &shell->documents[index];
    int32_t revision = shell->revisions[index];
    if (revision > 0 && !force)
    {
        write_whole(shell, which, document, view, revision);
        // (The published one also has the brace that closes it.)
        if (!document->overflow && std::strlen(document->published) == document->used + 1 &&
            std::memcmp(document->writing, document->published, document->used) == 0)
        {
            return;
        }
    }
    write_whole(shell, which, document, view, revision + 1);
    if (web_document_end(document))
    {
        shell->revisions[index] = revision + 1;
        shell->overflowed[index] = false;
    }
    else if (!shell->overflowed[index])
    {
        shell->overflowed[index] = true;
        host_log(LogLevel::error, "Web page: the %s doesn't fit in %zu bytes", DOCUMENT_NAMES[index], document->size);
    }
}

bool web_shell_busy(const WebShell* shell, uint64_t now_ms)
{
    bool asked = false;
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        asked = asked || shell->asked[i] || now_ms < shell->asked_until_ms[i];
    }
    return asked || shell->commands.count > 0;
}

void web_shell_write(WebShell* shell, const WebShellView* view, uint64_t now_ms)
{
    bool first = false;   // asked for after a while: at once
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        if (shell->asked[i])
        {
            first = first || now_ms >= shell->asked_until_ms[i];
            shell->asked[i] = false;
            shell->asked_until_ms[i] = now_ms + WEB_SHELL_ASKED_MS;
        }
    }
    if (!first && !shell->answer && shell->settings_revision == view->settings->revision && now_ms < shell->next_ms)
    {
        return;
    }
    for (int32_t i = 0; i < WEB_SHELL_DOCUMENTS; i++)
    {
        if (now_ms < shell->asked_until_ms[i])
        {
            WebShellDocument which = static_cast<WebShellDocument>(i);
            update_document(shell, which, view, which == WebShellDocument::values && shell->answer);
        }
    }
    shell->answer = false;
    shell->settings_revision = view->settings->revision;
    shell->next_ms = now_ms + WEB_SHELL_INTERVAL_MS;
}

// --- The page's side --------------------------------------------------------

int32_t web_shell_revision(WebShell* shell, int32_t document)
{
    if (document < 0 || document >= WEB_SHELL_DOCUMENTS)
    {
        return 0;
    }
    shell->asked[document] = true;
    return shell->revisions[document];
}

const char* web_shell_document(const WebShell* shell, int32_t document)
{
    if (document < 0 || document >= WEB_SHELL_DOCUMENTS || shell->documents[document].published == nullptr)
    {
        return "";
    }
    return shell->documents[document].published;
}

bool web_shell_command(WebShell* shell, int32_t command, int32_t a, int32_t b, const char* key, const char* text)
{
    bool replace = command == static_cast<int32_t>(WebShellCommand::set);   // a slider's: only the last counts
    return web_commands_push(&shell->commands, command, a, b, key, text, replace);
}

// --- The commands -----------------------------------------------------------

// The page's text -> the row's action. False: not a value of its type.
static bool action_from_text(const SettingDescriptor* descriptor, const char* text, SettingRowAction* action)
{
    switch (descriptor->type)
    {
    case SettingType::boolean:
        action->edit = SettingRowEdit::set_bool;
        action->boolean = std::strcmp(text, "true") == 0;
        return action->boolean || std::strcmp(text, "false") == 0;
    case SettingType::enumeration:
        action->edit = SettingRowEdit::set_enum;
        for (uint32_t i = 0; i < descriptor->value_count; i++)
        {
            if (std::strcmp(descriptor->values[i].key, text) == 0)
            {
                action->enum_index = i;
                return true;
            }
        }
        return false;
    case SettingType::integer:
    {
        char* end = nullptr;
        errno = 0;
        long long number = std::strtoll(text, &end, 10);
        action->edit = SettingRowEdit::set_integer;
        if (end == text || *end != '\0' || errno != 0 || number < INT32_MIN || number > INT32_MAX)
        {
            return false;
        }
        action->integer = static_cast<int32_t>(number);
        return true;
    }
    case SettingType::real:
        action->edit = SettingRowEdit::set_real;
        return settings_parse_real(text, &action->real);
    case SettingType::color:
        action->edit = SettingRowEdit::set_color;
        return settings_color_from_text(text, &action->color);
    case SettingType::text:
        action->edit = SettingRowEdit::set_text;
        std::snprintf(action->text, sizeof(action->text), "%s", text);
        return true;
    case SettingType::path:
        // A folder is chosen in piccolo; the shader preset has its list, and "" is none of them.
        action->edit = text[0] == '\0' ? SettingRowEdit::set_empty : SettingRowEdit::set_text;
        std::snprintf(action->text, sizeof(action->text), "%s", text);
        return std::strcmp(descriptor->key, PICCOLO_VIDEO_SHADER_PRESET) == 0;
    }
    return false;
}

// The row of `key` the page has now, or nullptr.
static const SettingsLayoutRow* row_in_schema(const WebShell* shell, const WebShellView* view, const char* key)
{
    for (size_t i = 0; i < shell->rows.size(); i++)
    {
        if (std::strcmp(shell->rows[i].key, key) == 0)
        {
            return settings_layout_shown(view->settings, key) ? &shell->rows[i] : nullptr;
        }
    }
    for (size_t i = 0; i < shell->picture.size(); i++)
    {
        if (std::strcmp(shell->picture[i].key, key) == 0 && picture_shown(view, key))
        {
            return &shell->picture[i];
        }
    }
    return nullptr;
}

// One row's edit, by the same rules as the window's row: a setting only GLOBAL
// has isn't changed in another scope.
static bool apply_row(Settings* settings, const Localization* strings, SettingLayer layer, const char* key,
                      const SettingRowAction* action)
{
    SettingRowState row = {};
    if (!settings_view_row(settings, strings, layer, key, &row) || !row.enabled ||
        !settings_view_apply(settings, layer, key, action))
    {
        return false;
    }
    if (piccolo_settings_touch_pad_look_key(key))
    {
        settings_set_bool(settings, SettingLayer::global, PICCOLO_TOUCH_PAD_LOOK_SET, true);
    }
    return true;
}

// THEME or CUSTOM THEME picked: its colors, kept as the window's pick.
static bool pick_theme(const WebShellView* view, Settings* settings, const char* key, const char* id)
{
    bool custom = std::strcmp(key, ROW_CUSTOM_THEME) == 0;
    if (!custom && std::strcmp(id, THEME_CUSTOM) == 0)
    {
        view->theme->custom = true;   // the colors stay; CUSTOM THEME picks one
        return false;
    }
    UiThemeLists lists;
    ui_themes_list(settings, view->strings, view->themes, view->theme, &lists);
    if (custom && !lists.on_custom)
    {
        return false;
    }
    const std::vector<UiThemeChoice>* themes = custom ? &lists.custom : &lists.shipped;
    for (size_t i = 0; i < themes->size(); i++)
    {
        if ((*themes)[i].id == id)
        {
            view->theme->name = (*themes)[i].name;
            view->theme->custom = custom;
            return ui_themes_apply(settings, (*themes)[i].palette, id);
        }
    }
    return false;
}

// SAVE THEME's name as the window's field leaves it: in capitals, without the
// spaces around it. "" when it is too long.
static std::string theme_name(const char* text)
{
    std::string name = text;
    size_t first = name.find_first_not_of(' ');
    size_t last = name.find_last_not_of(' ');
    if (first == std::string::npos || last - first + 1 > static_cast<size_t>(THEME_NAME_MAX))
    {
        return "";
    }
    name = name.substr(first, last - first + 1);
    for (size_t i = 0; i < name.size(); i++)
    {
        if (name[i] >= 'a' && name[i] <= 'z')
        {
            name[i] = static_cast<char>(name[i] - 'a' + 'A');
        }
    }
    return name;
}

// A row's `set`: the value checked against its own list, if the program fills it.
static bool set_row(const WebShellView* view, Settings* settings, SettingLayer layer, const SettingDescriptor* descriptor,
                    const char* text)
{
    SettingRowAction edit;
    std::vector<RowOption> options;
    if ((row_options(view, descriptor, &options) && !offers(&options, text)) ||
        !settings_layout_usable(settings, layer, descriptor->key) || !action_from_text(descriptor, text, &edit))
    {
        return false;
    }
    return apply_row(settings, view->strings, layer, descriptor->key, &edit);
}

// About a page that isn't of settings? Then it is done here.
static bool run_page_command(const WebCommandEntry* entry, const WebShellView* view, Settings* settings, WebShellAction* action)
{
    std::vector<WebPage> pages;
    make_pages(view, &pages);
    switch (static_cast<WebShellCommand>(entry->command))
    {
    case WebShellCommand::run:
        return (view->question != nullptr && web_question_run(view->question, entry->key, entry->a, entry->text, &action->answer)) ||
               (view->network != nullptr && web_network_run(view->network, &pages, entry->key, entry->text, &action->network)) ||
               (view->input != nullptr && web_input_run(view->input, &pages, entry->key, entry->a, entry->text, &action->input)) ||
               (view->system != nullptr && web_system_run(view->system, settings, entry->key, entry->a, entry->text, &action->system));
    case WebShellCommand::set:
        return (view->network != nullptr && web_network_set(view->network, &pages, entry->key, entry->text, &action->network)) ||
               (view->input != nullptr && web_input_set(view->input, &pages, entry->key, entry->text, &action->input)) ||
               (view->system != nullptr && web_system_set(view->system, &pages, settings, entry->key, entry->text, &action->system));
    case WebShellCommand::reset:
        return view->system != nullptr && web_system_reset(&pages, settings, entry->key, &action->system);
    case WebShellCommand::reset_page:
    case WebShellCommand::set_scope:
        break;
    }
    return false;
}

static void run_command(WebShell* shell, const WebCommandEntry* entry, const WebShellView* view, Settings* settings,
                        SettingsScope* scope, WebShellAction* action)
{
    if (entry->command == static_cast<int32_t>(WebShellCommand::run) && std::strcmp(entry->key, ACTION_PAGE) == 0)
    {
        shell->page[0] = '\0';
        if (std::strlen(entry->text) < sizeof(shell->page))   // (no page has a longer id)
        {
            std::memcpy(shell->page, entry->text, std::strlen(entry->text) + 1);
        }
        shell->next_ms = 0;   // its rows at once
        return;
    }
    if (run_page_command(entry, view, settings, action))
    {
        return;
    }
    if (entry->command == static_cast<int32_t>(WebShellCommand::run))
    {
        if (std::strcmp(entry->key, ACTION_MEASURE_AGAIN) == 0)
        {
            action->rewind_measure_again = view->rewind_can_measure;
        }
        else if (std::strcmp(entry->key, ACTION_SAVE_THEME) == 0 && view->theme != nullptr)
        {
            action->save_theme_name = theme_name(entry->text);
        }
        else if (view->quick != nullptr)
        {
            web_quick_run(view->quick, entry->key, entry->a, entry->text, &action->quick);
        }
        return;
    }
    if (entry->command == static_cast<int32_t>(WebShellCommand::set) && view->theme != nullptr &&
        (std::strcmp(entry->key, ROW_THEME) == 0 || std::strcmp(entry->key, ROW_CUSTOM_THEME) == 0))
    {
        action->changed = pick_theme(view, settings, entry->key, entry->text) || action->changed;
        return;
    }
    if (view->quick != nullptr && entry->command == static_cast<int32_t>(WebShellCommand::set) &&
        web_quick_set(view->quick, entry->key, entry->text, &action->quick))
    {
        return;
    }
    if (view->quick != nullptr && entry->command == static_cast<int32_t>(WebShellCommand::reset) &&
        web_quick_reset(view->quick, entry->key, entry->a, &action->quick))
    {
        return;
    }
    if (entry->a < 0 || entry->a >= static_cast<int32_t>(SETTINGS_SCOPES) ||
        !settings_view_scope_exists_now(settings, SETTINGS_SCOPE_LAYERS[entry->a]))
    {
        return;   // a scope that went away with its game
    }
    SettingLayer layer = SETTINGS_SCOPE_LAYERS[entry->a];
    SettingRowAction edit;
    edit.edit = SettingRowEdit::reset;
    switch (static_cast<WebShellCommand>(entry->command))
    {
    case WebShellCommand::set:
    {
        const SettingDescriptor* descriptor = settings_find(settings, entry->key);
        const SettingsLayoutRow* row = row_in_schema(shell, view, entry->key);
        if (descriptor != nullptr && row != nullptr)
        {
            layer = page_layer(shell, settings, row->page, layer);
            action->changed = set_row(view, settings, layer, descriptor, entry->text) || action->changed;
        }
        break;
    }
    case WebShellCommand::reset:
    {
        const SettingsLayoutRow* row = row_in_schema(shell, view, entry->key);
        if (row != nullptr)
        {
            layer = page_layer(shell, settings, row->page, layer);
            action->changed = apply_row(settings, view->strings, layer, entry->key, &edit) || action->changed;
        }
        break;
    }
    case WebShellCommand::reset_page:
        layer = page_layer(shell, settings, entry->key, layer);
        for (size_t i = 0; i < shell->rows.size(); i++)
        {
            if (std::strcmp(shell->rows[i].page, entry->key) == 0)
            {
                action->changed = apply_row(settings, view->strings, layer, shell->rows[i].key, &edit) || action->changed;
            }
        }
        // The greyed ones stay, as in the native menu. From the last: each before the switch it works under.
        for (size_t i = shell->picture.size(); i > 0; i--)
        {
            const SettingsLayoutRow* row = &shell->picture[i - 1];
            if (std::strcmp(row->page, entry->key) == 0 && picture_shown(view, row->key) &&
                settings_layout_usable(settings, layer, row->key))
            {
                action->changed = apply_row(settings, view->strings, layer, row->key, &edit) || action->changed;
            }
        }
        break;
    case WebShellCommand::set_scope:
        scope->layer = layer;
        break;
    case WebShellCommand::run:
        break;
    }
}

void web_shell_run(WebShell* shell, const WebShellView* view, Settings* settings, SettingsScope* scope,
                   WebShellAction* action)
{
    WebCommandEntry entry;
    while (web_commands_next(&shell->commands, &entry))
    {
        run_command(shell, &entry, view, settings, scope, action);
        shell->answer = true;
    }
}

#include "web_quick.h"

#include <cstdio>
#include <cstring>

#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "web_commands.h"

// One button of a tab. The ones the native menu wants held for a second ask
// first here: `confirms`.
struct QuickButton
{
    const char*    key;
    const char*    page;
    QuickMenuPress press;
    Str            label;
    Str            help;
    bool           confirms;
    bool           native;   // opens something drawn in the picture
};

static const QuickButton BUTTONS[] = {
    {"quick:resume", "game", QuickMenuPress::resume, Str::quick_menu_resume, Str::quick_menu_resume_help, false, false},
    {"quick:save", "game", QuickMenuPress::quick_save, Str::quick_menu_quick_save, Str::quick_menu_quick_save_help, false, false},
    {"quick:load", "game", QuickMenuPress::quick_load, Str::quick_menu_quick_load, Str::quick_menu_quick_load_help, false, false},
    {"quick:screenshot", "game", QuickMenuPress::screenshot, Str::quick_menu_screenshot, Str::quick_menu_screenshot_help, false, false},
    {"quick:reset", "game", QuickMenuPress::soft_reset, Str::quick_menu_reset, Str::quick_menu_reset_help, false, false},
    {"quick:reload", "game", QuickMenuPress::hard_reset, Str::quick_menu_hard_reset, Str::quick_menu_hard_reset_help, true, false},
    {"quick:close_game", "game", QuickMenuPress::close_game, Str::quick_menu_close_game, Str::quick_menu_close_game_help, true, false},
    {"quick:ports", "widgets", QuickMenuPress::port_manager, Str::ports_title, Str::quick_menu_port_manager_help, false, true},
    {"quick:screen_manager", "widgets", QuickMenuPress::screen_manager_widget, Str::screen_manager_title, Str::quick_menu_screen_manager_help, false, true},
    {"quick:dvr", "widgets", QuickMenuPress::dvr, Str::quick_menu_dvr, Str::quick_menu_dvr_help, false, true},
    {"state:save", "states", QuickMenuPress::save, Str::quick_menu_save, Str::quick_menu_save_help, false, false},
    {"state:load", "states", QuickMenuPress::load, Str::quick_menu_load, Str::quick_menu_load_help, false, false},
    {"state:undo_save", "states", QuickMenuPress::undo_save, Str::quick_menu_undo_save, Str::quick_menu_undo_save_help, false, false},
    {"state:undo_load", "states", QuickMenuPress::undo_load, Str::quick_menu_undo_load, Str::quick_menu_undo_load_help, false, false},
    {"picture:screen_layout", "picture", QuickMenuPress::screen_manager, Str::screen_manager_title, Str::quick_menu_screen_manager_help, false, true},
    // (The page has it as a page of its own, web_shell.cpp: it goes there.)
    {"picture:advanced", "picture", QuickMenuPress::image_settings, Str::quick_menu_advanced, Str::quick_menu_image_settings_help, false, false},
    {"picture:params", "picture", QuickMenuPress::shader_params, Str::quick_menu_params, Str::quick_menu_params_help, false, true},
};

constexpr size_t BUTTON_COUNT = sizeof(BUTTONS) / sizeof(BUTTONS[0]);

struct QuickTab
{
    const char*   id;
    QuickMenuPage page;
    Str           label;
};

static const QuickTab TABS[] = {
    {"game", QuickMenuPage::list, Str::quick_menu_tab_game},
    {"states", QuickMenuPage::states, Str::quick_menu_tab_states},
    {"remote", QuickMenuPage::remote, Str::quick_menu_remote},
    {"controls", QuickMenuPage::controls, Str::quick_menu_tab_controls},
    {"picture", QuickMenuPage::picture, Str::quick_menu_tab_picture},
    {"options", QuickMenuPage::options, Str::quick_menu_tab_core_options},
};
constexpr uint32_t TAB_COUNT = sizeof(TABS) / sizeof(TABS[0]);

uint32_t web_quick_tabs()
{
    return TAB_COUNT;
}

QuickMenuPage web_quick_tab_page(uint32_t index)
{
    return TABS[index].page;
}

static const QuickTab* tab_of(QuickMenuPage page)
{
    for (uint32_t i = 0; i < TAB_COUNT; i++)
    {
        if (TABS[i].page == page)
        {
            return &TABS[i];
        }
    }
    return nullptr;
}

bool web_quick_draws(QuickMenuPage page)
{
    return tab_of(page) != nullptr;
}

static bool uses_slot(QuickMenuPress press)
{
    return press == QuickMenuPress::save || press == QuickMenuPress::load || press == QuickMenuPress::undo_save;
}

// The widgets that refuse to open aren't listed, as in the native menu.
static bool button_shown(const WebQuickView* view, const QuickButton* button)
{
    if (button->press == QuickMenuPress::port_manager)
    {
        return view->state->ports;
    }
    if (button->press == QuickMenuPress::screen_manager_widget || button->press == QuickMenuPress::screen_manager)
    {
        return view->state->views;
    }
    return true;
}

// `slot`: the one a SAVE STATES button acts on.
static bool button_enabled(const WebQuickView* view, const QuickButton* button, uint32_t slot)
{
    switch (button->press)
    {
    case QuickMenuPress::quick_load:
        return view->menu->slots[QUICK_SLOT].used;
    case QuickMenuPress::load:
        return view->menu->slots[slot].used;
    case QuickMenuPress::undo_save:
        return view->menu->undo[slot];
    case QuickMenuPress::undo_load:
        return view->state->undo_load;
    case QuickMenuPress::shader_params:
        return view->state->params != nullptr;
    default:
        return true;
    }
}

static void write_button(WebDocument* document, const WebQuickView* view, const QuickButton* button, const char* label,
                         const char* help)
{
    const Localization* strings = view->state->strings;
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", button->key);
    web_document_string(document, "type", "action");
    web_document_string(document, "label", label != nullptr ? label : piccolo_text(strings, button->label));
    web_document_string(document, "help", help != nullptr ? help : piccolo_text(strings, button->help));
    if (button->confirms)
    {
        web_document_string(document, "confirm", piccolo_text(strings, button->press == QuickMenuPress::close_game
                                                                           ? Str::web_quick_close_question
                                                                           : Str::web_quick_reload_question));
    }
    if (button->native)
    {
        web_document_bool(document, "native", true);
    }
    web_document_close(document, '}');
}

void web_quick_button(WebDocument* document, const WebQuickView* view, const char* key, const char* label, const char* help)
{
    for (size_t i = 0; i < BUTTON_COUNT; i++)
    {
        if (std::strcmp(BUTTONS[i].key, key) == 0 && button_shown(view, &BUTTONS[i]))
        {
            write_button(document, view, &BUTTONS[i], label, help);
        }
    }
}

// A tab that is only buttons; GAME has its widgets under a line.
static void write_sections(WebDocument* document, const WebQuickView* view, const char* id)
{
    web_document_open(document, "sections", '[');
    bool widgets = std::strcmp(id, "game") == 0;
    for (uint32_t section = 0; section < (widgets ? 2u : 1u); section++)
    {
        const char* listed = section == 0 ? id : "widgets";
        web_document_open(document, nullptr, '{');
        web_document_string(document, "id", section == 0 ? "" : listed);
        web_document_string(document, "label",
                            section == 0 ? "" : piccolo_text(view->state->strings, Str::quick_menu_widgets));
        web_document_open(document, "rows", '[');
        for (size_t i = 0; i < BUTTON_COUNT; i++)
        {
            if (std::strcmp(BUTTONS[i].page, listed) == 0 && button_shown(view, &BUTTONS[i]))
            {
                write_button(document, view, &BUTTONS[i], nullptr, nullptr);
            }
        }
        web_document_close(document, ']');
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
}

// --- CORE SETTINGS ------------------------------------------------------------

static const char* const ROW_SAVE_TO = "options:save_to";
static const char* const ROW_SECTION = "options:section";
static const char* const OPTION = "option:";   // ... and the core's own key
static const char* const DEVICE = "controls:device:";   // ... and the port

constexpr uint32_t LAYERS = 3;
static const CoreOptionLayer OPTION_LAYERS[LAYERS] = {CoreOptionLayer::core, CoreOptionLayer::directory, CoreOptionLayer::game};
static const char* const LAYER_IDS[LAYERS] = {"core", "folder", "game"};   // as the settings' scopes

// The running core's options while their tab is up, or nullptr.
static const LibretroOptions* options_up(const WebQuickView* view)
{
    bool up = view->running && view->menu->open && view->menu->page == QuickMenuPage::options;
    const LibretroOptions* options = up && view->options_ui != nullptr && view->options != nullptr ? view->options->options : nullptr;
    return options != nullptr && options->count > 0 && view->options->store != nullptr ? options : nullptr;
}

static bool layer_there(const CoreOptionsUiState* state, uint32_t layer)
{
    return layer == 0 || (layer == 1 && state->has_folder) || (layer == 2 && state->has_game);
}

static bool option_listed(const WebQuickView* view, const LibretroOptions* options, const LibretroOption* option)
{
    return option->visible && core_options_ui_in_section(options, option, view->options_ui->section);
}

static void open_choice(WebDocument* document, const char* key, const char* label, const char* help)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "key", key);
    web_document_string(document, "type", "enum");
    web_document_string(document, "label", label);
    web_document_string(document, "help", help);
}

static void write_choice(WebDocument* document, const char* value, const char* label)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "value", value);
    web_document_string(document, "label", label);
    web_document_close(document, '}');
}

static void close_choice(WebDocument* document)
{
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void write_section_start(WebDocument* document, const char* id, const char* label)
{
    web_document_open(document, nullptr, '{');
    web_document_string(document, "id", id);
    web_document_string(document, "label", label);
    web_document_open(document, "rows", '[');
}

static void write_section_end(WebDocument* document)
{
    web_document_close(document, ']');
    web_document_close(document, '}');
}

static void write_options_tab(WebDocument* document, const WebQuickView* view)
{
    const Localization* strings = view->state->strings;
    const LibretroOptions* options = options_up(view);
    web_document_bool(document, "form", true);
    if (options == nullptr)
    {
        web_document_string(document, "note", piccolo_text(strings, Str::core_options_none));
        web_document_open(document, "sections", '[');
        web_document_close(document, ']');
        return;
    }
    core_options_ui_fix_layer(view->options_ui, view->options);
    bool general = core_options_ui_fix_section(view->options_ui, options);
    web_document_open(document, "sections", '[');
    write_section_start(document, "", "");
    open_choice(document, ROW_SAVE_TO, piccolo_text(strings, Str::core_options_save_to),
                piccolo_text(strings, Str::core_options_save_to_help));
    web_document_open(document, "options", '[');
    for (uint32_t i = 0; i < LAYERS; i++)
    {
        char name[64];
        if (layer_there(view->options, i))
        {
            write_choice(document, LAYER_IDS[i], core_options_ui_layer_name(view->options, OPTION_LAYERS[i], name, sizeof(name)));
        }
    }
    close_choice(document);
    const char* section = piccolo_text(strings, Str::core_options_general);
    if (options->category_count > 0)
    {
        open_choice(document, ROW_SECTION, piccolo_text(strings, Str::core_options_section),
                    piccolo_text(strings, Str::quick_menu_section_help));
        web_document_open(document, "options", '[');
        if (general)
        {
            write_choice(document, "", section);
        }
        for (uint32_t c = 0; c < options->category_count; c++)
        {
            const LibretroOptionCategory* category = &options->categories[c];
            write_choice(document, category->key, category->label);
            section = view->options_ui->section == category->key ? category->label : section;
        }
        close_choice(document);
    }
    write_section_end(document);
    write_section_start(document, "options", section);
    for (uint32_t i = 0; i < options->count; i++)
    {
        const LibretroOption* option = &options->options[i];
        if (!option_listed(view, options, option))
        {
            continue;
        }
        char key[WEB_COMMAND_KEY_SIZE];
        std::snprintf(key, sizeof(key), "%s%s", OPTION, option->key);
        open_choice(document, key, core_options_ui_option_label(option, !view->options_ui->section.empty()),
                    option->info != nullptr ? option->info : "");
        web_document_bool(document, "overridable", true);
        web_document_string(document, "layer", ROW_SAVE_TO);   // where it goes, in place of SCOPE
        web_document_open(document, "options", '[');
        for (uint32_t v = 0; v < option->value_count; v++)
        {
            write_choice(document, option->values[v], core_options_ui_value_label(option, v));
        }
        close_choice(document);
    }
    write_section_end(document);
    web_document_close(document, ']');
}

static void write_option_values(WebDocument* document, const WebQuickView* view)
{
    const LibretroOptions* options = options_up(view);
    if (options == nullptr)
    {
        return;
    }
    for (uint32_t i = 0; i < LAYERS; i++)
    {
        if (view->options_ui->layer == OPTION_LAYERS[i])
        {
            web_document_open(document, ROW_SAVE_TO, '{');
            web_document_string(document, "value", LAYER_IDS[i]);
            web_document_close(document, '}');
        }
    }
    web_document_open(document, ROW_SECTION, '{');
    web_document_string(document, "value", view->options_ui->section.c_str());
    web_document_close(document, '}');
    for (uint32_t i = 0; i < options->count; i++)
    {
        const LibretroOption* option = &options->options[i];
        if (!option_listed(view, options, option))
        {
            continue;
        }
        char key[WEB_COMMAND_KEY_SIZE];
        std::snprintf(key, sizeof(key), "%s%s", OPTION, option->key);
        web_document_open(document, key, '{');
        web_document_string(document, "value", option->values[core_options_ui_current(view->options_ui, view->options, option)]);
        web_document_open(document, "set_in", '[');
        for (uint32_t l = 0; l < LAYERS; l++)
        {
            if (core_options_store_get_layer(view->options->store, OPTION_LAYERS[l], option->key) != nullptr)
            {
                web_document_string(document, nullptr, LAYER_IDS[l]);
            }
        }
        web_document_close(document, ']');
        web_document_bool(document, "can_reset", core_options_ui_stored_here(view->options_ui, view->options, option));
        web_document_close(document, '}');
    }
}

static const LibretroOption* option_of(const WebQuickView* view, const char* key)
{
    const LibretroOptions* options = options_up(view);
    for (uint32_t i = 0; options != nullptr && i < options->count; i++)
    {
        const LibretroOption* option = &options->options[i];
        if (std::strcmp(option->key, key) == 0 && option_listed(view, options, option))
        {
            return option;
        }
    }
    return nullptr;
}

// --- CONTROLS -----------------------------------------------------------------

static uint32_t device_ports(const WebQuickView* view)
{
    uint32_t ports = view->running && view->host != nullptr && view->host->game_loaded ? view->ports : 0;
    return ports > 0 && ports > view->host->input_info.port_count ? view->host->input_info.port_count : ports;
}

static void write_controls_tab(WebDocument* document, const WebQuickView* view)
{
    const Localization* strings = view->state->strings;
    uint32_t ports = device_ports(view);
    web_document_bool(document, "form", true);
    if (ports == 0)
    {
        web_document_string(document, "note", piccolo_text(strings, Str::quick_menu_controls_none));
    }
    web_document_open(document, "sections", '[');
    write_section_start(document, "", "");
    for (uint32_t p = 0; p < ports; p++)
    {
        const LibretroPortControllers* types = &view->host->input_info.ports[p];
        char key[32];
        char label[QUICK_MENU_TEXT_MAX];
        std::snprintf(key, sizeof(key), "%s%u", DEVICE, p);
        std::snprintf(label, sizeof(label), "%s %u", piccolo_text(strings, Str::quick_menu_device), p + 1);
        open_choice(document, key, label,
                    piccolo_text(strings, types->count >= 2 ? Str::quick_menu_device_help : Str::quick_menu_device_only));
        web_document_open(document, "options", '[');
        for (uint32_t t = 0; t < types->count; t++)
        {
            char id[16];
            std::snprintf(id, sizeof(id), "%u", types->types[t].id);
            write_choice(document, id, types->types[t].description);
        }
        close_choice(document);
    }
    web_quick_button(document, view, "quick:ports", nullptr, nullptr);
    write_section_end(document);
    web_document_close(document, ']');
}

static void write_device_values(WebDocument* document, const WebQuickView* view)
{
    uint32_t ports = device_ports(view);
    for (uint32_t p = 0; p < ports; p++)
    {
        unsigned device = view->host->port_devices[p];
        const char* name = libretro_input_controller_name(&view->host->input_info, p, device);
        char key[32];
        char id[16];
        std::snprintf(key, sizeof(key), "%s%u", DEVICE, p);
        std::snprintf(id, sizeof(id), "%u", device);
        web_document_open(document, key, '{');
        web_document_string(document, "value", id);
        web_document_string(document, "text", name != nullptr ? name : "?");
        web_document_bool(document, "enabled", view->host->input_info.ports[p].count >= 2);
        web_document_close(document, '}');
    }
}

void web_quick_tab(WebDocument* document, const WebQuickView* view, uint32_t index)
{
    const QuickTab* tab = &TABS[index];
    web_document_open(document, nullptr, '{');
    web_document_string(document, "id", tab->id);
    web_document_string(document, "label", piccolo_text(view->state->strings, tab->label));
    if (tab->page == QuickMenuPage::remote)
    {
        web_quick_remote_schema(document, view->state->strings, &view->remote);
    }
    else if (tab->page == QuickMenuPage::options)
    {
        write_options_tab(document, view);
    }
    else if (tab->page == QuickMenuPage::controls)
    {
        write_controls_tab(document, view);
    }
    else
    {
        write_sections(document, view, tab->id);
    }
    web_document_close(document, '}');
}

void web_quick_values(WebDocument* document, const WebQuickView* view)
{
    write_option_values(document, view);
    write_device_values(document, view);
    web_quick_remote_values(document, view->state->strings, &view->remote);
    for (size_t i = 0; i < BUTTON_COUNT; i++)
    {
        const QuickButton* button = &BUTTONS[i];
        if (view->running && button_shown(view, button))
        {
            web_document_open(document, button->key, '{');
            web_document_bool(document, "enabled", button_enabled(view, button, view->menu->slot));
            web_document_close(document, '}');
        }
    }
}

// The HUD's bars: how much of its own rate the core reaches, 4 all of it.
static int32_t speed_bars(const WebQuickHud* hud)
{
    if (!hud->meter->has_numbers || hud->target_fps <= 0.0 || hud->meter->core_fps <= 0.0)
    {
        return 0;   // not counted yet, or paused
    }
    double share = hud->meter->core_fps / hud->target_fps;
    if (share >= 0.97)
    {
        return 4;
    }
    return share >= 0.9 ? 3 : (share >= 0.75 ? 2 : 1);
}

static int32_t tone_number(FpsMeterTone tone)
{
    switch (tone)
    {
    case FpsMeterTone::normal:
        return 0;
    case FpsMeterTone::warning:
        return 1;
    case FpsMeterTone::bad:
        return 2;
    }
    return 0;
}

// TIMING's graph: each column's height as a share (%) of three periods, the
// native card's, and its tone.
static void write_hud_graph(WebDocument* document, const FpsMeterCard* card)
{
    constexpr double PERIODS = 3.0;
    double period_ms = card->period_ms > 0.0 ? card->period_ms : 1000.0 / 60.0;
    char period[24] = {};
    if (card->period_ms > 0.0)
    {
        std::snprintf(period, sizeof(period), "%.1f MS", card->period_ms);
    }
    web_document_open(document, "graph", '{');
    web_document_int(document, "after", card->graph_after);
    web_document_string(document, "label", card->graph_label);
    web_document_string(document, "period", period);
    web_document_open(document, "columns", '[');
    for (uint32_t i = 0; i < card->columns; i++)
    {
        double share = static_cast<double>(card->column_ms[i]) / (PERIODS * period_ms);
        web_document_open(document, nullptr, '{');
        web_document_int(document, "height", static_cast<int32_t>(100.0 * (share < 1.0 ? share : 1.0) + 0.5));
        web_document_int(document, "tone", tone_number(fps_meter_frame_tone(card->column_ms[i], card->period_ms)));
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
    web_document_close(document, '}');
}

// The lines are the native card's; only the bars are the page's.
static void write_hud(WebDocument* document, const Localization* strings, const WebQuickHud* hud)
{
    static const char* const LEVELS[] = {"off", "fps", "detailed", "timing"};
    const FpsMeterCard* card = hud->card;
    web_document_open(document, "hud", '{');
    web_document_string(document, "level", card != nullptr && hud->statistics <= PICCOLO_STATISTICS_TIMING ? LEVELS[hud->statistics] : LEVELS[0]);
    web_document_string(document, "name", piccolo_text(strings, Str::setting_statistics));
    web_document_int(document, "bars", speed_bars(hud));
    if (card != nullptr)
    {
        web_document_string(document, "title", card->title);
        web_document_bool(document, "trouble", card->trouble);
        web_document_open(document, "lines", '[');
        for (uint32_t i = 0; i < card->line_count; i++)
        {
            web_document_open(document, nullptr, '{');
            web_document_string(document, "label", card->lines[i].label);
            web_document_string(document, "text", card->lines[i].text);
            web_document_int(document, "tone", tone_number(card->lines[i].tone));
            web_document_close(document, '}');
        }
        web_document_close(document, ']');
        if (card->columns > 0)
        {
            write_hud_graph(document, card);
        }
    }
    web_document_close(document, '}');
}

void web_quick_live(WebDocument* document, const WebQuickView* view)
{
    web_document_bool(document, "running", view->running);
    if (!view->running)
    {
        return;
    }
    const Localization* strings = view->state->strings;
    web_document_string(document, "game", view->state->game_name);
    web_document_string(document, "core", view->state->core_name);
    web_document_bool(document, "open", view->menu->open && view->menu->page_draws);
    web_document_bool(document, "on_top", view->on_top);
    if (view->hud.meter != nullptr)
    {
        write_hud(document, strings, &view->hud);
    }
    if (!view->menu->open)
    {
        return;   // the slots are read while it is open
    }
    web_document_string(document, "tab", tab_of(view->menu->page) != nullptr ? tab_of(view->menu->page)->id : TABS[0].id);
    web_document_int(document, "slot", view->menu->slot);
    web_document_string(document, "replace", piccolo_text(strings, Str::web_quick_replace_question));
    web_document_string(document, "empty", piccolo_text(strings, Str::quick_menu_empty));
    web_document_string(document, "latest", piccolo_text(strings, Str::quick_menu_latest));
    web_document_open(document, "slots", '[');
    for (uint32_t slot = QUICK_MENU_SLOT_FIRST; slot <= QUICK_MENU_SLOT_LAST; slot++)
    {
        const StateSlotInfo* info = &view->menu->slots[slot];
        web_document_open(document, nullptr, '{');
        web_document_int(document, "id", slot);
        web_document_string(document, "label", view->state->labels[slot]);
        web_document_bool(document, "used", info->used);
        if (info->unreadable)
        {
            web_document_string(document, "error", piccolo_text(strings, Str::quick_menu_unreadable_long));
        }
        web_document_bool(document, "latest", slot == view->state->latest);
        if (info->used && info->has_thumbnail)
        {
            char modified[24];   // (too big for a number of JavaScript's)
            std::snprintf(modified, sizeof(modified), "%lld", static_cast<long long>(info->modified));
            web_document_string(document, "picture", info->thumbnail_path);
            web_document_string(document, "modified", modified);
        }
        web_document_close(document, '}');
    }
    web_document_close(document, ']');
}

// Is the menu up in the page, with nothing over it? Else the press was for what was there.
static bool menu_there(const WebQuickView* view)
{
    return view->running && view->menu->open && view->menu->page_draws && view->on_top;
}

static bool set_device(const WebQuickView* view, const char* port_text, const char* text, WebQuickAction* action)
{
    uint32_t ports = device_ports(view);
    for (uint32_t p = 0; p < ports; p++)
    {
        const LibretroPortControllers* types = &view->host->input_info.ports[p];
        char port[16];
        std::snprintf(port, sizeof(port), "%u", p);
        for (uint32_t t = 0; std::strcmp(port, port_text) == 0 && t < types->count; t++)
        {
            char id[16];
            std::snprintf(id, sizeof(id), "%u", types->types[t].id);
            if (std::strcmp(id, text) == 0)
            {
                action->device_picked = true;
                action->port = p;
                action->device = types->types[t].id;
                return true;
            }
        }
    }
    return false;
}

static void pick_layer(const WebQuickView* view, const char* id)
{
    for (uint32_t i = 0; i < LAYERS; i++)
    {
        if (std::strcmp(LAYER_IDS[i], id) == 0 && layer_there(view->options, i))
        {
            view->options_ui->layer = OPTION_LAYERS[i];
        }
    }
}

static bool starts_with(const char* text, const char* start)
{
    return std::strncmp(text, start, std::strlen(start)) == 0;
}

bool web_quick_set(const WebQuickView* view, const char* key, const char* text, WebQuickAction* action)
{
    bool layer = std::strcmp(key, ROW_SAVE_TO) == 0;
    bool section = std::strcmp(key, ROW_SECTION) == 0;
    if (!layer && !section && !starts_with(key, OPTION) && !starts_with(key, DEVICE) && !starts_with(key, "remote:"))
    {
        return false;
    }
    if (!menu_there(view))
    {
        return true;
    }
    if (starts_with(key, "remote:"))
    {
        web_quick_remote_set(&view->remote, key, text, &action->guest);
    }
    else if (starts_with(key, DEVICE))
    {
        set_device(view, key + std::strlen(DEVICE), text, action);
    }
    else if (options_up(view) == nullptr)
    {
        return true;
    }
    else if (layer)
    {
        pick_layer(view, text);
    }
    else if (section)
    {
        view->options_ui->section = text;
        core_options_ui_fix_section(view->options_ui, options_up(view));   // (one it doesn't have: the first)
    }
    else
    {
        const LibretroOption* option = option_of(view, key + std::strlen(OPTION));
        for (uint32_t v = 0; option != nullptr && v < option->value_count; v++)
        {
            if (std::strcmp(option->values[v], text) == 0)
            {
                action->option = CoreOptionsUiAction{};
                action->option.set = true;
                action->option.key = option->key;
                action->option.value = option->values[v];
            }
        }
    }
    return true;
}

bool web_quick_reset(const WebQuickView* view, const char* key, int32_t layer, WebQuickAction* action)
{
    if (!starts_with(key, OPTION))
    {
        return false;
    }
    const LibretroOption* option = menu_there(view) ? option_of(view, key + std::strlen(OPTION)) : nullptr;
    if (option != nullptr && layer >= 1 && layer <= static_cast<int32_t>(LAYERS))
    {
        action->option = CoreOptionsUiAction{};
        action->option.clear = layer - 1;
        action->option.key = option->key;
    }
    return true;
}

bool web_quick_run(const WebQuickView* view, const char* key, int32_t argument, const char* name, WebQuickAction* action)
{
    if (std::strncmp(key, "quick:", 6) != 0 && std::strncmp(key, "state:", 6) != 0 && !starts_with(key, "picture:") &&
        !starts_with(key, "remote:"))
    {
        return false;
    }
    if (!view->running)
    {
        return true;   // the game went away meanwhile
    }
    if (std::strcmp(key, "quick:open") == 0)
    {
        action->open = true;
        return true;
    }
    if (!menu_there(view))
    {
        return true;   // closed or covered meanwhile
    }
    if (std::strcmp(key, "quick:closed") == 0)
    {
        action->close = true;
        return true;
    }
    if (std::strcmp(key, "quick:tab") == 0)
    {
        for (uint32_t i = 0; i < TAB_COUNT; i++)
        {
            if (std::strcmp(TABS[i].id, name) == 0)
            {
                action->tab = true;
                action->page = TABS[i].page;
                // (The link's title and picture, as the native tab asks for them.)
                action->press = action->page == QuickMenuPage::remote ? QuickMenuPress::invite : action->press;
            }
        }
        return true;
    }
    if (starts_with(key, "remote:"))
    {
        web_quick_remote_run(&view->remote, key, argument, name, &action->guest);
        return true;
    }
    bool slot_there = argument >= static_cast<int32_t>(QUICK_MENU_SLOT_FIRST) &&
                      argument <= static_cast<int32_t>(QUICK_MENU_SLOT_LAST);
    uint32_t slot = slot_there ? static_cast<uint32_t>(argument) : view->menu->slot;
    if (std::strcmp(key, "state:pick") == 0)
    {
        action->slot_picked = slot_there;
        action->slot = slot;
        return true;
    }
    for (size_t i = 0; i < BUTTON_COUNT; i++)
    {
        const QuickButton* button = &BUTTONS[i];
        if (std::strcmp(button->key, key) != 0 || !button_shown(view, button) || !button_enabled(view, button, slot))
        {
            continue;
        }
        if (uses_slot(button->press))
        {
            // Another state than the one shown there: nothing is loaded or replaced.
            if (!slot_there || std::strcmp(view->state->labels[slot], name) != 0)
            {
                return true;
            }
            action->slot_picked = true;
            action->slot = slot;
        }
        action->press = button->press;
    }
    return true;
}

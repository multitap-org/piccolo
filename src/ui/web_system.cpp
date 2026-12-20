#include "web_system.h"

#include <cstdio>
#include <cstring>

#include "piccolo_settings.h"
#include "piccolo_text.h"

static const char* const ADD_GAME_FOLDER = "folders:add_game";
static const char* const MANAGER_CORE = "manager:core";

static bool starts_with(const char* text, const char* start)
{
    return std::strncmp(text, start, std::strlen(start)) == 0;
}

// --- RECENT --------------------------------------------------------------------

static void recent_page(const WebSystemView* view, std::vector<WebPage>* pages)
{
    const Localization* strings = view->strings;
    WebPage* page = web_page_add(pages, "recent", piccolo_text(strings, Str::continue_recent));
    page->tab = true;
    if (view->recents == nullptr || view->recents->empty())
    {
        page->note = piccolo_text(strings, Str::menu_recent_empty);
        return;
    }
    WebPageSection* games = web_page_section(page, "games", "");
    for (size_t i = 0; i < view->recents->size(); i++)
    {
        char key[32];
        std::snprintf(key, sizeof(key), "recent:%zu", i);
        WebPageRow* row = web_page_row(games, WebRowType::action, key, (*view->recents)[i].c_str(), "");
        row->a = static_cast<int32_t>(i);
        row->argument = (*view->recents)[i];
        row->native = true;
    }
    web_page_row(web_page_section(page, "end", ""), WebRowType::action, "recents:clear",
                 piccolo_text(strings, Str::menu_clear_recents), "");
}

// --- FOLDERS -------------------------------------------------------------------

static void folder_row(const WebSystemView* view, WebPageSection* section, const char* key, const char* standard)
{
    const SettingDescriptor* descriptor = settings_find(view->settings, key);
    if (descriptor == nullptr)
    {
        return;
    }
    WebPageRow* row = web_page_row(section, WebRowType::folder, key, piccolo_text_id(view->strings, descriptor->label),
                                   piccolo_text_id(view->strings, descriptor->help));
    const char* folder = settings_get_text(view->settings, key);
    row->can_reset = folder[0] != '\0';
    row->value = folder[0] != '\0' ? folder : standard;
}

static void folders_page(const WebSystemView* view, std::vector<WebPage>* pages)
{
    const Localization* strings = view->strings;
    WebPage* page = web_page_add(pages, "folders", piccolo_text(strings, Str::section_folders));
    page->parent = "general";
    page->note = piccolo_text(strings, Str::folders_next_game);
    WebPageSection* folders = web_page_section(page, "folders", "");
    folder_row(view, folders, PICCOLO_PATH_SAVES, view->saves_folder);
    folder_row(view, folders, PICCOLO_PATH_STATES, view->states_folder);
    folder_row(view, folders, PICCOLO_PATH_SCREENSHOTS, view->screenshots_folder);

    WebPageSection* games = web_page_section(page, "game_folders", piccolo_text(strings, Str::section_game_folders));
    uint32_t count = 0;
    for (uint32_t slot = 0; slot < PICCOLO_GAME_FOLDER_MAX; slot++)
    {
        const char* folder = settings_get_text(view->settings, PICCOLO_PATH_GAMES[slot]);
        if (folder[0] == '\0')
        {
            continue;   // a gap: skipped, as in the window
        }
        count++;
        char label[96];
        std::snprintf(label, sizeof(label), piccolo_text(strings, Str::setting_path_games_numbered), static_cast<unsigned>(count));
        WebPageRow* row = web_page_row(games, WebRowType::folder, PICCOLO_PATH_GAMES[slot], label,
                                       piccolo_text(strings, Str::setting_path_games_help));
        row->value = folder;
        WebPageButton* remove = web_page_button(row, "folders:remove_game", "-", piccolo_text(strings, Str::game_folder_remove_help));
        remove->a = static_cast<int32_t>(slot);
        remove->text = folder;
    }
    if (count == 0)
    {
        games->note = piccolo_text(strings, Str::game_folders_none);
    }
    if (count < PICCOLO_GAME_FOLDER_MAX)
    {
        web_page_row(games, WebRowType::folder, ADD_GAME_FOLDER, piccolo_text(strings, Str::game_folder_add),
                     piccolo_text(strings, Str::game_folder_add_help))->adds = true;
    }
}

// Into that slot, or the first empty one. Not twice in the list.
static bool set_game_folder(Settings* settings, uint32_t wanted, const char* folder)
{
    for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        if (i != wanted && std::strcmp(settings_get_text(settings, PICCOLO_PATH_GAMES[i]), folder) == 0)
        {
            return false;
        }
    }
    return settings_set(settings, SettingLayer::global, PICCOLO_PATH_GAMES[wanted], folder);
}

static bool set_folder(Settings* settings, const char* key, const char* folder)
{
    if (folder[0] != '/')
    {
        return false;
    }
    for (uint32_t i = 0; i < PICCOLO_GAME_FOLDER_MAX; i++)
    {
        bool free = std::strcmp(key, ADD_GAME_FOLDER) == 0 && settings_get_text(settings, PICCOLO_PATH_GAMES[i])[0] == '\0';
        if (free || std::strcmp(key, PICCOLO_PATH_GAMES[i]) == 0)
        {
            return set_game_folder(settings, i, folder);
        }
    }
    return settings_set(settings, SettingLayer::global, key, folder);
}

// --- CORE SETTINGS MANAGER -------------------------------------------------------

static const CachedCoreOption* cached_option(const std::vector<CachedCoreOption>* cached, const std::string& key)
{
    for (size_t i = 0; i < cached->size(); i++)
    {
        if ((*cached)[i].key == key)
        {
            return &(*cached)[i];
        }
    }
    return nullptr;
}

static std::string section_title(const Localization* strings, const std::string& name, size_t core_length)
{
    if (name.size() == core_length)
    {
        return piccolo_text(strings, Str::core_options_section_core);
    }
    if (name.compare(core_length, 5, "/dir:") == 0)
    {
        return std::string(piccolo_text(strings, Str::core_options_section_folder)) + ": " + name.substr(core_length + 5);
    }
    size_t colon = name.find(':', core_length);
    return std::string(piccolo_text(strings, Str::core_options_section_game)) + ": " +
           (colon != std::string::npos ? name.substr(colon + 1) : name);
}

// What a stored value's RESET brings back: its section's name and its key
// (both too long for a command's key), a line each.
static std::string stored_name(const std::string& section, const std::string& key)
{
    return section + "\n" + key;
}

static void stored_row(const Localization* strings, const std::vector<CachedCoreOption>* cached, const std::string& name,
                       const SettingsFileEntry* entry, WebPageSection* section, size_t number)
{
    const CachedCoreOption* option = cached_option(cached, entry->key);
    std::string key = "stored:" + std::to_string(number) + ":" + std::to_string(section->rows.size());
    WebPageRow* row = web_page_row(section, WebRowType::info, key.c_str(),
                                   option != nullptr ? option->label.c_str() : entry->key.c_str(), entry->key.c_str());
    row->value = entry->value;
    for (size_t v = 0; option != nullptr && v < option->values.size(); v++)
    {
        if (option->values[v] == entry->value && !option->labels[v].empty())
        {
            row->value = option->labels[v];
        }
    }
    if (option == nullptr && !cached->empty())
    {
        row->value += std::string(" (") + piccolo_text(strings, Str::core_options_gone) + ")";
    }
    WebPageButton* reset = web_page_button(row, "manager:entry", piccolo_text(strings, Str::core_options_reset), "");
    reset->text = stored_name(name, entry->key);
}

static void manager_page(const WebSystemView* view, std::vector<WebPage>* pages)
{
    const Localization* strings = view->strings;
    const CoreOptionsUiState* state = view->options;
    if (state == nullptr || state->store == nullptr || state->cache == nullptr)
    {
        return;
    }
    WebPage* page = web_page_add(pages, "core_options", piccolo_text(strings, Str::core_options_manager_title));
    std::vector<std::string> cores;
    const char* core = core_options_manager_cores(view->options_ui, state, &cores);
    if (cores.empty())
    {
        page->note = piccolo_text(strings, Str::core_options_no_cores);
        return;
    }
    bool running = state->options != nullptr && std::strcmp(core, state->running_core) == 0;
    page->note = piccolo_text(strings, running ? Str::core_options_running_note : Str::core_options_not_running);
    WebPageSection* first = web_page_section(page, "core", "");
    WebPageRow* pick = web_page_row(first, WebRowType::choice, MANAGER_CORE, piccolo_text(strings, Str::core_options_core), "");
    pick->value = core;
    for (size_t i = 0; i < cores.size(); i++)
    {
        pick->options.push_back(WebPageOption{cores[i], cores[i]});
    }

    std::vector<std::string> sections;
    core_options_store_sections_of(state->store, core, &sections);
    if (sections.empty())
    {
        first->note = piccolo_text(strings, Str::core_options_stored_none);
        return;
    }
    std::vector<CachedCoreOption> cached;
    core_options_cache_get(state->cache, core, &cached);
    for (size_t s = 0; s < sections.size(); s++)
    {
        int32_t index = settings_file_find_section(&state->store->file, sections[s].c_str());
        if (index < 0)
        {
            continue;
        }
        const SettingsFileSection* stored = &state->store->file.sections[static_cast<size_t>(index)];
        std::string title = section_title(strings, sections[s], std::strlen(core));
        WebPageSection* section = web_page_section(page, sections[s].c_str(), title.c_str());
        for (size_t e = 0; e < stored->entries.size(); e++)
        {
            stored_row(strings, &cached, sections[s], &stored->entries[e], section, s);
        }
        std::string key = "stored_section:" + std::to_string(s);
        std::string label = std::string(piccolo_text(strings, Str::core_options_reset)) + " " + title;
        WebPageRow* reset = web_page_row(section, WebRowType::action, key.c_str(), label.c_str(), "");
        reset->argument = sections[s];
    }
    WebPageRow* all = web_page_row(web_page_section(page, "all", ""), WebRowType::action, "manager:all",
                                   piccolo_text(strings, Str::core_options_reset_all),
                                   piccolo_text(strings, Str::core_options_reset_all_help));
    all->argument = core;
    all->confirm = std::string(piccolo_text(strings, Str::core_options_reset_all_title)) + "\n" + core + "\n\n" +
                   piccolo_text(strings, Str::core_options_reset_all_text);
}

static bool run_manager(const WebSystemView* view, const char* key, const char* text, WebSystemAction* action)
{
    const CoreOptionsUiState* state = view->options;
    if (state == nullptr || state->store == nullptr || state->cache == nullptr)
    {
        return false;
    }
    std::vector<std::string> cores;
    const char* core = core_options_manager_cores(view->options_ui, state, &cores);
    if (std::strcmp(key, "manager:all") == 0)
    {
        if (cores.empty() || std::strcmp(core, text) != 0)
        {
            return true;   // another core is picked by now
        }
        action->manager.press = CoreOptionsManagerPress::delete_all;
        return true;
    }
    if (starts_with(key, "stored_section:"))
    {
        action->manager.press = CoreOptionsManagerPress::delete_section;
        action->manager.section = text;
        return true;
    }
    if (std::strcmp(key, "manager:entry") != 0)
    {
        return false;
    }
    const char* line = std::strchr(text, '\n');
    if (line != nullptr)
    {
        action->manager.press = CoreOptionsManagerPress::delete_entry;
        action->manager.section = std::string(text, static_cast<size_t>(line - text));
        action->manager.key = line + 1;
    }
    return true;
}

// --- ABOUT -----------------------------------------------------------------------

static void about_page(const WebSystemView* view, std::vector<WebPage>* pages)
{
    const Localization* strings = view->strings;
    WebPage* page = web_page_add(pages, "about", piccolo_text(strings, Str::about_title));
    page->note = piccolo_text(strings, Str::about_line);
    web_page_row(web_page_section(page, "about", ""), WebRowType::info, "about:version",
                 piccolo_text(strings, Str::about_version), "")->value = std::string("piccolo ") + view->version;
}

// --- All of them -------------------------------------------------------------------

void web_system_pages(const WebSystemView* view, std::vector<WebPage>* pages)
{
    recent_page(view, pages);
    folders_page(view, pages);
    manager_page(view, pages);
    about_page(view, pages);
}

bool web_system_set(const WebSystemView* view, const std::vector<WebPage>* pages, Settings* settings, const char* key,
                    const char* text, WebSystemAction* action)
{
    const WebPageRow* row = web_page_find_row(pages, key);
    if (row == nullptr)
    {
        return false;
    }
    if (std::strcmp(key, MANAGER_CORE) == 0)
    {
        if (web_page_offers(row, text))
        {
            view->options_ui->selected_core = text;
        }
        return true;
    }
    if (row->type != WebRowType::folder)
    {
        return false;
    }
    action->folders_changed = set_folder(settings, key, text) || action->folders_changed;
    return true;
}

bool web_system_reset(const std::vector<WebPage>* pages, Settings* settings, const char* key, WebSystemAction* action)
{
    const WebPageRow* row = web_page_find_row(pages, key);
    if (row == nullptr || row->type != WebRowType::folder)
    {
        return false;
    }
    action->folders_changed = (row->can_reset && settings_reset(settings, SettingLayer::global, key)) || action->folders_changed;
    return true;
}

bool web_system_run(const WebSystemView* view, Settings* settings, const char* key, int32_t argument, const char* text,
                    WebSystemAction* action)
{
    if (std::strcmp(key, "recents:clear") == 0)
    {
        action->clear_recents = true;
        return true;
    }
    if (starts_with(key, "recent:"))
    {
        // The game shown there, not another one that took its place.
        bool there = view->recents != nullptr && argument >= 0 && static_cast<size_t>(argument) < view->recents->size() &&
                     (*view->recents)[static_cast<size_t>(argument)] == text;
        action->recent = there ? argument : action->recent;
        return true;
    }
    if (std::strcmp(key, "folders:remove_game") == 0)
    {
        if (argument >= 0 && argument < static_cast<int32_t>(PICCOLO_GAME_FOLDER_MAX) &&
            std::strcmp(settings_get_text(settings, PICCOLO_PATH_GAMES[argument]), text) == 0)
        {
            action->folders_changed = piccolo_settings_remove_game_folder(settings, static_cast<uint32_t>(argument)) ||
                                      action->folders_changed;
        }
        return true;
    }
    return run_manager(view, key, text, action);
}

// What the core options UI shows of the running core's options, with no GUI
// (core_options_ui.h).

#include "core_options_ui.h"

#include <cstdio>
#include <cstring>

#include "core_session.h"
#include "piccolo_text.h"

void core_options_ui_state(CoreOptionsUiState* state, const Localization* strings, const CoreSession* session,
                           const CoreOptionsStore* store, const CoreOptionsCache* cache, const char* running_core,
                           const char* folder, const char* game)
{
    state->strings = strings;
    state->store = store;
    state->cache = cache;
    state->running_core = running_core;
    state->folder = folder;
    state->game = game;
    if (running_core[0] != '\0' && session != nullptr && session->host != nullptr)
    {
        state->options = &session->host->options;
    }
    if (store != nullptr)
    {
        state->has_folder = !core_options_store_section(store, CoreOptionLayer::directory)->empty();
        state->has_game = !core_options_store_section(store, CoreOptionLayer::game)->empty();
        state->folder_has_values = core_options_store_layer_has_values(store, CoreOptionLayer::directory);
        state->game_has_values = core_options_store_layer_has_values(store, CoreOptionLayer::game);
    }
}

const char* core_options_ui_layer_name(const CoreOptionsUiState* state, CoreOptionLayer layer, char* buffer, size_t size)
{
    const Localization* strings = state->strings;
    switch (layer)
    {
    case CoreOptionLayer::core:
        std::snprintf(buffer, size, "%s", piccolo_text(strings, Str::core_options_layer_core));
        break;
    case CoreOptionLayer::directory:
        std::snprintf(buffer, size, "%s", piccolo_text(strings, Str::core_options_layer_folder));
        break;
    case CoreOptionLayer::game:
        std::snprintf(buffer, size, "%s", piccolo_text(strings, Str::core_options_layer_game));
        break;
    }
    return buffer;
}

void core_options_ui_fix_layer(CoreOptionsUi* ui, const CoreOptionsUiState* state)
{
    bool has_folder = state->has_folder;
    bool has_game = state->has_game;
    if (ui->choose_layer)
    {
        // Always the core's, the base: a folder or game override only on purpose (Andrés, 2026-12-05).
        ui->choose_layer = false;
        ui->layer = CoreOptionLayer::core;
    }
    if ((ui->layer == CoreOptionLayer::game && !has_game) || (ui->layer == CoreOptionLayer::directory && !has_folder))
    {
        ui->layer = CoreOptionLayer::core;
    }
}

const char* core_options_ui_value_label(const LibretroOption* option, uint32_t index)
{
    const std::string* label = &option->value_labels[index];
    return label->empty() ? option->values[index].c_str() : label->c_str();
}

const char* core_options_ui_option_label(const LibretroOption* option, bool in_category)
{
    return in_category && !option->label_in_category.empty() ? option->label_in_category.c_str() : option->label.c_str();
}

uint32_t core_options_ui_current(const CoreOptionsUi* ui, const CoreOptionsUiState* state, const LibretroOption* option)
{
    const char* at_layer = core_options_store_get_at(state->store, ui->layer, option->key.c_str(), nullptr);
    uint32_t current = option->default_index;
    for (size_t v = 0; at_layer != nullptr && v < option->values.size(); v++)
    {
        if (option->values[v] == at_layer)
        {
            current = static_cast<uint32_t>(v);
        }
    }
    return current;
}

bool core_options_ui_stored_here(const CoreOptionsUi* ui, const CoreOptionsUiState* state, const LibretroOption* option)
{
    return core_options_store_get_layer(state->store, ui->layer, option->key.c_str()) != nullptr;
}

void core_options_ui_layers_set(const CoreOptionsUiState* state, const char* key, bool* set)
{
    set[0] = core_options_store_get_layer(state->store, CoreOptionLayer::core, key) != nullptr;
    set[1] = core_options_store_get_layer(state->store, CoreOptionLayer::directory, key) != nullptr;
    set[2] = core_options_store_get_layer(state->store, CoreOptionLayer::game, key) != nullptr;
}

bool core_options_ui_in_section(const LibretroOptions* options, const LibretroOption* option, const char* section)
{
    bool known_category = false;
    for (size_t c = 0; !option->category_key.empty() && c < options->categories.size(); c++)
    {
        known_category = known_category || options->categories[c].key == option->category_key;
    }
    if (!known_category)
    {
        return section[0] == '\0';   // no category (or one the core didn't declare): GENERAL
    }
    return section == option->category_key;
}

bool core_options_ui_fix_section(CoreOptionsUi* ui, const LibretroOptions* options)
{
    bool has_general = false;
    for (size_t i = 0; i < options->options.size(); i++)
    {
        has_general = has_general || (options->options[i].visible && core_options_ui_in_section(options, &options->options[i], ""));
    }
    // A section that no longer exists (another core): the first one.
    bool known = ui->section.empty() && has_general;
    for (size_t c = 0; !known && c < options->categories.size(); c++)
    {
        known = ui->section == options->categories[c].key;
    }
    if (!known)
    {
        ui->section = has_general || options->categories.empty() ? std::string() : options->categories[0].key;
    }
    return has_general;
}

// --- The manager's CORE ----------------------------------------------------

static void add_unique(std::vector<std::string>* list, const char* name)
{
    for (size_t i = 0; i < list->size(); i++)
    {
        if ((*list)[i] == name)
        {
            return;
        }
    }
    list->push_back(name);
}

// The running core first, then every core the cache or the store knows.
static void core_list(const CoreOptionsUiState* state, std::vector<std::string>* cores)
{
    cores->clear();
    if (state->running_core[0] != '\0')
    {
        cores->push_back(state->running_core);
    }
    std::vector<std::string> cached;
    core_options_cache_cores(state->cache, &cached);
    for (size_t i = 0; i < cached.size(); i++)
    {
        add_unique(cores, cached[i].c_str());
    }
    const std::vector<SettingsFileSection>* sections = &state->store->file.sections;
    for (size_t i = 0; i < sections->size(); i++)
    {
        const std::string* name = &(*sections)[i].name;
        if (name->empty() || (*sections)[i].entries.empty())
        {
            continue;
        }
        size_t slash = name->find('/');
        std::string core = slash == std::string::npos ? *name : name->substr(0, slash);
        add_unique(cores, core.c_str());
    }
}

const char* core_options_manager_cores(CoreOptionsUi* ui, const CoreOptionsUiState* state, std::vector<std::string>* cores)
{
    core_list(state, cores);
    bool known = false;
    for (size_t i = 0; i < cores->size(); i++)
    {
        known = known || (*cores)[i] == ui->selected_core;
    }
    if (!known)
    {
        ui->selected_core = cores->empty() ? "" : (*cores)[0];   // the running core, when there is one
    }
    return ui->selected_core.c_str();
}

const CachedCoreOption* core_options_ui_cached(const std::vector<CachedCoreOption>* cached, const char* key)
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

void core_options_ui_section_title(const Localization* strings, const char* section, const char* core, char* out, size_t size)
{
    const char* rest = section + std::strlen(core);   // "", "/dir:FOLDER" or "/game:NAME"
    if (rest[0] == '\0')
    {
        std::snprintf(out, size, "%s", piccolo_text(strings, Str::core_options_section_core));
        return;
    }
    bool folder = std::strncmp(rest, "/dir:", 5) == 0;
    const char* colon = std::strchr(rest, ':');
    std::snprintf(out, size, "%s: %s", piccolo_text(strings, folder ? Str::core_options_section_folder : Str::core_options_section_game),
                  colon != nullptr ? colon + 1 : section);
}

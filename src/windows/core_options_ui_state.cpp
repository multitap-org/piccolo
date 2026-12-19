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
    const char* label = option->value_labels[index];
    return label != nullptr ? label : option->values[index];
}

const char* core_options_ui_option_label(const LibretroOption* option, bool in_category)
{
    const char* label = in_category && option->label_in_category != nullptr ? option->label_in_category : option->label;
    return label != nullptr ? label : option->key;
}

uint32_t core_options_ui_current(const CoreOptionsUi* ui, const CoreOptionsUiState* state, const LibretroOption* option)
{
    const char* at_layer = core_options_store_get_at(state->store, ui->layer, option->key, nullptr);
    uint32_t current = option->default_index;
    for (uint32_t v = 0; at_layer != nullptr && v < option->value_count; v++)
    {
        if (std::strcmp(option->values[v], at_layer) == 0)
        {
            current = v;
        }
    }
    return current;
}

bool core_options_ui_stored_here(const CoreOptionsUi* ui, const CoreOptionsUiState* state, const LibretroOption* option)
{
    return core_options_store_get_layer(state->store, ui->layer, option->key) != nullptr;
}

const char* core_options_ui_marker(const CoreOptionsUiState* state, const char* key)
{
    CoreOptionLayer source = CoreOptionLayer::core;
    if (core_options_store_get(state->store, key, &source) == nullptr)
    {
        return "";
    }
    return source == CoreOptionLayer::game ? "G" : (source == CoreOptionLayer::directory ? "F" : "C");
}

bool core_options_ui_in_section(const LibretroOptions* options, const LibretroOption* option, const std::string& section)
{
    bool known_category = false;
    for (uint32_t c = 0; option->category_key != nullptr && c < options->category_count; c++)
    {
        known_category = known_category || std::strcmp(options->categories[c].key, option->category_key) == 0;
    }
    if (!known_category)
    {
        return section.empty();   // no category (or one the core didn't declare): GENERAL
    }
    return section == option->category_key;
}

bool core_options_ui_fix_section(CoreOptionsUi* ui, const LibretroOptions* options)
{
    bool has_general = false;
    for (uint32_t i = 0; i < options->count; i++)
    {
        has_general = has_general || (options->options[i].visible && core_options_ui_in_section(options, &options->options[i], ""));
    }
    // A section that no longer exists (another core): the first one.
    bool known = ui->section.empty() && has_general;
    for (uint32_t c = 0; !known && c < options->category_count; c++)
    {
        known = ui->section == options->categories[c].key;
    }
    if (!known)
    {
        ui->section = has_general || options->category_count == 0 ? "" : options->categories[0].key;
    }
    return has_general;
}

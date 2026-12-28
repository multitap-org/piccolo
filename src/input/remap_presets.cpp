#include "remap_presets.h"

#include "host_fs.h"
#include "host_log.h"
#include "input_config.h"
#include "remap_edit.h"
#include "settings_file.h"

static bool read_preset(const SettingsFileSection* section, const char* source_name, RemapPreset* preset)
{
    for (size_t e = 0; e < section->entries.size(); e++)
    {
        const SettingsFileEntry* entry = &section->entries[e];
        if (text_by_language_read(&preset->name, "name", entry) || text_by_language_read(&preset->help, "help", entry))
        {
            continue;
        }
        InputBindingOverride change = {};
        if (!input_action_parse(entry->key.c_str(), &change.action) || !input_action_is_pad(change.action) ||
            !input_sources_parse(&entry->value, change.sources))
        {
            host_log(LogLevel::warning, "%s: [%s] %s = %s: not understood, preset skipped", source_name, section->name.c_str(),
                     entry->key.c_str(), entry->value.c_str());
            return false;
        }
        preset->changes.push_back(change);
    }
    return !preset->changes.empty();
}

size_t remap_presets_parse(RemapPresets* presets, const char* text, size_t size, const char* source_name)
{
    SettingsFile file = {};
    settings_file_parse(&file, text, size, source_name);
    presets->list.clear();
    for (size_t s = 0; s < file.sections.size(); s++)
    {
        RemapPreset preset;
        if (read_preset(&file.sections[s], source_name, &preset))
        {
            presets->list.push_back(preset);
        }
    }
    return presets->list.size();
}

bool remap_presets_load(RemapPresets* presets, const char* path)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(path, &data, &size))
    {
        return false;
    }
    RemapPresets parsed;
    size_t count = remap_presets_parse(&parsed, reinterpret_cast<const char*>(data), size, path);
    delete[] data;
    if (count == 0)
    {
        return false;
    }
    *presets = parsed;
    return true;
}

bool remap_preset_fits(const RemapPreset* preset, const std::vector<InputAction>* actions)
{
    for (size_t c = 0; c < preset->changes.size(); c++)
    {
        bool found = input_sources_count(preset->changes[c].sources) == 0;
        for (size_t a = 0; a < actions->size() && !found; a++)
        {
            found = (*actions)[a] == preset->changes[c].action;
        }
        if (!found)
        {
            return false;
        }
    }
    return true;
}

bool remap_preset_in_use(const RemapPreset* preset, const InputBindingSet* effective)
{
    for (size_t c = 0; c < preset->changes.size(); c++)
    {
        const InputBindingOverride* change = &preset->changes[c];
        if (!input_sources_same(change->sources, effective->sources[static_cast<uint32_t>(change->action)]))
        {
            return false;
        }
    }
    return true;
}

void remap_preset_apply(const RemapPreset* preset, InputSystem* input, uint32_t controller, uint32_t port)
{
    for (size_t c = 0; c < preset->changes.size(); c++)
    {
        const InputBindingOverride* change = &preset->changes[c];
        InputBindingOverride* written = remap_edit_override(input, controller, port, change->action);
        *written = *change;
    }
}

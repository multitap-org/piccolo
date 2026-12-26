#include "touch_scopes.h"

#include "settings_view.h"   // the layers in their order

constexpr char MARK = '@';   // no pad's section starts with it

bool touch_scope_exists(const TouchScopes* scopes, SettingLayer layer)
{
    return settings_view_scope_exists(layer, !scopes->core.empty(), !scopes->folder.empty(), !scopes->game.empty());
}

std::string touch_scope_prefix(const TouchScopes* scopes, SettingLayer layer)
{
    switch (layer)
    {
    case SettingLayer::defaults:
    case SettingLayer::global:
        break;
    case SettingLayer::core:
        return std::string(1, MARK) + "core:" + scopes->core + "/";
    case SettingLayer::folder:
        return std::string(1, MARK) + "folder:" + scopes->folder + "/";
    case SettingLayer::game:
        return std::string(1, MARK) + "game:" + scopes->core + "/" + scopes->game + "/";
    }
    return "";
}

// Whether `name` is one of the sections `prefix` starts ("": the plain ones).
static bool in_layer(const std::string* name, const std::string* prefix)
{
    return prefix->empty() ? name->empty() || (*name)[0] != MARK : name->compare(0, prefix->size(), *prefix) == 0;
}

bool touch_scope_has(const SettingsFile* store, const TouchScopes* scopes, SettingLayer layer)
{
    if (layer == SettingLayer::global)
    {
        return true;
    }
    std::string prefix = touch_scope_prefix(scopes, layer);
    for (size_t s = 0; s < store->sections.size(); s++)
    {
        if (!store->sections[s].entries.empty() && in_layer(&store->sections[s].name, &prefix))
        {
            return true;
        }
    }
    return false;
}

SettingLayer touch_scope_in_force(const SettingsFile* store, const TouchScopes* scopes, SettingLayer upto)
{
    SettingLayer found = SettingLayer::global;
    for (uint32_t i = 0; i < SETTINGS_SCOPES; i++)
    {
        SettingLayer layer = SETTINGS_SCOPE_LAYERS[i];
        if (touch_scope_exists(scopes, layer) && touch_scope_has(store, scopes, layer))
        {
            found = layer;
        }
        if (layer == upto)
        {
            break;
        }
    }
    return found;
}

void touch_scope_read(const SettingsFile* store, const TouchScopes* scopes, SettingLayer layer, SettingsFile* layout)
{
    std::string prefix = touch_scope_prefix(scopes, layer);
    layout->sections.clear();
    for (size_t s = 0; s < store->sections.size(); s++)
    {
        if (in_layer(&store->sections[s].name, &prefix))
        {
            SettingsFileSection section = store->sections[s];
            section.name.erase(0, prefix.size());
            layout->sections.push_back(section);
        }
    }
}

void touch_scope_drop(SettingsFile* store, const TouchScopes* scopes, SettingLayer layer)
{
    std::string prefix = touch_scope_prefix(scopes, layer);
    for (size_t s = store->sections.size(); s > 0; s--)
    {
        if (in_layer(&store->sections[s - 1].name, &prefix))
        {
            store->sections.erase(store->sections.begin() + static_cast<long>(s - 1));
        }
    }
}

void touch_scope_write(SettingsFile* store, const TouchScopes* scopes, SettingLayer layer, const SettingsFile* layout)
{
    touch_scope_drop(store, scopes, layer);
    std::string prefix = touch_scope_prefix(scopes, layer);
    for (size_t s = 0; s < layout->sections.size(); s++)
    {
        const SettingsFileSection* section = &layout->sections[s];
        for (size_t e = 0; e < section->entries.size(); e++)
        {
            settings_file_set(store, (prefix + section->name).c_str(), section->entries[e].key.c_str(), section->entries[e].value.c_str());
        }
    }
}

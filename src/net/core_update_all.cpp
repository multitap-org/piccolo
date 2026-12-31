#include "core_update_all.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "piccolo_text.h"

// Listed: installed cores always (so they can still be removed or updated);
// the others when the SHOW switches allow both their license and their type.
bool core_update_all_listed(const CoresShow* show, const CoreUpdater* updater, int32_t entry)
{
    if (core_updater_status(updater, entry) != CoreStatus::not_installed)
    {
        return true;
    }
    const CoreIndexEntry* chosen = &updater->index.entries[static_cast<size_t>(entry)];
    if (!chosen->free && !show->non_free)
    {
        return false;
    }
    switch (chosen->type)
    {
        case CoreType::main:         return true;
        case CoreType::legacy:       return show->legacy;
        case CoreType::experimental: return show->experimental;
    }
    return false;
}

bool core_update_all_has_system(const CoreIndexEntry* entry, const char* system)
{
    size_t length = std::strlen(system);
    if (length == 0)
    {
        return true;
    }
    const char* at = entry->systems.c_str();
    while (at != nullptr)
    {
        const char* bar = std::strchr(at, '|');
        size_t one = bar != nullptr ? static_cast<size_t>(bar - at) : std::strlen(at);
        if (one == length && std::strncmp(at, system, length) == 0)
        {
            return true;
        }
        at = bar != nullptr ? bar + 1 : nullptr;
    }
    return false;
}

void core_update_all_systems(const CoresShow* show, const CoreUpdater* updater, std::vector<std::string>* systems)
{
    systems->clear();
    for (size_t i = 0; i < updater->index.entries.size(); i++)
    {
        if (!core_update_all_listed(show, updater, static_cast<int32_t>(i)))
        {
            continue;
        }
        const std::string* list = &updater->index.entries[i].systems;
        size_t start = 0;
        while (start < list->size())
        {
            size_t bar = list->find('|', start);
            size_t end = bar != std::string::npos ? bar : list->size();
            if (end > start)
            {
                systems->push_back(list->substr(start, end - start));
            }
            start = end + 1;
        }
    }
    std::sort(systems->begin(), systems->end());
    systems->erase(std::unique(systems->begin(), systems->end()), systems->end());
}

int32_t core_update_all_unusable(const CoreCatalog* catalog, CoreUnusable* out, int32_t max)
{
    int32_t count = 0;
    for (int32_t i = 0; i < catalog->count && count < max; i++)
    {
        const CoreCatalogEntry* entry = &catalog->entries[i];
        if (entry->info.usable)
        {
            continue;
        }
        out[count].file_name = entry->file_name;
        out[count].reason = entry->info.error;
        out[count].code = entry->info.error_code;
        count++;
    }
    return count;
}

bool core_unusable_text(LibretroCoreError code, Str* text)
{
    if (code == LibretroCoreError::none || code == LibretroCoreError::unknown)
    {
        return false;
    }
    return piccolo_text_find(libretro_core_error_key(code), text);
}

int32_t core_update_all_next(const CoresShow* show, const CoreUpdater* updater, const char* running_file)
{
    for (size_t i = 0; i < updater->index.entries.size(); i++)
    {
        int32_t entry = static_cast<int32_t>(i);
        if (core_update_all_listed(show, updater, entry) && core_updater_status(updater, entry) == CoreStatus::update &&
            updater->index.entries[i].file != running_file &&
            (!updater->free_only || updater->index.entries[i].free))
        {
            return entry;
        }
    }
    return -1;
}

void core_update_all_start(CoreUpdateAll* job, CoreUpdater* updater)
{
    job->active = true;
    updater->message_is_error = false;   // a new run: don't stop on the last error
}

void core_update_all_stop(CoreUpdateAll* job)
{
    job->active = false;
}

void core_update_all_step(CoreUpdateAll* job, CoreUpdater* updater, const CoresShow* show, const char* running_file)
{
    if (!job->active || updater->state != CoreUpdaterState::idle)
    {
        return;
    }
    if (updater->message_is_error)
    {
        job->active = false;
        return;
    }
    int32_t entry = core_update_all_next(show, updater, running_file);
    if (entry < 0)
    {
        job->active = false;
        return;
    }
    core_updater_install(updater, entry, running_file);
}

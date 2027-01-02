// LOAD GAME with the core asked after (load_game_rules.h).

#include "load_game_rules.h"

#include "content_archive.h"
#include "libretro_host.h"

bool load_game_loads_games(const LibretroCoreInfo* info)
{
    // (An empty extension list accepts any file: a standalone core's would
    // claim every one.)
    return info->usable && !(info->supports_no_game && info->extensions[0] == '\0');
}

bool load_game_opens(const CoreCatalog* catalog, const char* name)
{
    for (int32_t i = 0; i < catalog->count; i++)
    {
        const LibretroCoreInfo* info = &catalog->entries[i].info;
        if (load_game_loads_games(info) && libretro_core_info_accepts(info, name))
        {
            return true;
        }
    }
    return false;
}

void load_game_cores_for(const CoreCatalog* catalog, const char* name, std::vector<int32_t>* cores)
{
    cores->clear();
    bool any = load_game_opens(catalog, name);
    for (int32_t i = 0; i < catalog->count; i++)
    {
        const LibretroCoreInfo* info = &catalog->entries[i].info;
        if (load_game_loads_games(info) && (!any || libretro_core_info_accepts(info, name)))
        {
            cores->push_back(i);
        }
    }
}

void load_game_archive_cores(const CoreCatalog* catalog, const char* name, std::vector<int32_t>* cores)
{
    cores->clear();
    for (int32_t i = 0; i < catalog->count; i++)
    {
        const LibretroCoreInfo* info = &catalog->entries[i].info;
        if (load_game_loads_games(info) && content_archive_core_takes_whole(info, name))
        {
            cores->push_back(i);
        }
    }
}

static bool starts_alone(const LibretroCoreInfo* info)
{
    return info->usable && info->supports_no_game;
}

bool load_game_any_standalone(const CoreCatalog* catalog)
{
    for (int32_t i = 0; i < catalog->count; i++)
    {
        if (starts_alone(&catalog->entries[i].info))
        {
            return true;
        }
    }
    return false;
}

void load_game_standalone(const CoreCatalog* catalog, std::vector<int32_t>* cores)
{
    cores->clear();
    for (int32_t i = 0; i < catalog->count; i++)
    {
        if (starts_alone(&catalog->entries[i].info))
        {
            cores->push_back(i);
        }
    }
}

int32_t load_game_archive_files(const CoreCatalog* catalog, const std::vector<ArchiveEntry>* entries, std::string* single)
{
    int32_t count = 0;
    single->clear();
    for (size_t e = 0; e < entries->size(); e++)
    {
        // (One entry at a time: content_archive_loadable knows which are hidden.)
        std::vector<ArchiveEntry> one(1, (*entries)[e]);
        std::string name;
        bool opens = false;
        for (int32_t i = 0; i < catalog->count && !opens; i++)
        {
            opens = load_game_loads_games(&catalog->entries[i].info) && content_archive_loadable(&catalog->entries[i].info, &one, &name) == 1;
        }
        if (opens)
        {
            count++;
            *single = name;
        }
    }
    if (count != 1)
    {
        single->clear();
    }
    return count;
}

void load_game_path_end(const char* path, float room, LoadGameMeasure measure, const void* user, char* out, size_t size)
{
    std::snprintf(out, size, "%s", path);
    while (*path != '\0' && measure(user, out) > room)
    {
        path++;
        while ((static_cast<unsigned char>(*path) & 0xC0u) == 0x80u)   // a whole UTF-8 letter
        {
            path++;
        }
        std::snprintf(out, size, "...%s", path);
    }
}

void load_game_core_choices(const CoreCatalog* catalog, const std::vector<int32_t>* cores, const char* last_core,
                            std::vector<LoadGameCore>* choices)
{
    choices->clear();
    for (size_t i = 0; i < cores->size(); i++)
    {
        const CoreCatalogEntry* entry = &catalog->entries[(*cores)[i]];
        char path[LIBRETRO_PATH_MAX] = {};
        if (!core_catalog_path(catalog, entry, path, sizeof(path)))
        {
            continue;
        }
        LoadGameCore core;
        core.path = path;
        core.name = entry->info.name;
        core.version = entry->info.version;
        choices->insert(core.path == last_core ? choices->begin() : choices->end(), core);
    }
}

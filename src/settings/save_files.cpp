// A game's four saves (save_files.h).

#include "save_files.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "device_saves.h"
#include "host_fs.h"
#include "host_hash.h"
#include "host_log.h"
#include "link_saves.h"
#include "settings_file.h"

static const char* const FILE_HEADER = "Which save each game used last, and where its saves came from.";

static const char* const ORIGIN_NAMES[] = {"here", "console", "copy", "device"};   // SaveOrigin
constexpr uint32_t ORIGINS = sizeof(ORIGIN_NAMES) / sizeof(ORIGIN_NAMES[0]);

// --- Folders ------------------------------------------------------------------

std::string save_files_own_folder(uint32_t number)
{
    return number <= 1 ? std::string() : link_saves_own_directory("", number);
}

// Save `number` of the game whose save 1 is in `folder`.
static std::string numbered_folder(const std::string* folder, uint32_t number)
{
    return number <= 1 ? *folder : link_saves_own_directory(folder->c_str(), number);
}

std::string save_files_folder(const SaveGame* game, uint32_t number)
{
    return numbered_folder(&game->folder, number);
}

static std::string full_path(const SaveGame* game, const std::string* folder)
{
    return folder->empty() ? game->directory : game->directory + "/" + *folder;
}

static std::string first_part(const std::string* folder)
{
    return folder->substr(0, folder->find('/'));
}

// A core and its twin for the link cable keep their files the same way.
static std::string family(const std::string* core)
{
    static const char TWIN[] = "_link";
    constexpr size_t LENGTH = sizeof(TWIN) - 1;
    bool twin = core->size() > LENGTH && core->compare(core->size() - LENGTH, LENGTH, TWIN) == 0;
    return twin ? core->substr(0, core->size() - LENGTH) : *core;
}

static bool same_family(const SaveGame* game, const std::string* owner)
{
    return family(&game->core) == family(owner);
}

// --- A save's files -------------------------------------------------------------

struct SaveFound
{
    std::vector<HostFsEntry> files;
    bool        srm = false;      // one of them is its .srm
    bool        unknown = false;  // the folder can't be read: it may have one
    uint64_t    modified = 0;     // the newest, without the clock's (it changes by itself)
};

static bool is_end(const std::string* end, const char* wanted)
{
    if (end->size() != std::strlen(wanted))
    {
        return false;
    }
    for (size_t i = 0; i < end->size(); i++)
    {
        char c = (*end)[i];
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        if (c != wanted[i])
        {
            return false;
        }
    }
    return true;
}

// `whole`: all its files; else its .srm alone.
static SaveFound find_save(const SaveGame* game, const std::string* folder, bool whole)
{
    SaveFound found;
    std::string path = full_path(game, folder);
    if (host_fs_access(path.c_str()) == HostFsAccess::missing)
    {
        return found;
    }
    std::vector<HostFsEntry> entries;
    if (!host_fs_list_directory(path.c_str(), &entries))
    {
        found.unknown = true;
        return found;
    }
    uint64_t clock = 0;
    for (size_t i = 0; i < entries.size(); i++)
    {
        const HostFsEntry* entry = &entries[i];
        std::string end;
        if (entry->is_directory || !device_saves_is_save(entry->name.c_str(), game->name.c_str(), &end))
        {
            continue;
        }
        bool srm = is_end(&end, ".srm");
        if (!whole && !srm)
        {
            continue;
        }
        found.srm = found.srm || srm;
        found.files.push_back(*entry);
        uint64_t* newest = is_end(&end, ".rtc") ? &clock : &found.modified;
        *newest = entry->mtime > *newest ? entry->mtime : *newest;
    }
    found.modified = found.modified != 0 ? found.modified : clock;
    return found;
}

// What is in a save, to tell it from another: "" when it can't be read. The
// clock isn't counted: it changes by itself.
static std::string content_of(const SaveGame* game, const std::string* folder, bool whole)
{
    SaveFound found = find_save(game, folder, whole);
    std::vector<std::string> names;
    size_t name_length = game->name.size();
    for (size_t i = 0; i < found.files.size(); i++)
    {
        std::string end = found.files[i].name.substr(name_length);
        if (!is_end(&end, ".rtc"))
        {
            names.push_back(found.files[i].name);
        }
    }
    std::sort(names.begin(), names.end());
    if (names.empty())
    {
        return "";
    }
    uint64_t hash = HOST_HASH_START;
    for (size_t i = 0; i < names.size(); i++)
    {
        uint8_t* data = nullptr;
        size_t size = 0;
        if (!host_fs_read_file((full_path(game, folder) + "/" + names[i]).c_str(), &data, &size))
        {
            return "";
        }
        for (size_t c = name_length; c < names[i].size(); c++)
        {
            hash = host_hash_mix(hash, static_cast<uint8_t>(names[i][c]));
        }
        hash = host_hash_mix(hash, size);
        for (size_t b = 0; b < size; b++)
        {
            hash = host_hash_mix(hash, data[b]);
        }
        delete[] data;
    }
    char text[32] = {};
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(hash));
    return text;
}

// The AUTO state of save `number` (app_states.cpp names it): when it was made, 0 if there is none.
static uint64_t auto_state_date(const SaveGame* game, uint32_t number)
{
    if (game->states.empty())
    {
        return 0;
    }
    std::string path = numbered_folder(&game->states, number) + "/" + game->name + ".state.auto";
    uint64_t size = 0;
    uint64_t modified = 0;
    return host_fs_file_info(path.c_str(), &size, &modified) ? modified : 0;
}

// --- The record -------------------------------------------------------------------

// A game's section, by its save 1's folder.
static std::string section_of(const std::string* folder, const SaveGame* game)
{
    return settings_file_flat_text(link_saves_name(folder, game->name.c_str()).c_str());
}

static std::string key_of(const char* what, uint32_t number)
{
    return std::string(what) + "_" + std::to_string(number);
}

static std::string value_of(const SettingsFile* file, const std::string* section, const char* key)
{
    const char* value = settings_file_get(file, section->c_str(), key);
    return value != nullptr ? value : "";
}

// Save `number` was copied from `from`, which held `content`.
static bool copied_from(const SettingsFile* file, const std::string* section, uint32_t number, const std::string* from,
                        const std::string* content)
{
    return !content->empty() && value_of(file, section, key_of("origin", number).c_str()) == ORIGIN_NAMES[2] &&
           value_of(file, section, key_of("from", number).c_str()) == *from &&
           value_of(file, section, key_of("content", number).c_str()) == *content;
}

static bool set_origin(SettingsFile* file, const std::string* section, uint32_t number, SaveOrigin origin, const char* from)
{
    return settings_file_set(file, section->c_str(), key_of("origin", number).c_str(),
                             ORIGIN_NAMES[static_cast<uint32_t>(origin)]) &&
           settings_file_set(file, section->c_str(), key_of("from", number).c_str(), from);
}

static uint32_t last_in(const SettingsFile* file, const std::string* section)
{
    long last = std::strtol(value_of(file, section, "last").c_str(), nullptr, 10);
    return last >= 1 && last <= static_cast<long>(SAVE_FILES_COUNT) ? static_cast<uint32_t>(last) : 1;
}

// A record that can't be read is left alone: nothing of it is known, and nothing is written over it.
static bool load_record(SettingsFile* file, const char* record)
{
    *file = {};
    if (settings_file_load(file, record))
    {
        return true;
    }
    host_log(LogLevel::warning, "Save files: %s can't be read", record);
    *file = {};
    return false;
}

static void save_record(const SettingsFile* file, const char* record)
{
    if (!settings_file_save(file, record, FILE_HEADER))
    {
        host_log(LogLevel::warning, "Save files: %s can't be written", record);
    }
}

// --- The four ---------------------------------------------------------------------

void save_files_read(const char* record, const SaveGame* game, SaveFile* files)
{
    SettingsFile file;
    load_record(&file, record);
    std::string section = section_of(&game->folder, game);
    for (uint32_t i = 0; i < SAVE_FILES_COUNT; i++)
    {
        uint32_t number = i + 1;
        SaveFile* save = &files[i];
        *save = {};
        std::string folder = save_files_folder(game, number);
        SaveFound found = find_save(game, &folder, true);
        save->used = !found.files.empty() || found.unknown;
        save->modified = found.modified;
        if (!save->used)
        {
            save->modified = auto_state_date(game, number);
            save->resumes = save->modified != 0;
        }
        std::string origin = value_of(&file, &section, key_of("origin", number).c_str());
        save->from = value_of(&file, &section, key_of("from", number).c_str());
        // With nothing written about it, only a console can have made it.
        save->origin = number == 1 ? SaveOrigin::here : SaveOrigin::console;
        save->console = number;
        for (uint32_t o = 0; o < ORIGINS; o++)
        {
            save->origin = origin == ORIGIN_NAMES[o] ? static_cast<SaveOrigin>(o) : save->origin;
        }
        if (save->origin == SaveOrigin::console && !save->from.empty())
        {
            save->console = static_cast<uint32_t>(std::strtoul(save->from.c_str(), nullptr, 10));
        }
    }
}

uint32_t save_files_last(const char* record, const SaveGame* game)
{
    SettingsFile file;
    load_record(&file, record);
    std::string section = section_of(&game->folder, game);
    return last_in(&file, &section);
}

static bool save_is_there(const SaveGame* game, uint32_t number)
{
    std::string folder = save_files_folder(game, number);
    SaveFound found = find_save(game, &folder, true);
    return !found.files.empty() || found.unknown;
}

void save_files_use(const char* record, const SaveGame* game, uint32_t number)
{
    SettingsFile file;
    std::string section = section_of(&game->folder, game);
    if (load_record(&file, record) && last_in(&file, &section) != number)
    {
        settings_file_set(&file, section.c_str(), "last", std::to_string(number).c_str());
        save_record(&file, record);
    }
}

bool save_files_start(const char* record, const SaveGame* game, uint32_t number)
{
    SettingsFile file;
    if (!load_record(&file, record))
    {
        return true;
    }
    std::string section = section_of(&game->folder, game);
    std::string fresh_key = key_of("fresh", number);
    bool fresh = !value_of(&file, &section, fresh_key.c_str()).empty();
    bool empty = !save_is_there(game, number) && auto_state_date(game, number) == 0;
    bool changed = fresh || last_in(&file, &section) != number;
    if (fresh)
    {
        settings_file_remove(&file, section.c_str(), fresh_key.c_str());
    }
    if (empty && number != 1)
    {
        set_origin(&file, &section, number, SaveOrigin::here, "");
        changed = true;
    }
    if (changed)   // (a game on its save 1, as nearly all, writes nothing)
    {
        settings_file_set(&file, section.c_str(), "last", std::to_string(number).c_str());
        save_record(&file, record);
    }
    return !fresh;
}

void save_files_start_console(const char* record, const SaveGame* game, uint32_t number, uint32_t console)
{
    SettingsFile file;
    if (save_is_there(game, number) || !load_record(&file, record))
    {
        return;
    }
    std::string section = section_of(&game->folder, game);
    set_origin(&file, &section, number, SaveOrigin::console, std::to_string(console).c_str());
    save_record(&file, record);
}

void save_files_new(const char* record, const SaveGame* game, uint32_t number)
{
    SettingsFile file;
    if (!load_record(&file, record))
    {
        return;
    }
    std::string section = section_of(&game->folder, game);
    set_origin(&file, &section, number, SaveOrigin::here, "");
    settings_file_set(&file, section.c_str(), key_of("fresh", number).c_str(), "1");
    save_record(&file, record);
}

void save_files_from_device(const char* record, const SaveGame* game, uint32_t number, const char* name)
{
    SettingsFile file;
    if (!load_record(&file, record))
    {
        return;
    }
    std::string section = section_of(&game->folder, game);
    set_origin(&file, &section, number, SaveOrigin::device, settings_file_flat_text(name).c_str());
    save_record(&file, record);
}

// --- Saves elsewhere -----------------------------------------------------------------

// The saves 1 to 4 whose save 1 would be in `folder`, those that are there.
static void add_group(const SaveGame* game, const std::string* folder, std::vector<SaveSource>* sources)
{
    std::string owner = first_part(folder);
    for (uint32_t number = 1; number <= SAVE_FILES_COUNT; number++)
    {
        SaveSource source;
        source.folder = numbered_folder(folder, number);
        source.number = number;
        source.owner = owner;
        SaveFound found = find_save(game, &source.folder, same_family(game, &owner));
        if (!found.files.empty())
        {
            source.modified = found.modified;
            sources->push_back(source);
        }
    }
}

static bool newer_first(const SaveSource& a, const SaveSource& b)
{
    return a.modified != b.modified ? a.modified > b.modified : a.folder < b.folder;
}

// A name ends like a console's folder: "console 2".
static bool is_console_folder(const std::string* name)
{
    for (uint32_t number = 2; number <= SAVE_FILES_COUNT; number++)
    {
        if (*name == save_files_own_folder(number))
        {
            return true;
        }
    }
    return false;
}

// The folders, inside SAVES, where the game's save 1 may be.
static void save_places(const SaveGame* game, std::vector<std::string>* places)
{
    places->clear();
    places->push_back(game->folder);
    std::vector<HostFsEntry> entries;
    if (game->alone || !host_fs_list_directory(game->directory.c_str(), &entries))
    {
        return;
    }
    std::vector<std::string> others = {""};
    for (size_t i = 0; i < entries.size(); i++)
    {
        // (SAVES/console 2 is where consoles kept theirs before: save 2 of SAVES itself.)
        if (entries[i].is_directory && !is_console_folder(&entries[i].name))
        {
            others.push_back(entries[i].name);                      // by core (or by folder, from before)
            others.push_back(entries[i].name + "/" + game->name);   // by game
        }
    }
    for (size_t i = 0; i < others.size(); i++)
    {
        if (std::find(places->begin(), places->end(), others[i]) == places->end())
        {
            places->push_back(others[i]);
        }
    }
}

void save_files_sources(const SaveGame* game, std::vector<SaveSource>* sources)
{
    sources->clear();
    if (game->directory.empty())
    {
        return;
    }
    std::vector<std::string> places;
    save_places(game, &places);
    for (size_t i = 0; i < places.size(); i++)
    {
        add_group(game, &places[i], sources);
    }
    std::sort(sources->begin(), sources->end(), newer_first);
}

// The folder `source`'s save 1 is in.
static std::string group_of(const SaveSource* source)
{
    if (source->number <= 1)
    {
        return source->folder;
    }
    std::string own = save_files_own_folder(source->number);
    size_t length = source->folder.size() - own.size();
    return length == 0 ? std::string() : source->folder.substr(0, length - 1);
}

// Is `content`, `source`'s, in one of the game's own saves already?
static bool is_here(const SaveGame* game, const SaveSource* source, const std::string* content)
{
    for (uint32_t number = 1; number <= SAVE_FILES_COUNT; number++)
    {
        std::string folder = save_files_folder(game, number);
        if (content_of(game, &folder, same_family(game, &source->owner)) == *content)
        {
            return true;
        }
    }
    return false;
}

bool save_files_newer(const char* record, const SaveGame* game, SaveSource* newer)
{
    if (game->directory.empty() || game->alone)
    {
        return false;
    }
    SettingsFile file;
    load_record(&file, record);
    std::string section = section_of(&game->folder, game);
    std::string in_use_folder = save_files_folder(game, last_in(&file, &section));
    SaveFound in_use = find_save(game, &in_use_folder, true);
    if (in_use.unknown)
    {
        return false;
    }
    std::vector<SaveSource> sources;
    save_files_sources(game, &sources);
    for (size_t i = 0; i < sources.size(); i++)
    {
        const SaveSource* source = &sources[i];
        if (!in_use.files.empty() && source->modified <= in_use.modified)
        {
            return false;   // (the newest come first)
        }
        std::string group = group_of(source);
        std::string group_section = section_of(&group, game);
        if (group == game->folder || source->number != last_in(&file, &group_section))
        {
            continue;
        }
        std::string content = content_of(game, &source->folder, same_family(game, &source->owner));
        bool declined = value_of(&file, &section, "declined") == source->folder &&
                        value_of(&file, &section, "declined_content") == content;
        if (!content.empty() && !declined && !is_here(game, source, &content))
        {
            *newer = *source;
            return true;
        }
        if (declined)
        {
            return false;   // (an older one isn't offered in its place)
        }
    }
    return false;
}

void save_files_decline(const char* record, const SaveGame* game, const SaveSource* source)
{
    SettingsFile file;
    if (!load_record(&file, record))
    {
        return;
    }
    std::string section = section_of(&game->folder, game);
    std::string content = content_of(game, &source->folder, same_family(game, &source->owner));
    settings_file_set(&file, section.c_str(), "declined", source->folder.c_str());
    settings_file_set(&file, section.c_str(), "declined_content", content.c_str());
    save_record(&file, record);
}

uint32_t save_files_place_for(const char* record, const SaveGame* game, const SaveSource* source, bool* updates)
{
    *updates = false;
    SettingsFile file;
    load_record(&file, record);
    std::string section = section_of(&game->folder, game);
    std::string group = group_of(source);
    std::string group_section = section_of(&group, game);
    uint32_t empty = 0;
    for (uint32_t number = 1; number <= SAVE_FILES_COUNT; number++)
    {
        std::string folder = save_files_folder(game, number);
        if (!save_is_there(game, number))
        {
            if (auto_state_date(game, number) != 0)
            {
                continue;   // (played, not saved yet: its AUTO state)
            }
            empty = empty == 0 ? number : empty;
            continue;
        }
        std::string content = content_of(game, &folder, same_family(game, &source->owner));
        if (copied_from(&file, &section, number, &source->folder, &content) ||
            copied_from(&file, &group_section, source->number, &folder, &content))
        {
            *updates = true;
            return number;
        }
    }
    return empty;
}

bool save_files_copy(const char* record, const SaveGame* game, const SaveSource* source, uint32_t number)
{
    bool whole = same_family(game, &source->owner);
    std::string folder = save_files_folder(game, number);
    SaveFound from = find_save(game, &source->folder, whole);
    SaveFound before = find_save(game, &folder, true);
    if (from.files.empty() || before.unknown)
    {
        return false;
    }
    std::string from_path = full_path(game, &source->folder) + "/";
    std::string to_path = full_path(game, &folder) + "/";
    std::vector<std::string> made;
    bool copied = true;
    for (size_t i = 0; i < from.files.size() && copied; i++)
    {
        // (Its end as it is there, its name as this game's: capitals may differ.)
        std::string name = game->name + from.files[i].name.substr(game->name.size());
        std::string to = to_path + name;
        copied = link_saves_copy_file((from_path + from.files[i].name).c_str(), to.c_str());
        if (copied)
        {
            host_fs_set_mtime(to.c_str(), from.files[i].mtime);   // when it was played, not when it was copied
            made.push_back(name);
        }
    }
    if (!copied)
    {
        for (size_t i = 0; i < made.size() && before.files.empty(); i++)
        {
            host_fs_remove_file((to_path + made[i]).c_str());
        }
        host_log(LogLevel::warning, "Save files: %s could NOT be copied to %s", from_path.c_str(), to_path.c_str());
        return false;
    }
    // What the save had that this one doesn't: another save's. Its clock stays.
    for (size_t i = 0; i < before.files.size(); i++)
    {
        std::string end = before.files[i].name.substr(game->name.size());
        bool replaced = is_end(&end, ".rtc");
        for (size_t m = 0; m < made.size(); m++)
        {
            std::string made_end = made[m].substr(game->name.size());
            replaced = replaced || link_saves_name(&end, "") == link_saves_name(&made_end, "");
        }
        if (!replaced)
        {
            host_fs_remove_file((to_path + before.files[i].name).c_str());
        }
    }
    host_log(LogLevel::info, "Save files: %s copied from %s to %s", game->name.c_str(), from_path.c_str(), to_path.c_str());
    SettingsFile file;
    if (load_record(&file, record))
    {
        std::string section = section_of(&game->folder, game);
        std::string content = content_of(game, &folder, whole);
        set_origin(&file, &section, number, SaveOrigin::copy, source->folder.c_str());
        settings_file_set(&file, section.c_str(), key_of("content", number).c_str(), content.c_str());
        settings_file_set(&file, section.c_str(), key_of("fresh", number).c_str(), "1");
        save_record(&file, record);
    }
    return true;
}

// The saves of games that live on another device (device_saves.h).

#include "device_saves.h"

#include <algorithm>
#include <cstring>

#include "host_fs.h"
#include "host_log.h"
#include "net_content_path.h"
#include "settings_file.h"

static const char* FILE_HEADER = "Which game each save name belongs to, for games that live on another device.";

static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

// Ignoring ASCII case: on Windows and macOS "tetris.srm" and "Tetris.srm" are one file.
static bool same_name(const char* a, const char* b)
{
    size_t i = 0;
    while (a[i] != '\0' && lower(a[i]) == lower(b[i]))
    {
        i++;
    }
    return a[i] == '\0' && b[i] == '\0';
}

static std::string value_of(const SettingsFile* file, const SettingsFileSection* section, const char* key)
{
    const char* value = settings_file_get(file, section->name.c_str(), key);
    return value != nullptr ? value : "";
}

// A device's name as a folder's.
static std::string folder_for_device(const std::string* device_name)
{
    std::string name = settings_file_flat_text(device_name->c_str());
    for (size_t i = 0; i < name.size(); i++)
    {
        if (static_cast<unsigned char>(name[i]) < ' ' || std::strchr("/\\:*?\"<>|", name[i]) != nullptr)
        {
            name[i] = '_';
        }
    }
    while (!name.empty() && (name.back() == '.' || name.back() == ' '))
    {
        name.pop_back();   // Windows drops them, and it would be another folder
    }
    return net_content_part_is_safe(&name) ? name : "Device";
}

// What device_saves.cfg says of the other games a game could be, or share its name with.
struct NameRecords
{
    std::vector<std::string> folders;        // every folder this name has, with any core
    std::vector<std::string> same_here;      // the same game's, with this core...
    std::vector<std::string> same_address;   // ...with another: from the same place,
    std::vector<std::string> same_content;   // or by its content
    std::vector<std::string> other_here;     // another game's, with this core
};

static void read_records(const SettingsFile* file, const DeviceSavesGame* game, const char* name, NameRecords* records)
{
    for (size_t i = 0; i < file->sections.size(); i++)
    {
        const SettingsFileSection* section = &file->sections[i];
        if (!same_name(value_of(file, section, "name").c_str(), name))
        {
            continue;
        }
        std::string core = value_of(file, section, "core");
        std::string folder = value_of(file, section, "folder");
        bool this_core = core == game->core;
        bool this_content = !game->content.empty() && value_of(file, section, "content") == game->content;
        records->folders.push_back(folder);
        if (this_core)
        {
            (this_content ? &records->same_here : &records->other_here)->push_back(folder);
        }
        else if (section->name == core + "/" + game->address)
        {
            records->same_address.push_back(folder);   // (a file that changed there is still the same game)
        }
        else if (this_content)
        {
            records->same_content.push_back(folder);
        }
    }
}

// The first of `folders` that isn't another game's with this core.
static bool take_free(const std::vector<std::string>* folders, const std::vector<std::string>* others, std::string* folder)
{
    for (size_t i = 0; i < folders->size(); i++)
    {
        if (std::find(others->begin(), others->end(), (*folders)[i]) == others->end())
        {
            *folder = (*folders)[i];
            return true;
        }
    }
    return false;
}

// For a game and core with no record yet.
static std::string choose_folder(const SettingsFile* file, const DeviceSavesGame* game, const char* name)
{
    NameRecords records;
    read_records(file, game, name, &records);
    std::string folder;
    if (!records.same_here.empty())
    {
        return records.same_here[0];
    }
    if (records.folders.empty() || take_free(&records.same_address, &records.other_here, &folder) ||
        take_free(&records.same_content, &records.other_here, &folder))
    {
        return folder;
    }
    std::string base = folder_for_device(&game->device_name);
    folder = net_content_unique_name(&records.folders, &base);
    host_log(LogLevel::info, "Device saves: another game is called \"%s\", this one's saves go in \"%s\"", name, folder.c_str());
    return folder;
}

bool device_saves_folder(const char* path, const DeviceSavesGame* game, std::string* folder)
{
    folder->clear();
    SettingsFile file = {};
    if (!settings_file_load(&file, path))
    {
        host_log(LogLevel::warning, "Device saves: %s can't be read", path);
        return false;
    }
    std::string own = game->core + "/" + game->address;
    std::string name = settings_file_flat_text(game->name.c_str());   // as the file has it
    bool same = false;   // it is in the file as it is now
    int32_t known = settings_file_find_section(&file, own.c_str());
    if (known >= 0)
    {
        const SettingsFileSection* section = &file.sections[static_cast<size_t>(known)];
        *folder = value_of(&file, section, "folder");
        same = value_of(&file, section, "content") == game->content;   // a file that changed there is still the same game
    }
    else
    {
        *folder = choose_folder(&file, game, name.c_str());
    }
    if (same)
    {
        return true;
    }
    bool written = settings_file_set(&file, own.c_str(), "core", game->core.c_str()) &&
                   settings_file_set(&file, own.c_str(), "name", name.c_str()) &&
                   settings_file_set(&file, own.c_str(), "content", game->content.c_str()) &&
                   settings_file_set(&file, own.c_str(), "folder", folder->c_str()) &&
                   settings_file_save(&file, path, FILE_HEADER);
    if (!written)
    {
        host_log(LogLevel::warning, "Device saves: %s can't be written", path);
    }
    return written;
}

bool device_saves_is_save(const char* name, const char* game, std::string* end)
{
    std::string file = name;
    size_t length = std::strlen(game);
    if (length == 0 || file.size() < length + 2 || file[length] != '.' ||
        !same_name(file.substr(0, length).c_str(), game))
    {
        return false;
    }
    std::string rest = file.substr(length);
    std::string extension = rest.substr(1);
    if (extension.size() > 2 && extension[0] >= '0' && extension[0] <= '9' && extension[1] == '.')
    {
        extension.erase(0, 2);   // a memory card by its number: "Game.0.mcr"
    }
    for (size_t i = 0; i < extension.size(); i++)
    {
        extension[i] = lower(extension[i]);
    }
    // SAVES and STATES may be one folder; ".tmp" is a write that was cut short.
    bool other = extension.empty() || extension.find('.') != std::string::npos ||
                 extension.compare(0, 5, "state") == 0 || extension == "undo" || extension == "png" ||
                 extension == "tmp";
    if (!other && end != nullptr)
    {
        *end = rest;
    }
    return !other;
}

bool device_saves_has_any(const char* folder, const char* game)
{
    if (host_fs_access(folder) == HostFsAccess::missing)
    {
        return false;
    }
    std::vector<HostFsEntry> entries;
    if (!host_fs_list_directory(folder, &entries))
    {
        return true;
    }
    for (size_t i = 0; i < entries.size(); i++)
    {
        if (!entries[i].is_directory && device_saves_is_save(entries[i].name.c_str(), game, nullptr))
        {
            return true;
        }
    }
    return false;
}

void device_saves_places(const char* own, const char* core, const char* folder, const char* game,
                         std::vector<std::string>* places)
{
    std::string candidates[5] = {own, core, folder, "", std::string(core) + "/" + game};
    places->clear();
    for (size_t i = 0; i < 5; i++)
    {
        if (std::find(places->begin(), places->end(), candidates[i]) == places->end())
        {
            places->push_back(candidates[i]);
        }
    }
}

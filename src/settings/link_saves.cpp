// Where a link cable console keeps its save (link_saves.h).

#include "link_saves.h"

#include <algorithm>

#include "device_saves.h"
#include "host_fs.h"
#include "host_log.h"

std::string link_saves_own_directory(const char* directory, uint32_t console)
{
    std::string own = directory;
    if (!own.empty())
    {
        own += "/";
    }
    return own + "console " + std::to_string(console);
}

std::string link_saves_name(const std::string* folder, const char* game)
{
    std::string name = *folder + "/" + game;
    for (size_t i = 0; i < name.size(); i++)
    {
        if (name[i] >= 'A' && name[i] <= 'Z')
        {
            name[i] = static_cast<char>(name[i] - 'A' + 'a');
        }
    }
    return name;
}

LinkSaves link_saves_choose(const std::string* folder, const char* game, uint32_t console, const std::vector<std::string>* taken)
{
    LinkSaves saves;
    saves.normal = std::find(taken->begin(), taken->end(), link_saves_name(folder, game)) == taken->end();
    saves.folder = saves.normal ? *folder : link_saves_own_directory(folder->c_str(), console);
    return saves;
}

std::string link_saves_copy_path(uint32_t console, const std::string* path)
{
    size_t slash = path->find_last_of("/\\");
    if (slash == std::string::npos)
    {
        return "";
    }
    return link_saves_own_directory(path->substr(0, slash).c_str(), console) + path->substr(slash);
}

bool link_saves_copy_file(const char* from, const char* to)
{
    // (Not host_fs_copy: it keeps a file that is there already.)
    uint8_t* data = nullptr;
    size_t size = 0;
    if (!host_fs_read_file(from, &data, &size))
    {
        return false;
    }
    bool written = host_fs_write_file(to, data, size);
    delete[] data;
    return written;
}

// The folder that has its old save ("": none).
static std::string old_folder(const char* saves_directory, uint32_t console, const char* core, const char* game)
{
    std::string by_console = link_saves_own_directory(saves_directory, console);
    std::string by_core = by_console + "/" + core;
    if (device_saves_has_any(by_core.c_str(), game))
    {
        return by_core;
    }
    return device_saves_has_any(by_console.c_str(), game) ? by_console : "";
}

bool link_saves_has_old(const char* saves_directory, uint32_t console, const char* core, const char* game)
{
    return !old_folder(saves_directory, console, core, game).empty();
}

bool link_saves_bring(const char* saves_directory, uint32_t console, const char* core, const std::string* folder, const char* game)
{
    std::string to = std::string(saves_directory) + "/" + *folder;
    std::string from = old_folder(saves_directory, console, core, game);
    if (from.empty() || device_saves_has_any(to.c_str(), game))
    {
        return true;
    }
    std::vector<HostFsEntry> entries;
    bool copied = host_fs_list_directory(from.c_str(), &entries);
    std::vector<std::string> made;
    for (size_t i = 0; i < entries.size() && copied; i++)
    {
        const HostFsEntry* entry = &entries[i];
        if (entry->is_directory || !device_saves_is_save(entry->name.c_str(), game, nullptr))
        {
            continue;
        }
        made.push_back(to + "/" + entry->name);
        copied = link_saves_copy_file((from + "/" + entry->name).c_str(), made.back().c_str());
    }
    for (size_t i = 0; i < made.size() && !copied; i++)
    {
        host_fs_remove_file(made[i].c_str());   // (there was none of this game there)
    }
    host_log(copied ? LogLevel::info : LogLevel::warning, "Link console %u: its save %s from %s to %s", console,
             copied ? "was copied" : "could NOT be copied", from.c_str(), to.c_str());
    return copied;
}

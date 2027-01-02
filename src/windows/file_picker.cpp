#include "file_picker.h"
#include "bytes_text.h"
#include "device_address.h"
#include "file_name_filter.h"

#include <algorithm>   // std::sort (the names)
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL.h>

#include "content_archive.h"
#include "host_fs.h"

#include "app_paths.h"

#include "load_game_page.h"
#include "load_game_rules.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // the rows' symbols
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// The list of devices, as a folder (device_address.h: an address without its key).
static const char* const DEVICE_LIST = "device:";

// --- Folder paths -----------------------------------------------------------

// archive_split_path (the text: ".zip#" / ".7z#") and the archive part is a
// real file: a folder that happens to be named "pack.zip#old" is a folder.
// (On another device the text has to do: nothing is asked here.)
static bool split_archive_path(const char* path, std::string* archive, std::string* folder)
{
    if (!archive_split_path(path, archive, folder))
    {
        return false;
    }
    if (device_address_is(archive->c_str()))
    {
        return true;
    }
    SDL_PathInfo info = {};
    return SDL_GetPathInfo(archive->c_str(), &info) && info.type == SDL_PATHTYPE_FILE;
}

// "a.7z#" (an archive's top folder) takes names right after the '#'.
static bool join_path(const char* directory, const char* name, char* out, size_t out_size)
{
    size_t length = std::strlen(directory);
    std::string archive;
    std::string folder;
    bool archive_top = split_archive_path(directory, &archive, &folder) && folder.empty();
    bool has_separator = archive_top || (length > 0 && (directory[length - 1] == '/' || directory[length - 1] == '\\'));
    int written = std::snprintf(out, out_size, "%s%s%s", directory, has_separator ? "" : "/", name);
    return written > 0 && static_cast<size_t>(written) < out_size;
}

static bool is_separator(char c)
{
    return c == '/' || c == '\\';
}

// "/a/b/c" -> "/a/b", "/a" -> "/". Stays "/" at the root.
// Windows drives: "C:/a" -> "C:/" (not "C:", which means the drive's current
// folder), and it stays at "C:/".
// Archives: "/r/a.7z#d/e" -> "/r/a.7z#d" -> "/r/a.7z#" -> "/r".
static void go_to_parent(char* directory)
{
    std::string archive;
    std::string folder;
    if (split_archive_path(directory, &archive, &folder))
    {
        // Either way the result is shorter than `directory`: copied in place.
        if (!folder.empty())
        {
            size_t slash = folder.rfind('/');
            std::string parent = archive + "#" + (slash == std::string::npos ? std::string() : folder.substr(0, slash));
            std::memcpy(directory, parent.c_str(), parent.size() + 1);
            return;
        }
        std::memcpy(directory, archive.c_str(), archive.size() + 1);   // then its folder's parent, below
    }
    size_t length = std::strlen(directory);
    bool drive = length >= 2 && directory[1] == ':' &&
                 ((directory[0] >= 'A' && directory[0] <= 'Z') || (directory[0] >= 'a' && directory[0] <= 'z'));
    if (drive)
    {
        size_t last_separator = 0;
        for (size_t i = 2; i + 1 < length; i++)   // a trailing separator doesn't count
        {
            if (is_separator(directory[i]))
            {
                last_separator = i;
            }
        }
        if (last_separator <= 2)
        {
            directory[2] = '/';   // the drive's root
            directory[3] = '\0';
            return;
        }
    }
    // Ignore trailing separators ("/a/b/" is "/a/b").
    while (length > 1 && is_separator(directory[length - 1]))
    {
        length--;
    }
    // Find the separator before the last component.
    size_t last = length;
    while (last > 0 && !is_separator(directory[last - 1]))
    {
        last--;
    }
    if (last <= 1)
    {
        std::snprintf(directory, 2, "/");   // the parent is the root
        return;
    }
    directory[last - 1] = '\0';
}

// The folder shown, with forward slashes so the files picked from it don't mix separators.
static void set_directory(FilePicker* picker, const char* directory)
{
    std::snprintf(picker->directory, sizeof(picker->directory), "%s", directory);
    host_fs_forward_slashes(picker->directory);
}

static void go_home(FilePicker* picker)
{
    const char* home = app_paths_home_folder();   // /sdcard on Android
    set_directory(picker, home != nullptr ? home : "/");
}

// The first game folder that exists, else the home folder.
static void go_to_first_game_folder(FilePicker* picker)
{
    go_home(picker);
    for (size_t i = 0; i < picker->game_folders.size(); i++)
    {
        if (host_fs_is_directory(picker->game_folders[i].c_str()))
        {
            std::snprintf(picker->directory, sizeof(picker->directory), "%s", picker->game_folders[i].c_str());
            return;
        }
    }
}

// The folder picked (`directory`): listed next frame.
static void go_to(FilePicker* picker, const char* directory)
{
    std::snprintf(picker->directory, sizeof(picker->directory), "%s", directory);
    picker->listing_stale = true;
}

// Another device wasn't reached: the list is its games in the cache.
static bool lists_cached(const FilePicker* picker)
{
    return picker->remote.state == FilePickerRemoteState::away || picker->remote.state == FilePickerRemoteState::busy;
}

// On another device with nothing above but the devices: its game folders, or,
// while it can't be reached, the one list of its games.
static bool device_top(const FilePicker* picker)
{
    std::string archive;
    std::string folder;
    return std::strchr(picker->directory, '/') == nullptr ||
           (lists_cached(picker) && !split_archive_path(picker->directory, &archive, &folder));
}

// On another device: up to its game folders, then to the devices ("device:";
// on a page those are in FOLDER's list, as the other places).
static bool go_up_on_device(FilePicker* picker)
{
    if (!device_top(picker))
    {
        char parent[LIBRETRO_PATH_MAX] = {};
        std::snprintf(parent, sizeof(parent), "%s", picker->directory);
        go_to_parent(parent);
        go_to(picker, parent);
        return true;
    }
    if (picker->on_page || std::strcmp(picker->directory, DEVICE_LIST) == 0)
    {
        return false;
    }
    go_to(picker, DEVICE_LIST);
    return true;
}

// Up one folder. False (and it stays) at the top, or where the folder above
// can't be read: on Android those above the shared storage, which showed as
// empty with no way to tell why.
static bool go_up(FilePicker* picker)
{
    if (device_address_is(picker->directory))
    {
        return go_up_on_device(picker);
    }
    char parent[LIBRETRO_PATH_MAX] = {};
    std::snprintf(parent, sizeof(parent), "%s", picker->directory);
    go_to_parent(parent);
    if (std::strcmp(parent, picker->directory) == 0)
    {
        return false;
    }
    std::string archive;
    std::string folder;
    if (!split_archive_path(parent, &archive, &folder) && host_fs_access(parent) != HostFsAccess::readable)
    {
        return false;
    }
    go_to(picker, parent);
    return true;
}

// Nothing selected, no archive open, the listing read again next frame.
static void reset_listing(FilePicker* picker)
{
    picker->listing_stale = true;
    picker->selected_file = -1;
    picker->archive_path.clear();
    picker->archive_entries.clear();
}

static void peek_selected(FilePicker* picker, const CoreCatalog* catalog);

// --- State: listing the folder ----------------------------------------------

// Names in order, case-insensitive (std::sort's comparison).
static bool name_before(const std::string& a, const std::string& b)
{
    return SDL_strcasecmp(a.c_str(), b.c_str()) < 0;
}

static void sort_names(std::vector<std::string>* names)
{
    std::sort(names->begin(), names->end(), name_before);
}

static const LibretroCoreInfo* selected_core(const FilePicker* picker, const CoreCatalog* catalog)
{
    if (picker->core_index < 0 || picker->core_index >= catalog->count)
    {
        return nullptr;
    }
    return &catalog->entries[picker->core_index].info;
}

// The first core that loads games (the catalog lists usable cores first); -1: none.
static int32_t first_core(const CoreCatalog* catalog)
{
    for (int32_t i = 0; i < catalog->count; i++)
    {
        if (load_game_loads_games(&catalog->entries[i].info))
        {
            return i;
        }
    }
    return -1;
}

static void add_folder(FilePicker* picker, const char* name)
{
    if (std::strlen(name) < FILE_PICKER_NAME_MAX)
    {
        picker->folders.push_back(name);
    }
}

static void add_file(FilePicker* picker, const char* name)
{
    if (std::strlen(name) < FILE_PICKER_NAME_MAX)
    {
        picker->files.push_back(name);
    }
}

// Archives list folders once per file inside them ("d/a", "d/b"): added once.
static void add_folder_once(FilePicker* picker, const char* name)
{
    // The entries of one folder come together: the last folder added is
    // nearly always the match, so the full search below is the fallback.
    if (!picker->folders.empty() && picker->folders.back() == name)
    {
        return;
    }
    for (size_t i = 0; i < picker->folders.size(); i++)
    {
        if (picker->folders[i] == name)
        {
            return;
        }
    }
    add_folder(picker, name);
}

// The archive's listing, unless it's the one already read.
static void read_archive(FilePicker* picker, const std::string* archive)
{
    if (picker->archive_path != *archive)
    {
        const char* file = device_address_is(archive->c_str()) ? picker->remote.archive_file.c_str() : archive->c_str();
        picker->archive_readable = archive_list(file, &picker->archive_entries);   // failure: logged
        picker->archive_path = *archive;
    }
}

// Whether LOAD GAME lists a file, in a folder or inside an archive: on a page
// with no core locked, what some core opens; else only what the chosen core
// says it loads (its own extension list). SHOW ALL FILES: everything.
static bool listed_game(const FilePicker* picker, const CoreCatalog* catalog, const LibretroCoreInfo* core, const char* name)
{
    if (picker->show_all)
    {
        return true;
    }
    if (picker->on_page && !picker->core_locked)
    {
        return load_game_opens(catalog, name);
    }
    return core == nullptr || libretro_core_info_accepts(core, name);
}

// The folder `folder` ("" = the top) inside the archive: its subfolders and
// the files the core can load.
static void list_archive(FilePicker* picker, const CoreCatalog* catalog, const LibretroCoreInfo* core,
                         const std::string* archive, const std::string* folder)
{
    read_archive(picker, archive);
    std::string prefix = folder->empty() ? std::string() : *folder + "/";
    for (size_t i = 0; i < picker->archive_entries.size(); i++)
    {
        const ArchiveEntry* entry = &picker->archive_entries[i];
        if (entry->name.size() <= prefix.size() || entry->name.compare(0, prefix.size(), prefix) != 0)
        {
            continue;   // not inside this folder (or the folder itself)
        }
        std::string rest = entry->name.substr(prefix.size());
        size_t slash = rest.find('/');
        std::string first = slash == std::string::npos ? rest : rest.substr(0, slash);
        if (first.empty())
        {
            continue;   // a name starting with '/': no folder to list it in
        }
        if (content_archive_hidden_name(first.c_str()))
        {
            continue;
        }
        if (slash != std::string::npos || entry->is_directory)
        {
            add_folder_once(picker, first.c_str());
        }
        else if (listed_game(picker, catalog, core, rest.c_str()))
        {
            add_file(picker, rest.c_str());
        }
    }
}

// A shader preset: "*<extension>" (".slangp" / ".glpreset"), any case.
static bool is_shader_preset(const char* name, const char* extension)
{
    size_t length = std::strlen(name);
    size_t extension_length = std::strlen(extension);
    return length > extension_length && SDL_strcasecmp(name + length - extension_length, extension) == 0;
}

// Whether a file goes in the list.
static bool listed_file(const FilePicker* picker, const CoreCatalog* catalog, const LibretroCoreInfo* core, const char* name)
{
    if (picker->mode == FilePickerMode::folder)
    {
        return false;   // folders only
    }
    if (picker->mode == FilePickerMode::shader_preset)
    {
        return is_shader_preset(name, picker->shader_extension);
    }
    // Every archive too: what's inside is only known later.
    return listed_game(picker, catalog, core, name) || archive_format(name) != ArchiveFormat::none;
}

std::string file_picker_row_name(const char* name, bool folder)
{
    const char* symbol = folder ? PIXEL_FONT_UTF8_FOLDER
                         : archive_format(name) != ArchiveFormat::none ? PIXEL_FONT_UTF8_ARCHIVE : PIXEL_FONT_UTF8_FILE;
    return std::string(symbol) + " " + name;
}

// The rows listed: the names that match FILTER. A selected file it hides
// is let go (LOAD mustn't start what isn't shown).
static void apply_filter(FilePicker* picker)
{
    std::snprintf(picker->filter_listed, sizeof(picker->filter_listed), "%s", picker->filter);
    picker->shown_folders.clear();
    picker->shown_files.clear();
    for (size_t i = 0; i < picker->folders.size(); i++)
    {
        if (file_name_matches(picker->folders[i].c_str(), picker->filter))
        {
            picker->shown_folders.push_back(static_cast<uint32_t>(i));
        }
    }
    bool selected_shown = false;
    for (size_t i = 0; i < picker->files.size(); i++)
    {
        if (file_name_matches(picker->files[i].c_str(), picker->filter))
        {
            picker->shown_files.push_back(static_cast<uint32_t>(i));
            selected_shown = selected_shown || static_cast<int32_t>(i) == picker->selected_file;
        }
    }
    if (!selected_shown)
    {
        picker->selected_file = -1;
    }
}

static bool remote_before(const FilePickerRemoteFile& a, const FilePickerRemoteFile& b)
{
    return name_before(a.name, b.name);
}

// Is the archive of another device here, to be read?
static bool archive_is_here(const FilePicker* picker, const std::string* archive)
{
    return !device_address_is(archive->c_str()) ||
           (picker->remote.archive == *archive && !picker->remote.archive_file.empty());
}

// A folder of another device: what the app was told of it, or it's asked for.
static void list_device(FilePicker* picker, const CoreCatalog* catalog, const LibretroCoreInfo* core)
{
    FilePickerRemote* remote = &picker->remote;
    if (std::strcmp(picker->directory, DEVICE_LIST) == 0)
    {
        remote->state = FilePickerRemoteState::none;
        remote->folder.clear();
        for (size_t i = 0; i < remote->devices.size(); i++)
        {
            picker->folders.push_back(remote->devices[i].name);   // in the devices' order: a row is its device
        }
        return;
    }
    if (remote->folder != picker->directory)
    {
        remote->folder = picker->directory;
        remote->state = FilePickerRemoteState::asking;
        remote->entries.clear();
    }
    for (size_t i = 0; i < remote->entries.size(); i++)
    {
        const FilePickerRemoteFile* entry = &remote->entries[i];
        if (entry->name.empty() || entry->name[0] == '.' || entry->name.size() >= FILE_PICKER_NAME_MAX)
        {
            continue;
        }
        if (entry->folder)
        {
            add_folder(picker, entry->name.c_str());
        }
        else if (listed_file(picker, catalog, core, entry->name.c_str()))
        {
            remote->files.push_back(*entry);
        }
    }
    sort_names(&picker->folders);
    std::sort(remote->files.begin(), remote->files.end(), remote_before);
    for (size_t i = 0; i < remote->files.size(); i++)
    {
        picker->files.push_back(remote->files[i].name);
    }
}

static void list_folder(FilePicker* picker, const CoreCatalog* catalog)
{
    // Another folder: FILTER starts empty there.
    if (std::strcmp(picker->filter_folder, picker->directory) != 0)
    {
        picker->filter[0] = '\0';
        picker->page_scroll = 0.0f;
        picker->list_from_top = true;
        picker->columns = TouchColumns{};
        picker->columns.focus_list = picker->on_page && !picker->page_opened;   // its first row (a list that comes up focuses its own)
        std::snprintf(picker->filter_folder, sizeof(picker->filter_folder), "%s", picker->directory);
    }
    picker->folders.clear();
    picker->files.clear();
    picker->remote.files.clear();
    picker->selected_file = -1;
    picker->listing_stale = false;

    const LibretroCoreInfo* core = selected_core(picker, catalog);
    std::string archive;
    std::string folder;
    if (split_archive_path(picker->directory, &archive, &folder))
    {
        if (!archive_is_here(picker, &archive))
        {
            picker->remote.wanted_archive = archive;   // the last game was inside it: LOAD GAME opens there
            return;
        }
        list_archive(picker, catalog, core, &archive, &folder);
        sort_names(&picker->folders);
        sort_names(&picker->files);
        return;
    }

    if (device_address_is(picker->directory))
    {
        list_device(picker, catalog, core);
        return;
    }

    // One listing with the types in it (host_fs_list_entries): no question
    // per file, which on a network share (a NAS) is a round trip each.
    std::vector<HostFsEntry> entries;
    host_fs_list_entries(picker->directory, &entries);   // (a failure is logged: an empty list)
    for (size_t i = 0; i < entries.size(); i++)
    {
        const char* name = entries[i].name.c_str();
        if (name[0] == '.' || entries[i].name.size() >= FILE_PICKER_NAME_MAX)
        {
            continue;   // hidden files and folders, and names we can't hold
        }
        if (entries[i].is_directory)
        {
            add_folder(picker, name);
        }
        else if (listed_file(picker, catalog, core, name))
        {
            add_file(picker, name);
        }
    }
    sort_names(&picker->folders);
    sort_names(&picker->files);
}

// The length of a folder's path without the separators at its end ("/" keeps its own).
static size_t length_without_separators(const char* text, size_t length)
{
    while (length > 1 && is_separator(text[length - 1]))
    {
        length--;
    }
    return length;
}

// Is `directory` `folder` or inside it ("/roms" holds "/roms/snes" and
// "/roms/a.7z#x", not "/roms2")? Forward slashes on both.
static bool folder_holds(const std::string* folder, const char* directory)
{
    size_t length = length_without_separators(folder->c_str(), folder->size());
    if (std::strncmp(directory, folder->c_str(), length) != 0)
    {
        return false;
    }
    char next = directory[length];
    return next == '\0' || next == '/' || (length > 0 && (*folder)[length - 1] == '/');
}

// The game folder `directory` is in (the longest, if they nest); -1: none.
static int32_t holding_game_folder(const FilePicker* picker)
{
    int32_t best = -1;
    for (size_t i = 0; i < picker->game_folders.size(); i++)
    {
        if (folder_holds(&picker->game_folders[i], picker->directory) &&
            (best < 0 || picker->game_folders[i].size() > picker->game_folders[static_cast<size_t>(best)].size()))
        {
            best = static_cast<int32_t>(i);
        }
    }
    return best;
}

std::string file_picker_row_detail(const FilePicker* picker, uint32_t file, const Localization* strings)
{
    if (file >= picker->remote.files.size())
    {
        return "";
    }
    const FilePickerRemoteFile* entry = &picker->remote.files[file];
    char size[32] = {};
    bytes_text(entry->size, size, sizeof(size));
    return entry->cached ? std::string(size) + " · " + piccolo_text(strings, Str::picker_in_cache) : std::string(size);
}

Str file_picker_empty_text(const FilePicker* picker)
{
    if (!picker->folders.empty() || !picker->files.empty())
    {
        return Str::picker_no_match;   // FILTER hides them
    }
    if (device_address_is(picker->directory) && lists_cached(picker))
    {
        return Str::picker_no_cached;
    }
    // With a core chosen, the files are the ones it takes (on a page the core is asked after the file).
    bool by_core = picker->mode == FilePickerMode::game && !picker->show_all && picker->core_index >= 0 &&
                   (!picker->on_page || picker->core_locked);
    return by_core ? Str::picker_no_compatible : Str::picker_no_files;
}

bool file_picker_shows_filter(const FilePicker* picker)
{
    return picker->open && picker->mode != FilePickerMode::start_core && (!picker->on_page || picker->page == FilePickerPage::files);
}

// What tells the selected file from the others of its folder ("": none, or
// another folder was opened since). On another device the address: its games in
// the cache come from several folders.
static std::string selected_name(const FilePicker* picker)
{
    size_t selected = static_cast<size_t>(picker->selected_file);
    if (picker->selected_file < 0 || selected >= picker->files.size() || std::strcmp(picker->filter_folder, picker->directory) != 0)
    {
        return "";
    }
    return selected < picker->remote.files.size() ? picker->remote.files[selected].address : picker->files[selected];
}

static void select_again(FilePicker* picker, const CoreCatalog* catalog, const std::string* name)
{
    for (size_t i = 0; !name->empty() && i < picker->files.size(); i++)
    {
        if (*name == (i < picker->remote.files.size() ? picker->remote.files[i].address : picker->files[i]))
        {
            picker->selected_file = static_cast<int32_t>(i);
            peek_selected(picker, catalog);   // (the cores may be others)
            return;
        }
    }
}

// Every frame before the state: the folder's contents again when the
// folder, the core, "show all" or the cores installed changed.
void file_picker_update(FilePicker* picker, const CoreCatalog* catalog)
{
    if (picker->mode == FilePickerMode::start_core)
    {
        return;   // no folder to list
    }
    // A page asking for the core still needs the file picked: the files are
    // listed again once they show.
    bool asks_core = picker->on_page && picker->page == FilePickerPage::cores;
    if (picker->open && picker->listing_stale && !asks_core)
    {
        std::string selected = selected_name(picker);
        list_folder(picker, catalog);
        select_again(picker, catalog, &selected);
        apply_filter(picker);
    }
    else if (picker->open && std::strcmp(picker->filter, picker->filter_listed) != 0)
    {
        apply_filter(picker);
    }
}

// --- State: what the window shows -------------------------------------------

// A folder as the player reads it: an archive's "a.zip#d" as "a.zip/d" (its
// top, "a.zip#", as "a.zip"), with no separator at the end.
static void shown_path(const char* directory, char* out, size_t size)
{
    std::string archive;
    std::string folder;
    if (split_archive_path(directory, &archive, &folder))
    {
        std::snprintf(out, size, "%s%s%s", archive.c_str(), folder.empty() ? "" : "/", folder.c_str());
    }
    else
    {
        std::snprintf(out, size, "%s", directory);
    }
    out[length_without_separators(out, std::strlen(out))] = '\0';
}

// The device whose folder is shown (nullptr: none, or the list of devices).
static const FilePickerDevice* device_shown(const FilePicker* picker)
{
    for (size_t i = 0; i < picker->remote.devices.size(); i++)
    {
        const std::string* address = &picker->remote.devices[i].address;
        if (std::strncmp(picker->directory, address->c_str(), address->size()) == 0)
        {
            return &picker->remote.devices[i];
        }
    }
    return nullptr;
}

// FOLDER's text: the game folder we're in (the longest, if they nest),
// else HOME when we're right there, else where we are (in `shown`).
static const char* folder_preview(const FilePicker* picker, const Localization* strings, char* shown, size_t shown_size)
{
    if (device_address_is(picker->directory))
    {
        const FilePickerDevice* device = device_shown(picker);
        if (device == nullptr)
        {
            return piccolo_text(strings, Str::picker_other_devices);
        }
        // "Living room/ROMS/gba"
        char path[LIBRETRO_PATH_MAX] = {};
        shown_path(picker->directory, path, sizeof(path));
        std::snprintf(shown, shown_size, "%s%s", device->name.c_str(), path + device->address.size());
        return shown;
    }
    int32_t best = holding_game_folder(picker);
    if (best >= 0)
    {
        return picker->game_folders[static_cast<size_t>(best)].c_str();
    }
    const char* home = app_paths_home_folder();   // /sdcard on Android
    if (home != nullptr)
    {
        char home_path[LIBRETRO_PATH_MAX] = {};
        std::snprintf(home_path, sizeof(home_path), "%s", home);
        host_fs_forward_slashes(home_path);
        std::string home_folder = home_path;
        // Both without trailing separators: SDL_GetUserFolder ends the home
        // with one, so a bare length check took a one-character subfolder for it.
        size_t home_length = length_without_separators(home_folder.c_str(), home_folder.size());
        size_t directory_length = length_without_separators(picker->directory, std::strlen(picker->directory));
        if (folder_holds(&home_folder, picker->directory) && directory_length == home_length)
        {
            return piccolo_text(strings, Str::picker_home);   // the home folder itself (with or without its trailing '/')
        }
    }
    shown_path(picker->directory, shown, shown_size);
    return shown;
}

// Where we are below FOLDER's folder ("" right there, or when FOLDER already
// says it): FOLDER has the rest of the path (T49).
static void where_below(const FilePicker* picker, char* out, size_t size)
{
    out[0] = '\0';
    int32_t holding = holding_game_folder(picker);
    if (holding < 0)
    {
        return;   // FOLDER is HOME
    }
    char shown[LIBRETRO_PATH_MAX] = {};
    shown_path(picker->directory, shown, sizeof(shown));
    const std::string* base = &picker->game_folders[static_cast<size_t>(holding)];
    size_t length = length_without_separators(base->c_str(), base->size());
    if (length == 0 || std::strlen(shown) <= length || std::strncmp(shown, base->c_str(), length) != 0)
    {
        return;   // ... or the folder itself
    }
    std::snprintf(out, size, "%s", shown + length + (is_separator(shown[length]) ? 1 : 0));
}

// The selected file, if it's an archive in a real folder (archives inside
// archives are plain files: they aren't browsed). Only in LOAD GAME.
static bool selected_archive(const FilePicker* picker)
{
    std::string archive;
    std::string folder;
    return picker->mode == FilePickerMode::game && picker->selected_file >= 0 &&
           archive_format(picker->files[static_cast<size_t>(picker->selected_file)].c_str()) != ArchiveFormat::none &&
           !split_archive_path(picker->directory, &archive, &folder);
}

// The line under the list on another device. False: it says what it says here
// (an archive whose copy is here).
static bool where_on_device(const FilePicker* picker, const Localization* strings, char* where, size_t size)
{
    std::string archive;
    std::string folder;
    if (!device_address_is(picker->directory) || split_archive_path(picker->directory, &archive, &folder))
    {
        return false;
    }
    const FilePickerDevice* device = device_shown(picker);
    const char* name = device != nullptr ? device->name.c_str() : "";
    if (picker->selected_file >= 0)
    {
        bool is_archive = selected_archive(picker);
        if (is_archive && archive_is_here(picker, &picker->remote.files[static_cast<size_t>(picker->selected_file)].address))
        {
            return false;
        }
        std::snprintf(where, size, "%s", piccolo_text(strings, is_archive ? Str::picker_remote_archive : Str::picker_remote_game));
        return true;
    }
    if (device == nullptr)
    {
        std::snprintf(where, size, "%s", piccolo_text(strings, Str::picker_pick_device));
        return true;
    }
    switch (picker->remote.state)
    {
        case FilePickerRemoteState::none:
        case FilePickerRemoteState::asking:
            std::snprintf(where, size, piccolo_text(strings, Str::device_connecting), name);
            break;
        case FilePickerRemoteState::listed:
            std::snprintf(where, size, "%s",
                          std::strchr(picker->directory, '/') == nullptr ? piccolo_text(strings, Str::picker_pick_folder) : "");
            break;
        case FilePickerRemoteState::away:
            std::snprintf(where, size, piccolo_text(strings, Str::picker_offline), name);
            break;
        case FilePickerRemoteState::busy:
            std::snprintf(where, size, piccolo_text(strings, Str::picker_busy), name);
            break;
        case FilePickerRemoteState::refused:
            std::snprintf(where, size, piccolo_text(strings, Str::device_not_allowed), name);
            break;
        case FilePickerRemoteState::not_found:
            std::snprintf(where, size, "%s", piccolo_text(strings, Str::picker_folder_gone));
            break;
    }
    return true;
}

// The line under the list: where we are, or what LOAD does with the
// selected archive.
static void where_text(const FilePicker* picker, const LibretroCoreInfo* core, const Localization* strings, char* where,
                       size_t where_size)
{
    if (where_on_device(picker, strings, where, where_size))
    {
        return;
    }
    if (selected_archive(picker))
    {
        const char* name = picker->files[static_cast<size_t>(picker->selected_file)].c_str();
        if (content_archive_core_takes_whole(core, name))
        {
            std::snprintf(where, where_size, "%s: %s", name, piccolo_text(strings, Str::picker_peek_whole));
        }
        else if (!picker->archive_readable)
        {
            std::snprintf(where, where_size, "%s: %s", name, piccolo_text(strings, Str::picker_peek_unreadable));
        }
        // On a page LOAD asks for the core; locked (a link console's LOAD
        // GAME) the core is set, so the line says what it loads, as off a page.
        else if (picker->peek_loadable > 1 && picker->on_page && !picker->core_locked)
        {
            std::snprintf(where, where_size, "%s", name);   // LOAD asks: a core that takes archives, or BROWSE ARCHIVE
        }
        else if (picker->peek_loadable == 1 && picker->on_page && !picker->core_locked)
        {
            std::snprintf(where, where_size, "%s: %s", name, picker->peek_single.c_str());   // (LOAD asks for the core)
        }
        else if (picker->peek_loadable == 1)
        {
            std::snprintf(where, where_size, "%s: %s %s", name, piccolo_text(strings, Str::picker_peek_loads),
                          picker->peek_single.c_str());
        }
        else if (picker->peek_loadable == 0)
        {
            std::snprintf(where, where_size, "%s: %s", name, piccolo_text(strings, Str::picker_peek_none));
        }
        else
        {
            std::snprintf(where, where_size, "%s: %s %d", name, piccolo_text(strings, Str::picker_peek_folder),
                          static_cast<int>(picker->peek_loadable));
        }
    }
    else if (picker->on_page && picker->selected_file >= 0)
    {
        std::snprintf(where, where_size, "%s", picker->files[static_cast<size_t>(picker->selected_file)].c_str());   // whole: its row may cut it
    }
    else
    {
        where_below(picker, where, where_size);
    }
}

void file_picker_state(FilePickerState* state, const FilePicker* picker, const CoreCatalog* catalog,
                       const Localization* strings)
{
    state->strings = strings;
    state->catalog = catalog;
    if (!picker->open)
    {
        return;   // nothing draws a closed picker: no work (and no stat) per frame
    }
    const LibretroCoreInfo* core = selected_core(picker, catalog);
    std::snprintf(state->core_preview, sizeof(state->core_preview), "%s %s",
                  core != nullptr ? core->name : piccolo_text(strings, Str::picker_no_cores), core != nullptr ? core->version : "");
    state->folder_preview = folder_preview(picker, strings, state->folder_text, sizeof(state->folder_text));
    state->selected_archive = selected_archive(picker);
    if (picker->on_page && picker->mode == FilePickerMode::game)
    {
        state->standalone = load_game_any_standalone(catalog) && !picker->core_locked;
    }
    where_text(picker, core, strings, state->where, sizeof(state->where));
    bool asking = device_address_is(picker->directory) && picker->remote.state == FilePickerRemoteState::asking;
    state->empty = asking ? "" : piccolo_text(strings, file_picker_empty_text(picker));   // (the line says it connects)
}

// --- Drawing ----------------------------------------------------------------

// CHOOSE FOLDER's bottom row: USE THIS FOLDER (the folder shown) at the right.
static void draw_folder_buttons(const Localization* strings, FilePickerAction* action)
{
    RetroUiEndButton use = {};
    use.id = "use_folder";
    use.label = piccolo_text(strings, Str::picker_use_folder);
    if (retro_ui_end_buttons(&use, 1, false) == 0)
    {
        action->press = FilePickerPress::use_folder;
    }
}

// The shader picker's bottom row: NONE and USE at the right.
static void draw_shader_buttons(const FilePicker* picker, const Localization* strings, FilePickerAction* action)
{
    RetroUiEndButton buttons[2] = {};
    buttons[0].id = "none";
    buttons[0].label = piccolo_text(strings, Str::shader_preset_none);
    buttons[1].id = "use";
    buttons[1].label = piccolo_text(strings, Str::shader_picker_use);
    buttons[1].enabled = picker->selected_file >= 0;
    int32_t pressed = retro_ui_end_buttons(buttons, 2, false);
    if (pressed == 0)
    {
        action->press = FilePickerPress::shader_none;
    }
    else if (pressed == 1)
    {
        action->press = FilePickerPress::shader_use;
    }
}

// LOAD GAME's bottom row: SHOW ALL FILES, then BROWSE and LOAD at the right.
// (No START WITHOUT GAME: GAME > START CORE starts a core alone.)
static void draw_game_buttons(FilePicker* picker, const FilePickerState* state, FilePickerAction* action)
{
    const Localization* strings = state->strings;
    // (SHOW ALL FILES is the picker's own switch: apply lists the folder again.)
    if (retro_ui_check("show_all", piccolo_text(strings, Str::picker_show_all), &picker->show_all))
    {
        action->press = FilePickerPress::show_all;
    }
    RetroUiEndButton buttons[2] = {};
    // BROWSE: the selected archive as a folder, whatever the core.
    buttons[0].id = "browse";
    buttons[0].label = piccolo_text(strings, Str::picker_browse);
    buttons[0].enabled = state->selected_archive;
    buttons[1].id = "load";
    buttons[1].label = piccolo_text(strings, Str::picker_load);
    buttons[1].enabled = picker->selected_file >= 0;
    int32_t pressed = retro_ui_end_buttons(buttons, 2, true);
    if (pressed == 0)
    {
        action->press = FilePickerPress::browse;
    }
    else if (pressed == 1)
    {
        action->press = FilePickerPress::load;
    }
}

// START CORE: STANDALONE CORES in a list, START at the bottom right.
static void draw_start_core(const FilePicker* picker, const FilePickerState* state, FilePickerAction* action)
{
    const Localization* strings = state->strings;
    const CoreCatalog* catalog = state->catalog;
    retro_ui_begin_list("cores", 0.0f, retro_ui_height_left() - retro_ui_line_step());
    for (size_t i = 0; i < picker->cores.size(); i++)
    {
        int32_t index = picker->cores[i];
        if (index < 0 || index >= catalog->count)
        {
            continue;
        }
        const LibretroCoreInfo* info = &catalog->entries[index].info;
        char label[LIBRETRO_INFO_TEXT_MAX * 2 + 8] = {};
        std::snprintf(label, sizeof(label), "%s %s", info->name, info->version);
        // The first click (or ACCEPT) selects; a second one, or a double click, starts it.
        bool selected = index == picker->core_index;
        RetroUiClick click = retro_ui_list_item_click(static_cast<uint32_t>(i), label, selected);
        if (click != RetroUiClick::none)
        {
            action->press = click == RetroUiClick::twice || selected ? FilePickerPress::start_alone : FilePickerPress::core;
            action->index = index;
        }
    }
    if (picker->cores.empty())
    {
        retro_ui_dim_text(piccolo_text(strings, Str::picker_no_cores), nullptr);
    }
    retro_ui_end_list();
    RetroUiEndButton start = {};
    start.id = "start";
    start.label = piccolo_text(strings, Str::picker_start);
    start.enabled = picker->core_index >= 0;
    if (retro_ui_end_buttons(&start, 1, false) == 0)
    {
        action->press = FilePickerPress::start_alone;
        action->index = picker->core_index;
    }
}

static void draw_folder_row(const FilePicker* picker, uint32_t folder, FilePickerAction* action)
{
    // One click opens it. The second one of a double click does nothing: it
    // falls on whatever the folder just opened shows there.
    std::string shown = file_picker_row_name(picker->folders[folder].c_str(), true);
    if (retro_ui_list_item_click(folder, shown.c_str(), false) == RetroUiClick::once)
    {
        action->press = FilePickerPress::open_folder;
        action->index = static_cast<int32_t>(folder);
    }
}

static void draw_file_row(const FilePicker* picker, const Localization* strings, uint32_t file, FilePickerAction* action)
{
    int32_t index = static_cast<int32_t>(file);
    bool selected = index == picker->selected_file;
    std::string shown = file_picker_row_name(picker->files[file].c_str(), false);
    std::string detail = file_picker_row_detail(picker, file, strings);
    RetroUiClick click = detail.empty() ? retro_ui_list_item_click(file, shown.c_str(), selected)
                                        : retro_ui_list_item_click_detail(file, shown.c_str(), selected, detail.c_str());
    if (click != RetroUiClick::none && !selected)
    {
        action->select_file = index;   // (a double click whose first one opened this folder only selects)
    }
    // (a second ACCEPT loads it too, as in START CORE; a second single click of the mouse does nothing)
    else if (click == RetroUiClick::twice)
    {
        action->press = FilePickerPress::load;
    }
}

// "..", the folders, then the files, those that match FILTER, in one list so
// the names have the whole width (Andrés, 2026-12-26; the folders had a list of
// their own at the right). Only the rows in view are drawn (thousands of files
// stay smooth; keyboard / gamepad navigation still reaches them all).
static void draw_list(FilePicker* picker, const FilePickerState* state, float height, FilePickerAction* action)
{
    bool from_top = picker->list_from_top;
    picker->list_from_top = false;
    if (from_top)
    {
        retro_ui_next_list_from_top();
    }
    retro_ui_begin_list("files", 0.0f, height);
    if (from_top && retro_ui_help_bar_on())
    {
        retro_ui_focus_next();   // the keys go on from the first row
    }
    retro_ui_push_id("parent");
    if (retro_ui_list_item(0, "..", false, nullptr))
    {
        action->press = FilePickerPress::parent;
    }
    retro_ui_pop_id();
    uint32_t folders = static_cast<uint32_t>(picker->shown_folders.size());
    uint32_t files = static_cast<uint32_t>(picker->shown_files.size());   // (CHOOSE FOLDER lists none)
    uint32_t first = 0;
    uint32_t end = 0;
    retro_ui_begin_clipped(folders + files);
    while (retro_ui_clipped_step(&first, &end))
    {
        for (uint32_t row = first; row < end; row++)
        {
            bool folder = row < folders;
            retro_ui_push_id(folder ? "folder" : "file");
            if (folder)
            {
                draw_folder_row(picker, picker->shown_folders[row], action);
            }
            else
            {
                draw_file_row(picker, state->strings, picker->shown_files[row - folders], action);
            }
            retro_ui_pop_id();
        }
    }
    if (folders + files == 0 && picker->mode != FilePickerMode::folder)
    {
        retro_ui_dim_text(state->empty, nullptr);
    }
    retro_ui_end_list();
}

void file_picker_draw(FilePicker* picker, const FilePickerState* state, RetroUiFont* pixel_font, int32_t scale,
                      FilePickerAction* action)
{
    if (!picker->open)
    {
        return;
    }
    if (picker->on_page)
    {
        load_game_page_draw(picker, state, pixel_font, scale, action);
        return;
    }
    const Localization* strings = state->strings;
    const CoreCatalog* catalog = state->catalog;

    float block = static_cast<float>(scale);

    retro_ui_push_theme(pixel_font, scale);
    // 400 x 250 retro pixels, but never bigger than the window.
    RetroUiWindow window = {};
    window.width = ui_toolkit_window_width(400.0f, scale);
    window.height = ui_toolkit_window_height(250.0f, scale);
    window.centered_on_open = true;

    bool choosing_folder = picker->mode == FilePickerMode::folder;
    bool shader = picker->mode == FilePickerMode::shader_preset;
    bool start_core = picker->mode == FilePickerMode::start_core;
    if (start_core)
    {
        // A list of cores needs less room than LOAD GAME's.
        window.id = "start_core";
        window.title = piccolo_text(strings, Str::picker_standalone);
        window.width = window.width < 240.0f * block ? window.width : 240.0f * block;
        window.height = window.height < 180.0f * block ? window.height : 180.0f * block;
    }
    else if (choosing_folder)
    {
        window.id = "choose_folder";
        window.title = piccolo_text(strings, Str::picker_folder_title);
    }
    else if (shader)
    {
        window.id = "shader_preset";
        window.title = piccolo_text(strings, Str::shader_picker_title);
    }
    else
    {
        window.id = "load_game";
        window.title = picker->title.empty() ? piccolo_text(strings, Str::picker_title) : picker->title.c_str();
    }
    bool closed = false;
    if (start_core)
    {
        if (retro_ui_window_begin(&window, scale, &closed))
        {
            draw_start_core(picker, state, action);
        }
        retro_ui_window_end();
        retro_ui_pop_theme();
        action->closed = closed;
        return;
    }
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        // FILTER on top, as a search is (not focused: T48), then the core: it
        // decides which files are shown. Neither the core nor the game
        // folders matter when picking a shader preset.
        bool core_row = !choosing_folder && !shader;
        const char* core_label = piccolo_text(strings, Str::picker_core);
        const char* folder_label = piccolo_text(strings, Str::picker_folder);
        const char* filter_label = piccolo_text(strings, Str::picker_filter);
        // One label column for FILTER, CORE and FOLDER, so the choices line up.
        float label_width = core_row ? retro_ui_text_width(core_label) : 0.0f;
        float folder_label_width = retro_ui_text_width(folder_label);
        float filter_label_width = retro_ui_text_width(filter_label);
        label_width = label_width > folder_label_width ? label_width : folder_label_width;
        label_width = (label_width > filter_label_width ? label_width : filter_label_width) + retro_ui_item_spacing();

        // FILTER: the list narrowed to the names with this text in them.
        RetroUiRow filter_row = {};
        filter_row.id = "filter";
        filter_row.marker_column = false;
        filter_row.label = filter_label;
        filter_row.label_width = label_width;
        retro_ui_row_begin(&filter_row);
        if (picker->focus_filter)
        {
            picker->focus_filter = false;
            retro_ui_focus_next();
        }
        RetroUiEditField filter_field = {};   // no hint inside it (Andrés, 2026-12-15)
        retro_ui_edit_field("field", picker->filter, sizeof(picker->filter), &filter_field);
        retro_ui_row_end(&filter_row);

        if (core_row)
        {
            RetroUiRow row = {};
            row.id = "core";
            row.marker_column = false;
            row.label = core_label;
            row.label_width = label_width;
            retro_ui_row_begin(&row);
            if (picker->core_locked)
            {
                retro_ui_label_colored(retro_ui_palette()->text_disabled, state->core_preview);   // read-only
            }
            else if (retro_ui_begin_choice("choice", state->core_preview))
            {
                for (int32_t i = 0; i < catalog->count; i++)
                {
                    const CoreCatalogEntry* entry = &catalog->entries[i];
                    if (!load_game_loads_games(&entry->info))
                    {
                        continue;   // (a standalone core: GAME > START CORE)
                    }
                    char label[LIBRETRO_INFO_TEXT_MAX * 2 + 8] = {};
                    std::snprintf(label, sizeof(label), "%s %s", entry->info.name, entry->info.version);
                    if (retro_ui_choice_item_repick(static_cast<uint32_t>(i), label, i == picker->core_index))
                    {
                        action->press = FilePickerPress::core;
                        action->index = i;
                    }
                }
                retro_ui_end_choice();
            }
            retro_ui_row_end(&row);
        }

        // Where to start: a game folder or HOME.
        RetroUiRow folder_row = {};
        folder_row.id = "folder";
        folder_row.marker_column = false;
        folder_row.label = folder_label;
        folder_row.label_width = label_width;
        retro_ui_row_begin(&folder_row);
        if (retro_ui_begin_choice("choice", state->folder_preview))
        {
            if (retro_ui_choice_opened())
            {
                action->volumes_opened = true;   // read again every time the list opens
            }
            // Items: the game folders, HOME, then the volumes (none shows as
            // selected: picking the folder shown reads it again).
            uint32_t item = 0;
            for (size_t i = 0; i < picker->game_folders.size(); i++)
            {
                if (retro_ui_choice_item(item++, picker->game_folders[i].c_str(), false))
                {
                    action->press = FilePickerPress::game_folder;
                    action->index = static_cast<int32_t>(i);
                }
            }
            if (retro_ui_choice_item(item++, piccolo_text(strings, Str::picker_home), false))
            {
                action->press = FilePickerPress::home;
            }
            // SD cards and USB drives (Android), the drives (Windows), as they are while the list is open.
            for (size_t i = 0; i < picker->volumes.size(); i++)
            {
                if (retro_ui_choice_item(item++, picker->volumes[i].c_str(), false))
                {
                    action->press = FilePickerPress::volume;
                    action->index = static_cast<int32_t>(i);
                }
            }
            if (picker->remote.offered && !picker->remote.devices.empty())
            {
                retro_ui_separator_text(piccolo_text(strings, Str::picker_other_devices));
                for (size_t i = 0; i < picker->remote.devices.size(); i++)
                {
                    const FilePickerDevice* device = &picker->remote.devices[i];
                    retro_ui_next_choice_led(device->lit);
                    std::string label = device->name + " · " + device->state;
                    if (retro_ui_choice_item(item++, label.c_str(), false))
                    {
                        action->press = FilePickerPress::device;
                        action->index = static_cast<int32_t>(i);
                    }
                }
            }
            retro_ui_end_choice();
        }
        retro_ui_row_end(&folder_row);
        retro_ui_focus_past_here();   // the window opens with the focus in the list, not FILTER

        // Leaving room for two rows below.
        draw_list(picker, state, retro_ui_height_left() - retro_ui_line_step() * 2.0f, action);

        // Where we are, or what LOAD does with the selected archive.
        retro_ui_dim_text(state->where, nullptr);

        // Bottom row. (A double click above may have picked already.)
        if (choosing_folder)
        {
            draw_folder_buttons(strings, action);
        }
        else if (shader)
        {
            draw_shader_buttons(picker, strings, action);
        }
        else
        {
            draw_game_buttons(picker, state, action);
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();

    action->closed = closed;
}

// --- Apply: opening the window -----------------------------------------------------

// Every way it opens: a window (not on_page) with no core locked and its own title.
static void open_as(FilePicker* picker, FilePickerMode mode)
{
    picker->open = true;
    picker->mode = mode;
    picker->on_page = false;
    picker->core_locked = false;
    picker->remote = FilePickerRemote{};
    picker->title.clear();
    picker->filter_folder[0] = '\0';   // the filter typed the last time goes, in the same folder too
}

void file_picker_open(FilePicker* picker, const CoreCatalog* catalog, const char* directory, const char* core_path,
                      const std::vector<std::string>* game_folders)
{
    open_as(picker, FilePickerMode::game);
    picker->game_folders = *game_folders;
    picker->listing_stale = true;

    picker->archive_path.clear();   // the archive may have changed since: read it again
    picker->archive_entries.clear();

    // A folder, or a folder inside an archive that still exists.
    std::string archive;
    std::string folder;
    bool in_archive = directory != nullptr && split_archive_path(directory, &archive, &folder);
    // (Another device's: nothing here to look at, file_picker_offer_devices goes there.)
    bool other_device = directory != nullptr && device_address_is(directory);
    if (in_archive || other_device || (directory != nullptr && host_fs_is_directory(directory)))
    {
        set_directory(picker, directory);
    }
    else
    {
        go_to_first_game_folder(picker);
    }

    // The given core if it's in the catalog and loads games, else the first
    // usable one that does.
    picker->core_index = -1;
    for (int32_t i = 0; i < catalog->count; i++)
    {
        char path[LIBRETRO_PATH_MAX] = {};
        if (core_path != nullptr && core_catalog_path(catalog, &catalog->entries[i], path, sizeof(path)) &&
            std::strcmp(path, core_path) == 0 && load_game_loads_games(&catalog->entries[i].info))
        {
            picker->core_index = i;
            return;
        }
    }
    picker->core_index = first_core(catalog);
}

void file_picker_open_start_core(FilePicker* picker, const CoreCatalog* catalog)
{
    open_as(picker, FilePickerMode::start_core);
    load_game_standalone(catalog, &picker->cores);
    picker->core_index = -1;   // none selected: the first tap selects (a tap on the one selected starts it)
}

bool file_picker_lock_core(FilePicker* picker, const CoreCatalog* catalog, const char* core_path, const char* title)
{
    for (int32_t i = 0; i < catalog->count; i++)
    {
        char path[LIBRETRO_PATH_MAX] = {};
        if (core_path != nullptr && core_catalog_path(catalog, &catalog->entries[i], path, sizeof(path)) &&
            std::strcmp(path, core_path) == 0)
        {
            picker->core_index = i;
            picker->core_locked = true;
            picker->title = title != nullptr ? title : "";
            picker->listing_stale = true;
            return true;
        }
    }
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "LOAD GAME: the core %s isn't in the catalog", core_path != nullptr ? core_path : "");
    return false;
}

static void show_page(FilePicker* picker, FilePickerPage page)
{
    picker->page = page;
    picker->folder_focused = false;
    picker->place_focused.clear();
    picker->page_opened = true;
    picker->page_scroll = 0.0f;
    picker->page_drag = TouchDrag{};
    picker->focus_load = false;
}

void file_picker_on_page(FilePicker* picker)
{
    picker->on_page = true;
    picker->core_index = picker->core_locked ? picker->core_index : -1;
    picker->selected_file = -1;
    show_page(picker, FilePickerPage::files);
}

void file_picker_offer_devices(FilePicker* picker, const char* directory)
{
    picker->remote.offered = true;
    if (device_address_is(directory))
    {
        go_to(picker, directory);
    }
}

const char* file_picker_wanted_folder(const FilePicker* picker)
{
    bool asking = picker->open && picker->remote.state == FilePickerRemoteState::asking && picker->remote.folder == picker->directory;
    return asking ? picker->directory : nullptr;
}

void file_picker_give_folder(FilePicker* picker, const char* address, FilePickerRemoteState state,
                             const std::vector<FilePickerRemoteFile>* entries)
{
    if (picker->remote.folder == address)   // (else another folder was opened meanwhile)
    {
        picker->remote.state = state;
        picker->remote.entries = *entries;
        picker->listing_stale = true;
    }
}

void file_picker_ask_again(FilePicker* picker)
{
    if (picker->remote.state == FilePickerRemoteState::busy)
    {
        picker->remote.state = FilePickerRemoteState::asking;   // (what is listed stays until the answer)
    }
}

const char* file_picker_wanted_archive(const FilePicker* picker)
{
    return picker->open && !picker->remote.wanted_archive.empty() ? picker->remote.wanted_archive.c_str() : nullptr;
}

void file_picker_give_archive(FilePicker* picker, const char* address, const char* file)
{
    FilePickerRemote* remote = &picker->remote;
    if (remote->wanted_archive != address)
    {
        return;
    }
    remote->wanted_archive.clear();
    remote->archive = address;
    remote->archive_file = file;
    picker->archive_path.clear();   // (read again, if it was an older copy)
    std::string archive;
    std::string folder;
    if (split_archive_path(picker->directory, &archive, &folder) && archive == address)
    {
        // Its inside was shown (or asked for, the last game's folder): out of it if it didn't come.
        picker->listing_stale = true;
        if (file[0] == '\0')
        {
            go_to_parent(picker->directory);
            while (split_archive_path(picker->directory, &archive, &folder))
            {
                go_to_parent(picker->directory);
            }
        }
    }
    if (file[0] == '\0')
    {
        remote->wanted_press = FilePickerPress::none;
    }
}

// On a page and on the desktop's window alike, a tap of the pad's CANCEL goes up a
// folder (Andrés, 2026-12-04); a page's other pages go back to its files.
bool file_picker_has_back(const FilePicker* picker)
{
    if (picker->mode == FilePickerMode::start_core)
    {
        return false;   // no folders: back closes it
    }
    if (picker->on_page && picker->page != FilePickerPage::files)
    {
        return true;
    }
    if (device_address_is(picker->directory))
    {
        return !device_top(picker) || (!picker->on_page && std::strcmp(picker->directory, DEVICE_LIST) != 0);
    }
    char parent[LIBRETRO_PATH_MAX];
    std::snprintf(parent, sizeof(parent), "%s", picker->directory);
    go_to_parent(parent);
    return std::strcmp(parent, picker->directory) != 0;
}

bool file_picker_back(FilePicker* picker)
{
    if (!file_picker_has_back(picker))
    {
        return false;
    }
    if (picker->on_page && picker->page != FilePickerPage::files)
    {
        show_page(picker, FilePickerPage::files);
        return true;
    }
    return go_up(picker);
}

void file_picker_open_folder(FilePicker* picker, const char* directory, const std::vector<std::string>* game_folders)
{
    open_as(picker, FilePickerMode::folder);
    picker->game_folders = *game_folders;
    reset_listing(picker);
    if (directory != nullptr && host_fs_is_directory(directory))
    {
        set_directory(picker, directory);
    }
    else
    {
        go_to_first_game_folder(picker);
    }
}

void file_picker_open_shader(FilePicker* picker, const char* directory, const char* extension)
{
    std::snprintf(picker->shader_extension, sizeof(picker->shader_extension), "%s", extension);
    open_as(picker, FilePickerMode::shader_preset);
    picker->core_index = -1;
    picker->show_all = false;
    picker->game_folders.clear();
    reset_listing(picker);
    if (directory != nullptr && host_fs_is_directory(directory))
    {
        set_directory(picker, directory);
    }
    else
    {
        go_home(picker);
    }
}

// --- Apply ------------------------------------------------------------------

// The content path of `file_name`, a file listed or one inside it
// ("Pack.zip#Game.gba"). On another device a file has its own address: with
// the device away, the ones listed come from several folders.
static bool content_of(const FilePicker* picker, const char* file_name, char* out, size_t size)
{
    size_t selected = static_cast<size_t>(picker->selected_file);
    if (picker->selected_file < 0 || selected >= picker->remote.files.size())
    {
        return join_path(picker->directory, file_name, out, size);
    }
    const FilePickerRemoteFile* file = &picker->remote.files[selected];
    int written = std::snprintf(out, size, "%s%s", file->address.c_str(), file_name + file->name.size());
    return written > 0 && static_cast<size_t>(written) < size;
}

// The selected archive has to come from its device before `press` is done: asked for.
static bool archive_comes_first(FilePicker* picker, FilePickerPress press)
{
    size_t selected = static_cast<size_t>(picker->selected_file);
    if (!selected_archive(picker) || selected >= picker->remote.files.size() ||
        archive_is_here(picker, &picker->remote.files[selected].address))
    {
        return false;
    }
    picker->remote.wanted_archive = picker->remote.files[selected].address;
    picker->remote.wanted_press = press;
    return true;
}

// What's in the selected archive for the chosen core (see file_picker.h).
static void peek_selected(FilePicker* picker, const CoreCatalog* catalog)
{
    picker->peek_loadable = 0;
    picker->peek_single.clear();
    if (!selected_archive(picker))
    {
        return;
    }
    char path[LIBRETRO_PATH_MAX] = {};
    if (!content_of(picker, picker->files[static_cast<size_t>(picker->selected_file)].c_str(), path, sizeof(path)))
    {
        return;
    }
    std::string archive = path;
    if (!archive_is_here(picker, &archive))
    {
        return;   // LOAD and BROWSE bring it first
    }
    read_archive(picker, &archive);
    if (picker->on_page && !picker->core_locked)
    {
        picker->peek_loadable = load_game_archive_files(catalog, &picker->archive_entries, &picker->peek_single);
        return;
    }
    picker->peek_loadable = content_archive_loadable(selected_core(picker, catalog), &picker->archive_entries,
                                                     &picker->peek_single);
}

// Opens the selected archive as a folder ("a.7z#").
static void browse_selected(FilePicker* picker)
{
    char next[LIBRETRO_PATH_MAX] = {};
    if (content_of(picker, picker->files[static_cast<size_t>(picker->selected_file)].c_str(), next, sizeof(next)) &&
        std::strlen(next) + 1 < sizeof(next))
    {
        std::strcat(next, "#");
        std::snprintf(picker->directory, sizeof(picker->directory), "%s", next);
        picker->listing_stale = true;
    }
}

// What the picker is open for gets picked: `file_name` in the folder shown
// (nullptr: nothing, START CORE's START or the shader's NONE) goes into
// `choice`, with the selected core when it picks a game (LOAD GAME can't pick
// without one; a shader preset has none). The picker closes.
static bool pick_file(FilePicker* picker, const CoreCatalog* catalog, const char* file_name, FilePickerChoice* choice)
{
    *choice = FilePickerChoice{};
    if ((picker->mode == FilePickerMode::game || picker->mode == FilePickerMode::start_core) &&
        (picker->core_index < 0 ||
         !core_catalog_path(catalog, &catalog->entries[picker->core_index], choice->core_path, sizeof(choice->core_path))))
    {
        return false;
    }
    if (file_name != nullptr && !content_of(picker, file_name, choice->content_path, sizeof(choice->content_path)))
    {
        return false;
    }
    picker->open = false;
    return true;
}

// LOAD (or a double click) on the selected file: an archive follows the
// rules in file_picker.h. True if something was picked.
static bool load_selected(FilePicker* picker, const CoreCatalog* catalog, FilePickerChoice* choice)
{
    const char* name = picker->files[static_cast<size_t>(picker->selected_file)].c_str();
    // A shader preset is taken as it is; so is a game that is not an archive, or one its core takes whole.
    if (picker->mode == FilePickerMode::shader_preset || !selected_archive(picker) ||
        content_archive_core_takes_whole(selected_core(picker, catalog), name))
    {
        return pick_file(picker, catalog, name, choice);
    }
    if (archive_comes_first(picker, FilePickerPress::load))
    {
        return false;
    }
    if (picker->peek_loadable == 1)
    {
        std::string inner = std::string(name) + "#" + picker->peek_single;
        return pick_file(picker, catalog, inner.c_str(), choice);
    }
    browse_selected(picker);
    return false;
}

// LOAD with the core asked after: the cores for the file (the one inside an
// archive with one game). An archive with more: the cores that take archives
// and BROWSE ARCHIVE; none takes them: as BROWSE. One core and no BROWSE
// ARCHIVE: it starts. True if something was picked.
static bool load_core_after(FilePicker* picker, const CoreCatalog* catalog, FilePickerChoice* choice)
{
    if (picker->core_locked)
    {
        return load_selected(picker, catalog, choice);   // the core is known: as the desktop's LOAD
    }
    if (archive_comes_first(picker, FilePickerPress::load))
    {
        return false;
    }
    std::string file = picker->files[static_cast<size_t>(picker->selected_file)];
    if (selected_archive(picker))
    {
        if (picker->peek_loadable != 1)
        {
            load_game_archive_cores(catalog, file.c_str(), &picker->cores);
            if (picker->cores.empty())
            {
                browse_selected(picker);   // as BROWSE
                return false;
            }
            picker->core_file = file;
            picker->browse_offered = true;
            show_page(picker, FilePickerPage::cores);
            return false;
        }
        file += "#" + picker->peek_single;
    }
    load_game_cores_for(catalog, file.c_str(), &picker->cores);
    picker->browse_offered = false;
    picker->core_file = file;
    if (picker->cores.size() == 1)
    {
        picker->core_index = picker->cores[0];
        return pick_file(picker, catalog, file.c_str(), choice);
    }
    show_page(picker, FilePickerPage::cores);
    return false;
}

// A core from the list: the file with it, or the core alone.
static bool core_after_picked(FilePicker* picker, const CoreCatalog* catalog, int32_t index, FilePickerChoice* choice)
{
    if (index < 0 || index >= catalog->count)
    {
        return false;
    }
    picker->core_index = index;
    bool alone = picker->page == FilePickerPage::standalone;
    return pick_file(picker, catalog, alone ? nullptr : picker->core_file.c_str(), choice);
}

std::string file_picker_core_file(const FilePicker* picker, const CoreCatalog* catalog)
{
    bool chosen = picker->open && picker->core_index >= 0 && picker->core_index < catalog->count;
    return chosen ? catalog->entries[picker->core_index].file_name : "";
}

void file_picker_cores_scanned(FilePicker* picker, const CoreCatalog* catalog, const char* core_file)
{
    if (!picker->open)
    {
        return;
    }
    picker->core_index = -1;
    for (int32_t i = 0; i < catalog->count && picker->core_index < 0; i++)
    {
        if (std::strcmp(catalog->entries[i].file_name, core_file) == 0 && catalog->entries[i].info.usable)
        {
            picker->core_index = i;
        }
    }
    if (picker->mode == FilePickerMode::start_core)
    {
        load_game_standalone(catalog, &picker->cores);
        return;
    }
    if (picker->mode != FilePickerMode::game)
    {
        return;   // no core to choose
    }
    if (picker->core_index < 0 && !picker->on_page && !picker->core_locked)
    {
        picker->core_index = first_core(catalog);
        picker->listing_stale = true;   // the files are the ones this core takes
    }
    if (picker->on_page && !picker->core_locked)
    {
        picker->listing_stale = true;   // the files are the ones some core opens
    }
    if (picker->page == FilePickerPage::standalone)
    {
        load_game_standalone(catalog, &picker->cores);
    }
    else if (picker->page == FilePickerPage::cores)
    {
        if (picker->browse_offered)
        {
            load_game_archive_cores(catalog, picker->core_file.c_str(), &picker->cores);
        }
        else
        {
            load_game_cores_for(catalog, picker->core_file.c_str(), &picker->cores);
        }
    }
}

bool file_picker_apply(FilePicker* picker, const FilePickerAction* action, const CoreCatalog* catalog,
                       FilePickerChoice* choice)
{
    bool picked = false;
    // A file clicked: selected, and an archive peeked at (before a double
    // click's LOAD, which uses it).
    if (action->select_file >= 0 && static_cast<size_t>(action->select_file) < picker->files.size())
    {
        picker->selected_file = action->select_file;
        peek_selected(picker, catalog);
    }
    int32_t index = action->index;
    FilePickerPress press = action->press;
    if (press == FilePickerPress::none && picker->remote.wanted_press != FilePickerPress::none &&
        picker->remote.wanted_archive.empty())
    {
        // The archive is here: what was pressed on it, now.
        press = picker->remote.wanted_press;
        picker->remote.wanted_press = FilePickerPress::none;
        peek_selected(picker, catalog);
    }
    switch (press)
    {
    case FilePickerPress::none:
        break;
    case FilePickerPress::core:
        if (picker->core_locked)
        {
            break;
        }
        if (picker->mode == FilePickerMode::start_core)
        {
            picker->core_index = index;   // selected; START starts it
            break;
        }
        if (picker->on_page)
        {
            picked = core_after_picked(picker, catalog, index, choice);
            break;
        }
        picker->core_index = index;
        picker->listing_stale = true;
        break;
    case FilePickerPress::game_folder:
        if (index >= 0 && static_cast<size_t>(index) < picker->game_folders.size())
        {
            go_to(picker, picker->game_folders[static_cast<size_t>(index)].c_str());
        }
        break;
    case FilePickerPress::home:
        go_home(picker);
        picker->listing_stale = true;
        break;
    case FilePickerPress::volume:
        if (index >= 0 && static_cast<size_t>(index) < picker->volumes.size())
        {
            go_to(picker, picker->volumes[static_cast<size_t>(index)].c_str());
        }
        break;
    case FilePickerPress::device:
        if (index >= 0 && static_cast<size_t>(index) < picker->remote.devices.size())
        {
            picker->remote.folder.clear();   // picked again: asked again
            go_to(picker, picker->remote.devices[static_cast<size_t>(index)].address.c_str());
        }
        break;
    case FilePickerPress::parent:
        if (!go_up(picker) && picker->on_page)
        {
            // Nothing above to show: FOLDER's list, with the other places.
            app_paths_storage_volumes(&picker->volumes);
            show_page(picker, FilePickerPage::places);
        }
        break;
    case FilePickerPress::open_folder:
        if (index >= 0 && static_cast<size_t>(index) < picker->folders.size())
        {
            if (std::strcmp(picker->directory, DEVICE_LIST) == 0)
            {
                if (static_cast<size_t>(index) < picker->remote.devices.size())
                {
                    go_to(picker, picker->remote.devices[static_cast<size_t>(index)].address.c_str());
                }
                break;
            }
            char next[LIBRETRO_PATH_MAX] = {};
            if (join_path(picker->directory, picker->folders[static_cast<size_t>(index)].c_str(), next, sizeof(next)))
            {
                go_to(picker, next);
            }
        }
        break;
    case FilePickerPress::show_all:
        picker->listing_stale = true;
        break;
    case FilePickerPress::load:
        if (picker->selected_file >= 0)
        {
            picked = picker->on_page ? load_core_after(picker, catalog, choice) : load_selected(picker, catalog, choice);
        }
        break;
    case FilePickerPress::browse:
        if (selected_archive(picker) && !archive_comes_first(picker, FilePickerPress::browse))
        {
            browse_selected(picker);
            if (picker->on_page && picker->page != FilePickerPage::files)
            {
                show_page(picker, FilePickerPage::files);   // BROWSE ARCHIVE, from the list of cores
            }
        }
        break;
    case FilePickerPress::start_alone:
        // START CORE's START (or a double click): the core given.
        if (picker->mode == FilePickerMode::start_core && index >= 0 && index < catalog->count)
        {
            picker->core_index = index;
            picked = pick_file(picker, catalog, nullptr, choice);
        }
        break;
    case FilePickerPress::places:
        show_page(picker, FilePickerPage::places);
        break;
    case FilePickerPress::standalone:
        load_game_standalone(catalog, &picker->cores);
        show_page(picker, FilePickerPage::standalone);
        break;
    case FilePickerPress::page_back:
        show_page(picker, FilePickerPage::files);
        break;
    case FilePickerPress::use_folder:
        // CHOOSE FOLDER: the folder shown.
        *choice = FilePickerChoice{};
        std::snprintf(choice->content_path, sizeof(choice->content_path), "%s", picker->directory);
        picker->open = false;
        picked = true;
        break;
    case FilePickerPress::shader_none:
        picked = pick_file(picker, catalog, nullptr, choice);
        break;
    case FilePickerPress::shader_use:
        if (picker->selected_file >= 0)
        {
            picked = pick_file(picker, catalog, picker->files[static_cast<size_t>(picker->selected_file)].c_str(), choice);
        }
        break;
    }
    if (picker->on_page && picker->page == FilePickerPage::places &&
        (action->press == FilePickerPress::game_folder || action->press == FilePickerPress::home || action->press == FilePickerPress::volume ||
         action->press == FilePickerPress::device))
    {
        show_page(picker, FilePickerPage::files);   // picked: the list closes
    }
    if (action->volumes_opened)
    {
        app_paths_storage_volumes(&picker->volumes);   // SD cards / USB drives, as they are now
    }
    if (action->closed)
    {
        picker->open = false;
    }
    return picked;
}

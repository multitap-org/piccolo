// The other player's game among this device's files (game_finder.h).

#include "game_finder.h"

#include <algorithm>
#include <cctype>

#include <SDL3/SDL_thread.h>

#include "archive.h"
#include "content_archive.h"
#include "host_fs.h"
#include "host_log.h"
#include "netplay_link.h"

// How deep the game folders are followed.
constexpr uint32_t FOLDER_DEPTH = 8;
constexpr size_t   PATH_ROOM = 4096;

// An archive found on the way, looked into after every file.
struct FoundArchive
{
    std::string path;
    bool        named_alike = false;
};

struct Search
{
    GameFinder*               finder = nullptr;
    std::vector<std::string>  visited;     // the folders looked in, canonical: a link may lead back to one
    std::vector<FoundArchive> archives;
    std::string               name;        // the wanted game's, as plain_name gives it
};

bool game_finder_check(const char* content_path, const NetGuestGame* wanted, const char* cache, std::string* path)
{
    std::string archive;
    std::string member;
    if (!archive_split_path(content_path, &archive, &member))
    {
        uint64_t size = 0;
        uint64_t mtime = 0;
        if (!host_fs_file_info(content_path, &size, &mtime) || size != wanted->size)
        {
            return false;
        }
    }
    std::string file;
    NetGuestGame game;
    if (!content_archive_resolve(content_path, cache, &file) || !netplay_link_file_game(file.c_str(), "", &game) ||
        !net_guest_game_same(&game, wanted))
    {
        return false;
    }
    *path = file;
    return true;
}

// Letters and digits only, in lowercase, without what is in () or [].
static std::string plain_name(const char* name)
{
    std::string plain;
    uint32_t inside = 0;
    for (const char* c = name; *c != '\0'; c++)
    {
        if (*c == '(' || *c == '[')
        {
            inside++;
        }
        else if ((*c == ')' || *c == ']') && inside > 0)
        {
            inside--;
        }
        else if (inside == 0 && std::isalnum(static_cast<unsigned char>(*c)) != 0)
        {
            plain.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*c))));
        }
    }
    return plain;
}

static bool take(Search* search, const std::string& content_path)
{
    GameFinder* finder = search->finder;
    if (!game_finder_check(content_path.c_str(), &finder->wanted, finder->cache.c_str(), &finder->result))
    {
        return false;
    }
    finder->result_found = true;
    return true;
}

static bool visited_before(Search* search, const std::string& folder)
{
    char canonical[PATH_ROOM] = {};
    if (!host_fs_canonical(folder.c_str(), canonical, sizeof(canonical)))
    {
        return true;   // (it can't be read either)
    }
    if (std::find(search->visited.begin(), search->visited.end(), canonical) != search->visited.end())
    {
        return true;
    }
    search->visited.push_back(canonical);
    return false;
}

// True once it is found.
static bool search_folder(Search* search, const std::string& folder, uint32_t depth)
{
    std::vector<HostFsEntry> entries;
    if (search->finder->cancel || visited_before(search, folder) || !host_fs_list_directory(folder.c_str(), &entries))
    {
        return false;
    }
    std::vector<std::string> inside;
    for (size_t i = 0; i < entries.size() && !search->finder->cancel; i++)
    {
        const HostFsEntry* entry = &entries[i];
        if (content_archive_hidden_name(entry->name.c_str()))
        {
            continue;
        }
        std::string path = folder + "/" + entry->name;
        if (entry->is_directory)
        {
            inside.push_back(path);
            continue;
        }
        if (archive_format(path.c_str()) != ArchiveFormat::none)
        {
            FoundArchive archive;
            archive.path = path;
            char stem[PATH_ROOM] = {};
            archive.named_alike = !search->name.empty() && host_fs_stem(path.c_str(), stem, sizeof(stem)) &&
                                  plain_name(stem) == search->name;
            search->archives.push_back(archive);
            continue;
        }
        if (entry->size == search->finder->wanted.size && take(search, path))
        {
            return true;
        }
    }
    for (size_t i = 0; i < inside.size() && depth < FOLDER_DEPTH; i++)
    {
        if (search_folder(search, inside[i], depth + 1))
        {
            return true;
        }
    }
    return false;
}

// Its list has the size and the CRC-32 of each file inside: of the whole file,
// which for a game over NETPLAY_GAME_CRC_BYTES isn't what `wanted` says, so
// that one is taken out and read.
static bool search_archive(Search* search, const std::string& path)
{
    const NetGuestGame* wanted = &search->finder->wanted;
    std::vector<ArchiveEntry> entries;
    if (!archive_list(path.c_str(), &entries))
    {
        return false;
    }
    for (size_t i = 0; i < entries.size() && !search->finder->cancel; i++)
    {
        const ArchiveEntry* entry = &entries[i];
        bool crc_says = entry->has_crc32 && wanted->size <= NETPLAY_GAME_CRC_BYTES;
        if (entry->is_directory || entry->size != wanted->size || (crc_says && entry->crc32 != wanted->crc))
        {
            continue;
        }
        if (take(search, path + "#" + entry->name))
        {
            return true;
        }
    }
    return false;
}

static bool more_alike(const FoundArchive& a, const FoundArchive& b)
{
    return a.named_alike && !b.named_alike;
}

static void search_all(GameFinder* finder)
{
    Search search;
    search.finder = finder;
    search.name = plain_name(finder->wanted.name);
    bool found = false;
    for (size_t i = 0; i < finder->files.size() && !found && !finder->cancel; i++)
    {
        found = !finder->files[i].empty() && take(&search, finder->files[i]);
    }
    for (size_t i = 0; i < finder->folders.size() && !found; i++)
    {
        found = search_folder(&search, finder->folders[i], 0);
    }
    std::stable_sort(search.archives.begin(), search.archives.end(), more_alike);
    for (size_t i = 0; i < search.archives.size() && !found && !finder->cancel; i++)
    {
        found = search_archive(&search, search.archives[i].path);
    }
    // The files are read with SDL on this thread, which SDL didn't start: its
    // per-thread data (the error buffer) is freed only when asked.
    SDL_CleanupTLS();
    finder->done = true;
}

void game_finder_stop(GameFinder* finder)
{
    finder->cancel = true;
    if (finder->worker.joinable())
    {
        finder->worker.join();
    }
    finder->state = GameFinderState::idle;
    finder->path.clear();
}

void game_finder_start(GameFinder* finder, const NetGuestGame* wanted, const std::vector<std::string>* files,
                       const std::vector<std::string>* folders, const char* cache)
{
    if (finder->state == GameFinderState::searching && net_guest_game_same(&finder->wanted, wanted))
    {
        return;
    }
    game_finder_stop(finder);
    finder->wanted = *wanted;
    if (wanted->size == 0)
    {
        finder->state = GameFinderState::found;   // a core that runs without a game
        return;
    }
    finder->files = *files;
    finder->folders = *folders;
    finder->cache = cache;
    finder->result.clear();
    finder->result_found = false;
    finder->cancel = false;
    finder->done = false;
    finder->state = GameFinderState::searching;
    finder->worker = std::thread(search_all, finder);
    host_log(LogLevel::info, "Netplay: looking for \"%s\" among this device's games", wanted->name);
}

void game_finder_update(GameFinder* finder)
{
    if (finder->state != GameFinderState::searching || !finder->done)
    {
        return;
    }
    finder->worker.join();
    finder->path = finder->result;
    finder->state = finder->result_found ? GameFinderState::found : GameFinderState::missing;
    host_log(LogLevel::info, "Netplay: \"%s\" %s %s", finder->wanted.name, finder->result_found ? "is" : "isn't here",
             finder->path.c_str());
}

bool game_finder_busy(const GameFinder* finder)
{
    return finder->state == GameFinderState::searching && !finder->done;
}

void game_finder_set_found(GameFinder* finder, const NetGuestGame* wanted, const char* path)
{
    game_finder_stop(finder);
    finder->wanted = *wanted;
    finder->path = path;
    finder->state = GameFinderState::found;
}

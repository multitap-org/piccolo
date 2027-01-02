// Gets a game that lives on another device ready to start here (device_game.h).

#include "device_game.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>

#include <SDL3/SDL_thread.h>

#include "archive.h"
#include "content_archive.h"
#include "content_cache.h"
#include "content_cache_source.h"
#include "device_address.h"
#include "device_saves.h"
#include "game_file_list.h"
#include "host_fs.h"
#include "host_hash.h"
#include "host_log.h"
#include "net_content_path.h"
#include "settings_file.h"

// How long a device has to answer: short when the game can start without it.
constexpr double   CONNECT_SECONDS = 20.0;
constexpr double   CONNECT_SECONDS_CACHED = 5.0;
constexpr uint64_t LIST_TEXT_MAX = 1024 * 1024;   // a bigger .cue or .m3u isn't one
constexpr size_t   GAME_FILES_MAX = 1000;
constexpr size_t   PATH_ROOM = 4096;
static const char* SAVES_STAGE = "saves";         // in the copy's folder: a save on its way

struct RemoteFolder
{
    std::string                path;
    std::vector<NetShareEntry> entries;
};

// What one run works on.
struct Work
{
    DeviceGame*               game = nullptr;
    const DeviceGameRequest*  request = nullptr;
    std::string               origin;        // the address of the file itself (not of what's in an archive)
    std::string               inside;        // "#Game.gba", or ""
    std::string               remote_folder; // "ROMS/gba"
    std::string               main_name;     // "Metroid Fusion.gba"
    ContentCacheSource        copy;
    ContentCacheSource        before;        // what an earlier run left in the same folder
    std::vector<std::string>  remote_names;  // per copy.files: as the device spells it
    std::vector<RemoteFolder> folders;       // listed this run
    bool                      offline = false;   // the copy here starts, whatever is there now
    bool                      reached = false;   // the device answers: its saves can be looked for
    bool                      save_copied = false;
};

static void set_step(DeviceGame* game, DeviceGameStep step)
{
    std::lock_guard<std::mutex> guard(game->lock);
    game->status.step = step;
}

// Always false, so a step can return it.
static bool fail(DeviceGame* game, DeviceGameFailure failure, const std::vector<std::string>* names)
{
    std::lock_guard<std::mutex> guard(game->lock);
    game->status.failure = failure;
    if (names != nullptr)
    {
        game->status.names = *names;
    }
    return false;
}

static bool fail_answer(DeviceGame* game, DeviceGameAnswer answer, const std::string& name)
{
    std::vector<std::string> names = {name};
    DeviceGameFailure failure = DeviceGameFailure::copy_failed;
    switch (answer)
    {
        case DeviceGameAnswer::not_found:
            failure = DeviceGameFailure::not_found;
            break;
        case DeviceGameAnswer::no_space:
            failure = DeviceGameFailure::no_space;
            break;
        case DeviceGameAnswer::away:
            failure = DeviceGameFailure::away;
            break;
        case DeviceGameAnswer::not_allowed:
            failure = DeviceGameFailure::not_allowed;
            break;
        case DeviceGameAnswer::cancelled:
            failure = DeviceGameFailure::cancelled;
            break;
        case DeviceGameAnswer::ok:
        case DeviceGameAnswer::failed:
            break;
    }
    return fail(game, failure, &names);
}

// "a/b.gba" -> "a" and "b.gba" ("" and the whole without a folder).
static void split_path(const std::string& path, std::string* folder, std::string* name)
{
    size_t slash = path.rfind('/');
    *folder = slash == std::string::npos ? "" : path.substr(0, slash);
    *name = slash == std::string::npos ? path : path.substr(slash + 1);
}

// Either may be empty: a device refuses a path with an empty part.
static std::string joined(const std::string& folder, const std::string& name)
{
    return folder.empty() || name.empty() ? folder + name : folder + "/" + name;
}

// "device:<key>/ROMS/gba/pack.zip#Game.gba", taken apart.
static bool read_address(Work* work)
{
    const std::string* address = &work->request->address;
    std::string archive;
    std::string name;
    work->origin = *address;
    if (archive_split_path(address->c_str(), &archive, &name))
    {
        work->origin = archive;
        work->inside = "#" + name;
    }
    size_t path = work->origin.find('/');
    if (path == std::string::npos)
    {
        return false;
    }
    split_path(work->origin.substr(path + 1), &work->remote_folder, &work->main_name);
    return !work->remote_folder.empty() && game_file_list_inside(work->remote_folder.c_str()) &&
           game_file_list_inside(work->main_name.c_str());
}

// A folder there, asked once a run. `entries` is good until the next folder is asked.
static DeviceGameAnswer remote_folder(Work* work, const std::string& path, const std::vector<NetShareEntry>** entries)
{
    for (size_t i = 0; i < work->folders.size(); i++)
    {
        if (work->folders[i].path == path)
        {
            *entries = &work->folders[i].entries;
            return DeviceGameAnswer::ok;
        }
    }
    RemoteFolder folder;
    folder.path = path;
    DeviceGame* game = work->game;
    DeviceGameAnswer answer = game->source.list(game->source.user, path.c_str(), &folder.entries, &game->cancel);
    if (answer == DeviceGameAnswer::ok)
    {
        work->folders.push_back(folder);
        *entries = &work->folders.back().entries;
    }
    return answer;
}

static bool same_ignoring_case(const std::string& a, const std::string& b)
{
    bool same = a.size() == b.size();
    for (size_t i = 0; i < a.size() && same; i++)
    {
        char x = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
        char y = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] - 'A' + 'a') : b[i];
        same = x == y;
    }
    return same;
}

// The file called `name` in a listing: a sheet made on Windows may spell it
// with other capitals.
static const NetShareEntry* find_file(const std::vector<NetShareEntry>* entries, const std::string& name)
{
    const NetShareEntry* alike = nullptr;
    for (size_t i = 0; i < entries->size(); i++)
    {
        const NetShareEntry* entry = &(*entries)[i];
        if (entry->kind != NetShareKind::file)
        {
            continue;
        }
        if (entry->name == name)
        {
            return entry;
        }
        if (alike == nullptr && same_ignoring_case(entry->name, name))
        {
            alike = entry;
        }
    }
    return alike;
}

// Adds a file of the game, unless it's there already. One that an earlier run
// brought, and that hasn't changed, is here.
static void add_file(Work* work, const std::string& name, const NetShareEntry* entry)
{
    for (size_t i = 0; i < work->copy.files.size(); i++)
    {
        if (work->copy.files[i].name == name)
        {
            return;
        }
    }
    ContentCacheFile file;
    file.name = name;
    file.size = entry->size;
    file.mtime = entry->mtime;
    for (size_t i = 0; i < work->before.files.size(); i++)
    {
        const ContentCacheFile* old = &work->before.files[i];
        uint64_t size = 0;
        uint64_t mtime = 0;
        if (old->here && old->name == name && old->size == file.size && old->mtime == file.mtime &&
            host_fs_file_info(content_cache_source_file(&work->before, i).c_str(), &size, &mtime) && size == file.size)
        {
            file.here = true;
            file.hash = old->hash;
        }
    }
    std::string folder;
    std::string own;
    split_path(name, &folder, &own);
    work->copy.files.push_back(file);
    work->remote_names.push_back(joined(joined(work->remote_folder, folder), entry->name));
}

static bool copy_file(Work* work, size_t index)
{
    DeviceGame* game = work->game;
    ContentCacheFile* file = &work->copy.files[index];
    if (file->here)
    {
        return true;
    }
    {
        std::lock_guard<std::mutex> guard(game->lock);
        game->status.file = file->name;
        game->status.file_number = static_cast<uint32_t>(index + 1);
        game->status.file_count = static_cast<uint32_t>(work->copy.files.size());
    }
    NetShareEntry listed;
    listed.size = file->size;
    listed.mtime = file->mtime;
    std::string into = work->copy.path + "/" + work->copy.folder;
    DeviceGameAnswer answer = game->source.get(game->source.user, into.c_str(), file->name.c_str(),
                                               work->remote_names[index].c_str(), &listed, &game->copied_now, &file->hash,
                                               &game->cancel);
    if (answer != DeviceGameAnswer::ok)
    {
        return fail_answer(game, answer, file->name);
    }
    game->copied_before += file->size;
    game->copied_now = 0;
    file->here = true;
    // Said at once: after a kill the next run goes on with the next file.
    return content_cache_source_save(&work->copy) || fail(game, DeviceGameFailure::cache_failed, nullptr);
}

// What the file number `index` needs, as names beside the game's own.
static bool names_of(Work* work, size_t index, std::vector<std::string>* needed, std::vector<std::string>* companions)
{
    std::string name = work->copy.files[index].name;
    std::string folder;
    std::string own;
    split_path(name, &folder, &own);
    std::string text;
    if (game_file_list_has_text(name.c_str()) && work->copy.files[index].size <= LIST_TEXT_MAX)
    {
        if (!copy_file(work, index))
        {
            return false;
        }
        uint8_t* data = nullptr;
        size_t size = 0;
        if (!host_fs_read_file(content_cache_source_file(&work->copy, index).c_str(), &data, &size))
        {
            return fail(work->game, DeviceGameFailure::cache_failed, nullptr);
        }
        text.assign(static_cast<const char*>(static_cast<const void*>(data)), size);
        delete[] data;
    }
    game_file_list_needed(name.c_str(), text.c_str(), text.size(), needed);
    const std::vector<NetShareEntry>* entries = nullptr;
    DeviceGameAnswer answer = remote_folder(work, joined(work->remote_folder, folder), &entries);
    if (answer != DeviceGameAnswer::ok)
    {
        return fail_answer(work->game, answer, name);
    }
    std::vector<std::string> beside;
    for (size_t i = 0; i < entries->size(); i++)
    {
        if ((*entries)[i].kind == NetShareKind::file)
        {
            beside.push_back((*entries)[i].name);
        }
    }
    game_file_list_companions(name.c_str(), &beside, companions);
    for (size_t i = 0; i < needed->size(); i++)
    {
        (*needed)[i] = joined(folder, (*needed)[i]);
    }
    for (size_t i = 0; i < companions->size(); i++)
    {
        (*companions)[i] = joined(folder, (*companions)[i]);
    }
    return true;
}

// The one called `name` there, added; false only when the answer isn't "no".
static bool look_for(Work* work, const std::string& name, std::vector<std::string>* missing)
{
    std::string folder;
    std::string own;
    split_path(name, &folder, &own);
    const std::vector<NetShareEntry>* entries = nullptr;
    DeviceGameAnswer answer = remote_folder(work, joined(work->remote_folder, folder), &entries);
    if (answer != DeviceGameAnswer::ok && answer != DeviceGameAnswer::not_found)
    {
        return fail_answer(work->game, answer, name);
    }
    const NetShareEntry* entry = answer == DeviceGameAnswer::ok ? find_file(entries, own) : nullptr;
    if (entry == nullptr)
    {
        missing->push_back(name);
        return true;
    }
    add_file(work, name, entry);
    return true;
}

// Every file the game needs, the lists (small) copied on the way: a playlist's
// sheets name their own tracks.
static bool gather_files(Work* work)
{
    std::vector<std::string> missing;
    std::vector<std::string> outside;
    for (size_t i = 0; i < work->copy.files.size() && i < GAME_FILES_MAX; i++)
    {
        std::vector<std::string> needed;
        std::vector<std::string> companions;
        if (!names_of(work, i, &needed, &companions))
        {
            return false;
        }
        needed.insert(needed.end(), companions.begin(), companions.end());
        for (size_t other = 0; other < needed.size(); other++)
        {
            if (!game_file_list_inside(needed[other].c_str()))
            {
                outside.push_back(needed[other]);
            }
            else if (!look_for(work, needed[other], &missing))
            {
                return false;
            }
        }
    }
    if (!outside.empty())
    {
        return fail(work->game, DeviceGameFailure::files_outside, &outside);
    }
    return missing.empty() || fail(work->game, DeviceGameFailure::files_missing, &missing);
}

static bool copy_files(Work* work)
{
    DeviceGame* game = work->game;
    uint64_t total = 0;
    bool all_here = true;
    for (size_t i = 0; i < work->copy.files.size(); i++)
    {
        total += work->copy.files[i].here ? 0 : work->copy.files[i].size;
        all_here = all_here && work->copy.files[i].here;
    }
    if (all_here)
    {
        return true;
    }
    game->copied_before = 0;   // the lists read on the way aren't in the total
    {
        std::lock_guard<std::mutex> guard(game->lock);
        game->status.total = total;
        game->status.step = DeviceGameStep::copying;
    }
    // Room first. A game bigger than the whole limit is still copied: it's
    // what the player asked for, and the next one takes its place.
    std::vector<std::string> keep = work->request->keep;
    keep.push_back(work->copy.path);
    uint64_t max = work->request->cache_max;
    content_cache_trim(work->request->cache.c_str(), max > total ? max - total : 0, &keep);
    if (!content_cache_source_save(&work->copy))   // not whole from here on, until `finish`
    {
        return fail(game, DeviceGameFailure::cache_failed, nullptr);
    }
    for (size_t i = 0; i < work->copy.files.size(); i++)
    {
        if (!copy_file(work, i))
        {
            return false;
        }
    }
    return true;
}

// Tells the game from another one: its files' hashes, and what is loaded out
// of an archive. "" when a hash is missing.
static std::string content_of(const Work* work)
{
    uint64_t hash = HOST_HASH_START;
    std::string all = work->inside;
    for (size_t i = 0; i < work->copy.files.size(); i++)
    {
        if (work->copy.files[i].hash.empty())
        {
            return "";
        }
        all += " " + work->copy.files[i].hash;
    }
    for (size_t i = 0; i < all.size(); i++)
    {
        hash = host_hash_mix(hash, static_cast<uint8_t>(all[i]));
    }
    char text[32] = {};
    std::snprintf(text, sizeof(text), "%016" PRIx64, hash);
    return text;
}

// A save that came whole, into SAVES: in one step, and never over one there.
static bool place_save(const std::string& from, const std::string& to, uint64_t mtime)
{
    uint8_t* data = nullptr;
    size_t size = 0;
    if (host_fs_access(to.c_str()) != HostFsAccess::missing || !host_fs_read_file(from.c_str(), &data, &size))
    {
        return false;
    }
    bool written = host_fs_write_file(to.c_str(), data, size);
    delete[] data;
    if (written && mtime != 0)
    {
        host_fs_set_mtime(to.c_str(), mtime);
    }
    return written;
}

// Brings `saves` (files of the folder `remote`) and puts them in `folder`
// together: all of them, or none.
static DeviceGameAnswer copy_saves(Work* work, const std::string& remote, const std::vector<NetShareEntry>* saves,
                                   const std::string& folder, const std::string& game_name)
{
    DeviceGame* game = work->game;
    std::string stage = work->copy.path + "/" + SAVES_STAGE;
    std::atomic<uint64_t> copied{0};
    DeviceGameAnswer answer = DeviceGameAnswer::ok;
    for (size_t i = 0; i < saves->size() && answer == DeviceGameAnswer::ok; i++)
    {
        const NetShareEntry* save = &(*saves)[i];
        std::string hash;
        answer = game->source.get(game->source.user, stage.c_str(), save->name.c_str(),
                                  joined(remote, save->name).c_str(), save, &copied, &hash, &game->cancel);
    }
    std::vector<std::string> placed;
    for (size_t i = 0; i < saves->size() && answer == DeviceGameAnswer::ok; i++)
    {
        std::string end;
        device_saves_is_save((*saves)[i].name.c_str(), game_name.c_str(), &end);
        std::string to = folder + "/" + game_name + end;   // spelled as this device's game
        if (place_save(stage + "/" + (*saves)[i].name, to, (*saves)[i].mtime))
        {
            placed.push_back(to);
            continue;
        }
        answer = DeviceGameAnswer::failed;
        for (size_t other = 0; other < placed.size(); other++)
        {
            host_fs_remove_file(placed[other].c_str());   // half a save would stop the next try
        }
    }
    for (size_t i = 0; i < saves->size(); i++)
    {
        host_fs_remove_file((stage + "/" + (*saves)[i].name).c_str());
    }
    return answer;
}

// What the other device calls its SAVES (its game folder may have that name);
// "" when it shares none.
static DeviceGameAnswer saves_root(Work* work, std::string* name)
{
    const std::vector<NetShareEntry>* roots = nullptr;
    DeviceGameAnswer answer = remote_folder(work, "", &roots);
    for (size_t i = 0; answer == DeviceGameAnswer::ok && i < roots->size(); i++)
    {
        if ((*roots)[i].kind == NetShareKind::saves)
        {
            *name = (*roots)[i].name;
        }
    }
    return answer;
}

// The save, if it's wanted and there is one. `folder`: this device's for it.
static DeviceGameAnswer bring_save(Work* work, const std::string& folder, const std::string& game_name)
{
    const DeviceGameRequest* request = work->request;
    std::string root;
    DeviceGameAnswer answer = saves_root(work, &root);
    if (answer != DeviceGameAnswer::ok || root.empty())
    {
        return answer;
    }
    std::vector<std::string> places;
    device_saves_places(request->saves_folder.c_str(), request->core.c_str(), work->copy.folder.c_str(),
                        game_name.c_str(), &places);
    for (size_t i = 0; i < places.size(); i++)
    {
        std::string remote = places[i].empty() ? root : root + "/" + places[i];
        const std::vector<NetShareEntry>* entries = nullptr;
        answer = remote_folder(work, remote, &entries);
        if (answer == DeviceGameAnswer::not_found)
        {
            continue;
        }
        if (answer != DeviceGameAnswer::ok)
        {
            return answer;
        }
        std::vector<NetShareEntry> saves;
        for (size_t other = 0; other < entries->size(); other++)
        {
            const NetShareEntry* entry = &(*entries)[other];
            if (entry->kind == NetShareKind::file && device_saves_is_save(entry->name.c_str(), game_name.c_str(), nullptr))
            {
                saves.push_back(*entry);
            }
        }
        if (!saves.empty())
        {
            set_step(work->game, DeviceGameStep::copying_save);
            answer = copy_saves(work, remote, &saves, folder, game_name);
            work->save_copied = answer == DeviceGameAnswer::ok;
            host_log(LogLevel::info, "Device game: the save in %s %s", remote.c_str(),
                     work->save_copied ? "was copied here" : "couldn't be copied");
            return answer;
        }
    }
    return DeviceGameAnswer::ok;
}

// The game is whole: whose saves it has, its save, and its path for the core.
static bool finish(Work* work)
{
    DeviceGame* game = work->game;
    const DeviceGameRequest* request = work->request;
    std::string content_path = content_cache_source_file(&work->copy, 0) + work->inside;
    if (request->file_only)
    {
        content_cache_mark_used(work->copy.path.c_str());
        std::lock_guard<std::mutex> guard(game->lock);
        game->status.content_path = content_path;
        game->status.offline = work->offline;
        return true;   // (not whole: its save wasn't looked for)
    }
    char name[PATH_ROOM] = {};
    if (!content_archive_game_name(content_path.c_str(), name, sizeof(name)))
    {
        return fail(game, DeviceGameFailure::copy_failed, nullptr);
    }
    DeviceSavesGame saves_game;
    saves_game.core = request->core;
    saves_game.address = request->address;
    saves_game.name = name;
    saves_game.content = content_of(work);
    saves_game.device_name = request->device_name;
    std::string own_folder;
    if (!device_saves_folder(request->saves_record.c_str(), &saves_game, &own_folder))
    {
        return fail(game, DeviceGameFailure::record_failed, nullptr);
    }
    // Whose save: the core's, of the game in the archive.
    std::vector<std::string>* looked = &work->copy.saves_looked;
    std::string whose = settings_file_flat_text((request->core + work->inside).c_str());
    bool was_looked = std::find(looked->begin(), looked->end(), whose) != looked->end();
    if (!request->saves.empty() && !request->without_save)
    {
        std::string folder = joined(joined(request->saves, request->saves_folder), own_folder);
        bool here = device_saves_has_any(folder.c_str(), name);
        if (!here && !work->reached && !was_looked)
        {
            return fail(game, DeviceGameFailure::save_unknown, nullptr);
        }
        DeviceGameAnswer answer = here || !work->reached ? DeviceGameAnswer::ok : bring_save(work, folder, name);
        if (answer != DeviceGameAnswer::ok)
        {
            return fail(game, answer == DeviceGameAnswer::cancelled ? DeviceGameFailure::cancelled
                                                                    : DeviceGameFailure::save_failed, nullptr);
        }
    }
    bool new_look = !was_looked && !request->saves.empty();   // (START WITHOUT IT is an answer too: not asked again)
    if (new_look)
    {
        looked->push_back(whose);
    }
    if (!work->copy.complete || new_look)
    {
        work->copy.complete = true;   // only now: without its save, a start with the device away would lose it
        if (!content_cache_source_save(&work->copy))
        {
            return fail(game, DeviceGameFailure::cache_failed, nullptr);
        }
    }
    content_cache_mark_used(work->copy.path.c_str());
    std::lock_guard<std::mutex> guard(game->lock);
    game->status.content_path = content_path;
    game->status.own_folder = own_folder;
    game->status.offline = work->offline;
    game->status.save_copied = work->save_copied;
    return true;
}

// The game as the other device has it now. False with `answer` when it
// couldn't be asked, or isn't there.
static bool look_there(Work* work, double seconds, DeviceGameAnswer* answer)
{
    DeviceGame* game = work->game;
    *answer = game->source.connect(game->source.user, seconds, &game->cancel);
    if (*answer != DeviceGameAnswer::ok)
    {
        return false;
    }
    set_step(game, DeviceGameStep::looking);
    const std::vector<NetShareEntry>* entries = nullptr;
    *answer = remote_folder(work, work->remote_folder, &entries);
    work->reached = *answer != DeviceGameAnswer::away;
    if (*answer != DeviceGameAnswer::ok)
    {
        return false;
    }
    const NetShareEntry* entry = find_file(entries, work->main_name);
    if (entry == nullptr)
    {
        *answer = DeviceGameAnswer::not_found;
        return false;
    }
    std::string above;
    ContentCacheSource* copy = &work->copy;
    copy->origin = work->origin;
    copy->device_name = work->request->device_name;
    split_path(work->remote_folder, &above, &copy->folder);
    copy->path = content_cache_source_path(work->request->cache.c_str(), work->origin.c_str(), entry->size, entry->mtime);
    if (!content_cache_source_load(copy->path.c_str(), &work->before) || work->before.origin != work->origin)
    {
        work->before = ContentCacheSource();
    }
    copy->saves_looked = work->before.saves_looked;
    add_file(work, work->main_name, entry);
    return true;
}

static bool run_steps(DeviceGame* game)
{
    std::vector<std::string> no_names;
    Work work;
    work.game = game;
    work.request = &game->request;
    if (!read_address(&work))
    {
        return fail(game, DeviceGameFailure::not_found, nullptr);
    }
    const char* cache = work.request->cache.c_str();
    ContentCacheSource cached;
    bool have = content_cache_source_find(cache, work.origin.c_str(), &cached);
    DeviceGameAnswer answer = DeviceGameAnswer::ok;
    if (!look_there(&work, have ? CONNECT_SECONDS_CACHED : CONNECT_SECONDS, &answer))
    {
        if (!have || answer == DeviceGameAnswer::cancelled)
        {
            return fail_answer(game, answer, work.main_name);
        }
        host_log(LogLevel::info, "Device game: %s can't be looked at, its copy here starts",
                 device_address_log_path(work.origin.c_str()));
        work.copy = cached;
        work.offline = true;
        return finish(&work);
    }
    content_cache_mark_used(work.copy.path.c_str());
    if (!work.request->file_only && !gather_files(&work))
    {
        if (game->cancel || !content_cache_source_ready(&work.before))
        {
            return false;
        }
        // One of its files is gone there, or the connection is: all of it is here.
        {
            std::lock_guard<std::mutex> guard(game->lock);
            work.reached = game->status.failure != DeviceGameFailure::away;
        }
        fail(game, DeviceGameFailure::none, &no_names);
        work.copy = work.before;
        work.offline = true;
        return finish(&work);
    }
    return copy_files(&work) && finish(&work);
}

static void run(DeviceGame* game)
{
    bool ready = run_steps(game);
    {
        std::lock_guard<std::mutex> guard(game->lock);
        game->status.step = ready ? DeviceGameStep::ready : DeviceGameStep::failed;
    }
    host_log(LogLevel::info, "Device game: %s %s", device_address_log_path(game->request.address.c_str()), ready ? "is ready" : "isn't ready");
    // The cache reads with SDL on this thread, which SDL didn't start: its
    // per-thread data (the error buffer) is freed only when asked.
    SDL_CleanupTLS();
    game->done = true;
}

void device_game_stop(DeviceGame* game)
{
    game->cancel = true;
    if (game->worker.joinable())
    {
        game->worker.join();
    }
    game->status = DeviceGameStatus();   // no worker: no lock needed
}

void device_game_start(DeviceGame* game, const DeviceGameSource* source, const DeviceGameRequest* request)
{
    device_game_stop(game);
    game->source = *source;
    game->request = *request;
    game->copied_before = 0;
    game->copied_now = 0;
    game->cancel = false;
    game->done = false;
    game->status.step = DeviceGameStep::connecting;
    game->worker = std::thread(run, game);
}

void device_game_status(DeviceGame* game, DeviceGameStatus* status)
{
    std::lock_guard<std::mutex> guard(game->lock);
    *status = game->status;
    if (status->step == DeviceGameStep::copying)
    {
        status->copied = std::min(game->copied_before + game->copied_now, status->total);
    }
}

bool device_game_busy(const DeviceGame* game)
{
    return game->worker.joinable() && !game->done;
}

void device_game_cancel(DeviceGame* game)
{
    game->cancel = true;
}

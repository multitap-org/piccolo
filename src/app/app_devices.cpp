// Games that live on another device: bringing them here before they start,
// and LOAD GAME's listings of that device's folders (app_devices.h).

#include "app_devices.h"

#include "app.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "content_archive.h"
#include "content_cache_source.h"
#include "core_session.h"
#include "device_address.h"
#include "device_saves.h"
#include "file_picker.h"
#include "host_fs.h"
#include "libretro_host.h"
#include "net_share_link.h"
#include "net_trust.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"

#include "app_cache.h"
#include "app_files.h"
#include "app_game.h"
#include "app_load.h"
#include "app_save_file.h"
#include "app_share.h"

// A cartridge over the home network is here before anyone would read the
// window: it shows only when the copy takes longer than this.
constexpr uint64_t SHOW_AFTER_MS = 500;

// --- The connection ---------------------------------------------------------

// With networking off, or FILE MANAGER in the middle of a copy: nobody is
// asked, so only a copy that is here starts.
static DeviceGameAnswer nobody_connects(void*, double, const std::atomic<bool>*)
{
    return DeviceGameAnswer::away;
}

// FILE MANAGER has a copy going (or waiting): connecting to another device would end it.
static bool link_copies(App* app)
{
    if (!net_share_link_started(&app->share.link))
    {
        return false;
    }
    NetShareProgress progress;
    NetShareClientCopy copy;
    uint32_t queued = 0;
    net_share_link_progress(&app->share.link, &progress, &copy, &queued);
    return progress.role != NetShareRole::none || queued > 0;
}

// Is any device paired that can have games? Read from the list's file while
// nothing runs the connection: LOAD GAME must not turn the network on, nor make
// this device's key, for nobody.
static bool any_paired(const App* app)
{
    std::string path = app->paths.settings + "/" + NET_DEVICES_FILE;
    NetTrust trust;
    bool any = false;
    if (!app->paths.settings.empty() && net_trust_load(&trust, path.c_str()))
    {
        for (size_t i = 0; i < trust.devices.size(); i++)
        {
            any = any || trust.devices[i].kind != NetAppKind::piccoletto;
        }
    }
    return any;
}

static bool link_for_devices(App* app)
{
    return net_share_link_started(&app->share.link) || (any_paired(app) && start_share_link(app));
}

static DeviceGameSource source_for(App* app, const uint8_t* key)
{
    device_browse_stop(&app->devices.browse);   // one connection, one worker on it: `link` is about to change
    DeviceGameSource nobody;
    nobody.connect = nobody_connects;
    app->devices.link_busy = link_copies(app);
    if (app->devices.link_busy || !link_for_devices(app))
    {
        return nobody;
    }
    app->devices.link.link = &app->share.link;
    std::memcpy(app->devices.link.key, key, NET_KEY_SIZE);
    app->devices.link.beacon = settings_get_text(&app->settings, PICCOLO_NET_BEACON);
    return device_game_link_source(&app->devices.link);
}

// The device's name: as it is paired, else as it was when the copy here came.
static std::string name_of(App* app, const uint8_t* key, const char* address)
{
    if (net_share_link_started(&app->share.link))
    {
        net_share_link_status(&app->share.link, &app->share.status);
        for (size_t i = 0; i < app->share.status.paired_devices.size(); i++)
        {
            if (std::memcmp(app->share.status.paired_devices[i].key, key, NET_KEY_SIZE) == 0)
            {
                return app->share.status.paired_devices[i].name;
            }
        }
    }
    ContentCacheSource copy;
    return content_cache_source_find(app->session.cache_directory, address, &copy) ? copy.device_name : std::string();
}

// --- Starting ---------------------------------------------------------------

static void begin(App* app, bool without_save)
{
    AppDevices* devices = &app->devices;
    const char* address = devices->choice.content_path;
    uint8_t key[NET_KEY_SIZE] = {};
    device_address_key(address, key);
    app_cache_wait(app);
    DeviceGameSource source = source_for(app, key);
    devices->device_name = name_of(app, key, content_file(address).c_str());

    char core[256] = {};
    char game[LIBRETRO_PATH_MAX] = {};
    libretro_core_short_name(devices->choice.core_path, core, sizeof(core));
    content_archive_game_name(address, game, sizeof(game));

    DeviceGameRequest request;
    request.address = address;
    request.device_name = devices->device_name;
    request.core = core;
    request.cache = app->session.cache_directory;
    request.cache_max = piccolo_settings_cache_limit(&app->settings);
    request.keep = app_cache_open_games(app);
    request.saves = app->session.saves_directory;
    request.saves_folder = core_session_saves_folder(saves_scope(app), core, game);
    request.saves_record = app->paths.settings + "/" + DEVICE_SAVES_FILE;
    request.without_save = without_save;
    request.file_only = devices->file_only;
    devices->status = DeviceGameStatus();
    devices->status.step = DeviceGameStep::connecting;
    devices->began_ms = SDL_GetTicks();
    devices->rate_ms = devices->began_ms;
    devices->rate_bytes = 0;
    devices->rate_kbps = 0;
    devices->free_bytes = 0;
    devices->waiting = true;
    device_game_start(&devices->game, &source, &request);
}

// What waited is given up: another start came, or CANCEL. RESTART's wish goes
// with it. (A start another device asked for never waits here: it picks from
// this device's own games.)
static void forget_waiting(App* app)
{
    if (app->devices.waiting)
    {
        if (app->devices.file_only && !app->devices.to_load)
        {
            file_picker_give_archive(&app->settings_state.picker, app->devices.choice.content_path, "");   // it didn't come
        }
        device_game_stop(&app->devices.game);
        app->devices.waiting = false;
        app->devices.resume_skip = false;
    }
}

// What `choice` starts is here already: it just came, it is what runs (HARD
// RESET), or SAFE START asked about it meanwhile. With that core: another one
// may have a save there that nobody looked for, and a folder of its own here.
// (Its file is looked for: the user may have deleted it, and then it is
// brought again.)
static bool is_here(const App* app, const FilePickerChoice* choice)
{
    const AppDevices* devices = &app->devices;
    return devices->here_address == choice->content_path && devices->here_core == choice->core_path &&
           host_fs_exists(content_file(devices->here_path.c_str()).c_str()) &&
           (devices->here_fresh || app->files.safe_start_confirmed || app->save_file.confirmed ||
            (game_running(app) && app->files.marker_content_path == choice->content_path &&
             app->files.marker_core_path == choice->core_path));
}

// At the top of the loop, with a start to do: true when it waits for its files
// first (app_devices_update asks for it again once they are here).
bool app_devices_take_start(App* app, const FilePickerChoice* choice)
{
    AppDevices* devices = &app->devices;
    forget_waiting(app);
    if (!device_address_is(choice->content_path))
    {
        return false;
    }
    if (is_here(app, choice))
    {
        devices->here_fresh = false;
        return false;
    }
    devices->choice = *choice;
    devices->file_only = false;
    devices->resume_skip = app->savestates.resume_skip;
    app->savestates.resume_skip = false;   // (the next start's, if this one never comes)
    begin(app, false);
    return true;
}

// Everything is here: the start goes on from the next loop.
static void arrived(App* app)
{
    AppDevices* devices = &app->devices;
    device_game_stop(&devices->game);   // (it ended: nothing to wait for)
    devices->waiting = false;
    if (devices->file_only && devices->to_load)
    {
        std::string address = devices->choice.content_path;
        app_load_content(app, address.c_str(), devices->status.content_path.c_str());
        return;
    }
    if (devices->file_only)
    {
        file_picker_give_archive(&app->settings_state.picker, devices->choice.content_path, devices->status.content_path.c_str());
        return;
    }
    devices->here_address = devices->choice.content_path;
    devices->here_core = devices->choice.core_path;
    devices->here_path = devices->status.content_path;
    devices->here_folder = devices->status.own_folder;
    devices->here_device_name = devices->device_name;
    devices->here_fresh = true;
    if (devices->status.save_copied)
    {
        app_save_file_from_device(app, &devices->choice, devices->device_name.c_str());
    }
    app->savestates.resume_skip = devices->resume_skip;
    devices->resume_skip = false;
    app->game.pending_start = devices->choice;
    app->game.has_pending_start = true;
}

static void follow_rate(AppDevices* devices)
{
    uint64_t now = SDL_GetTicks();
    if (devices->status.step != DeviceGameStep::copying || devices->status.copied < devices->rate_bytes)
    {
        devices->rate_ms = now;
        devices->rate_bytes = devices->status.copied;
    }
    else if (now - devices->rate_ms >= 1000)
    {
        uint64_t bytes = devices->status.copied - devices->rate_bytes;
        devices->rate_kbps = static_cast<uint32_t>(bytes * 8 / (now - devices->rate_ms));
        devices->rate_ms = now;
        devices->rate_bytes = devices->status.copied;
    }
}

// Every loop, before the starts.
void app_devices_update(App* app)
{
    AppDevices* devices = &app->devices;
    if (!devices->waiting || devices->status.step == DeviceGameStep::failed)
    {
        return;   // (failed: the window waits for an answer)
    }
    device_game_status(&devices->game, &devices->status);
    follow_rate(devices);
    if (devices->status.step == DeviceGameStep::ready)
    {
        arrived(app);
    }
    else if (devices->status.step == DeviceGameStep::failed)
    {
        if (devices->status.failure == DeviceGameFailure::no_space)
        {
            host_fs_free_space(app->session.cache_directory, &devices->free_bytes);
        }
        if (devices->status.failure == DeviceGameFailure::cancelled)
        {
            forget_waiting(app);
        }
    }
}

void app_devices_cancel(App* app)
{
    forget_waiting(app);
}

// The file a content path is here, for what reads it: the path itself, or, for
// a game of another device, its copy in the cache. Its address again when
// there is none (nothing opens it then).
std::string app_devices_file(const App* app, const char* content_path)
{
    if (!device_address_is(content_path))
    {
        return content_path;
    }
    if (app->devices.here_address == content_path)
    {
        return app->devices.here_path;
    }
    std::string file = content_file(content_path);   // (the archive, for a game inside one)
    ContentCacheSource copy;
    if (!content_cache_source_find(app->session.cache_directory, file.c_str(), &copy))
    {
        return content_path;
    }
    return content_cache_source_file(&copy, 0) + (content_path + file.size());   // with its "#<inside>"
}

// The folder of its own a game's saves and states have ("": the ordinary ones),
// with the core that starts it: app_devices_take_start lets a start go on only
// with the core these files came for.
const char* app_devices_own_folder(const App* app, const char* content_path)
{
    return app->devices.here_address == content_path ? app->devices.here_folder.c_str() : "";
}

// --- LOAD GAME --------------------------------------------------------------

// Every device we paired with that can have games, and if it can be reached.
static void list_devices(App* app, std::vector<FilePickerDevice>* devices)
{
    devices->clear();
    net_share_link_status(&app->share.link, &app->share.status);
    const NetShareLinkStatus* status = &app->share.status;
    for (size_t i = 0; i < status->paired_devices.size(); i++)
    {
        const NetTrustedDevice* paired = &status->paired_devices[i];
        if (paired->kind == NetAppKind::piccoletto)
        {
            continue;   // a phone's gamepad: no games in it
        }
        FilePickerDevice device;
        device.name = paired->name;
        device.address = device_address_prefix(paired->key);
        device.address.pop_back();   // the device alone, without the '/'
        Str state = Str::picker_not_connected;
        for (size_t f = 0; f < status->found.size(); f++)
        {
            const NetFoundDevice* found = &status->found[f];
            if (found->key_id_known && std::memcmp(found->key_id, paired->key, NET_DISCOVERY_KEY_ID_SIZE) == 0)
            {
                state = Str::picker_on_network;
            }
        }
        if (state == Str::picker_not_connected && i < status->paired_online.size() && status->paired_online[i] != 0)
        {
            state = Str::net_online;
        }
        device.lit = state != Str::picker_not_connected;
        device.state = piccolo_text(&app->strings, state);
        devices->push_back(device);
    }
}

static const ContentCacheSource* copy_of(const std::vector<ContentCacheSource>* copies, const std::string* address)
{
    for (size_t i = 0; i < copies->size(); i++)
    {
        if ((*copies)[i].origin == *address)
        {
            return &(*copies)[i];
        }
    }
    return nullptr;
}

// What was listed, as LOAD GAME shows it: a device's root has only its game
// folders (not its saves or states).
static void listed_entries(const DeviceBrowseStatus* listed, const std::vector<ContentCacheSource>* copies,
                           std::vector<FilePickerRemoteFile>* entries)
{
    bool root = listed->address.find('/') == std::string::npos;
    for (size_t i = 0; i < listed->entries.size(); i++)
    {
        const NetShareEntry* entry = &listed->entries[i];
        if (root && entry->kind != NetShareKind::games)
        {
            continue;
        }
        FilePickerRemoteFile file;
        file.name = entry->name;
        file.folder = entry->kind != NetShareKind::file;
        file.address = listed->address + "/" + entry->name;
        file.size = entry->size;
        file.cached = !file.folder && copy_of(copies, &file.address) != nullptr;
        entries->push_back(file);
    }
}

// The device is away: every game of it that can start from the cache.
static void cached_entries(const std::vector<ContentCacheSource>* copies, std::vector<FilePickerRemoteFile>* entries)
{
    for (size_t i = 0; i < copies->size(); i++)
    {
        const ContentCacheSource* copy = &(*copies)[i];
        FilePickerRemoteFile file;
        size_t slash = copy->origin.rfind('/');
        file.name = slash == std::string::npos ? copy->origin : copy->origin.substr(slash + 1);
        file.address = copy->origin;
        for (size_t f = 0; f < copy->files.size(); f++)
        {
            file.size += copy->files[f].size;
        }
        file.cached = true;
        entries->push_back(file);
    }
}

static void give_folder(App* app, const DeviceBrowseStatus* listed)
{
    uint8_t key[NET_KEY_SIZE] = {};
    std::vector<ContentCacheSource> copies;
    if (device_address_key(listed->address.c_str(), key))
    {
        content_cache_source_list(app->session.cache_directory, device_address_prefix(key).c_str(), &copies);
    }
    std::vector<FilePickerRemoteFile> entries;
    FilePickerRemoteState state = FilePickerRemoteState::listed;
    switch (listed->answer)
    {
        case DeviceGameAnswer::ok:
            listed_entries(listed, &copies, &entries);
            break;
        case DeviceGameAnswer::not_allowed:
            state = FilePickerRemoteState::refused;
            break;
        case DeviceGameAnswer::not_found:
            state = FilePickerRemoteState::not_found;
            break;
        case DeviceGameAnswer::away:
        case DeviceGameAnswer::failed:
        case DeviceGameAnswer::no_space:   // (not a listing's)
        case DeviceGameAnswer::cancelled:
            state = app->devices.link_busy ? FilePickerRemoteState::busy : FilePickerRemoteState::away;
            cached_entries(&copies, &entries);
            break;
    }
    file_picker_give_folder(&app->settings_state.picker, listed->address.c_str(), state, &entries);
}

// An archive to look inside, for LOAD GAME or for FILE MANAGER's LOAD
// (`to_load`): only its file, no save, no start.
void app_devices_bring_archive(App* app, const char* address, bool to_load)
{
    forget_waiting(app);
    app->devices.choice = FilePickerChoice{};
    std::snprintf(app->devices.choice.content_path, sizeof(app->devices.choice.content_path), "%s", address);
    app->devices.file_only = true;
    app->devices.to_load = to_load;
    begin(app, false);
}

// Where LOAD GAME opens, for the folder it was last in: one inside another
// device's archive only while the archive is here. Else the folder it is in:
// opening LOAD GAME must not bring a whole archive nobody picked.
std::string app_devices_open_folder(const App* app, const char* folder)
{
    std::string archive = content_file(folder);
    ContentCacheSource copy;
    if (!device_address_is(folder) || archive == folder ||
        content_cache_source_find(app->session.cache_directory, archive.c_str(), &copy))
    {
        return folder;
    }
    return archive.substr(0, archive.rfind('/'));
}

// Every loop, before LOAD GAME's listing: the devices in FOLDER, and the
// folder or the archive it waits for.
void app_devices_picker(App* app)
{
    AppDevices* devices = &app->devices;
    FilePicker* picker = &app->settings_state.picker;
    if (!picker->open || !picker->remote.offered)
    {
        device_browse_stop(&devices->browse);   // closed meanwhile (nothing, when it isn't looking)
        devices->browsed.clear();
        devices->picker_seen = false;
        return;
    }
    if (!devices->picker_seen)
    {
        devices->picker_seen = true;   // once each time it opens: a file is read
        link_for_devices(app);
    }
    if (net_share_link_started(&app->share.link))
    {
        net_share_link_set_beacon(&app->share.link, settings_get_text(&app->settings, PICCOLO_NET_BEACON));
        list_devices(app, &picker->remote.devices);
    }
    const char* archive = file_picker_wanted_archive(picker);
    if (archive != nullptr && !(devices->waiting && devices->file_only))
    {
        std::string address = archive;
        app_devices_bring_archive(app, address.c_str(), false);
    }
    if (picker->remote.state == FilePickerRemoteState::busy && !link_copies(app))
    {
        file_picker_ask_again(picker);
    }
    const char* folder = file_picker_wanted_folder(picker);
    if (folder == nullptr || device_game_busy(&devices->game))
    {
        return;
    }
    if (devices->browsed != folder)
    {
        uint8_t key[NET_KEY_SIZE] = {};
        device_address_key(folder, key);
        DeviceGameSource source = source_for(app, key);
        devices->browsed = folder;
        device_browse_start(&devices->browse, &source, folder);
        return;
    }
    DeviceBrowseStatus listed;
    device_browse_take(&devices->browse, &listed);
    if (listed.step == DeviceBrowseStep::done || listed.step == DeviceBrowseStep::failed)
    {
        devices->browsed.clear();
        give_folder(app, &listed);
    }
    else if (listed.step == DeviceBrowseStep::idle)
    {
        devices->browsed.clear();   // (a game's copy stopped it: asked again)
    }
}

// --- The connection, for FILE MANAGER ---------------------------------------

// A worker has the connection: its listings and copies aren't FILE MANAGER's.
bool app_devices_busy(const App* app)
{
    return device_game_busy(&app->devices.game) || device_browse_busy(&app->devices.browse);
}

// Before the connection stops, and at exit.
void app_devices_stop(App* app)
{
    forget_waiting(app);
    device_browse_stop(&app->devices.browse);
}

// --- Its window -------------------------------------------------------------

bool app_devices_window_open(const App* app)
{
    const AppDevices* devices = &app->devices;
    return devices->waiting && (devices->status.step == DeviceGameStep::failed ||
                                SDL_GetTicks() - devices->began_ms >= SHOW_AFTER_MS);
}

void app_devices_window_state(const App* app, DeviceGameWindowState* state)
{
    const AppDevices* devices = &app->devices;
    char game[LIBRETRO_PATH_MAX] = {};
    content_archive_game_name(devices->choice.content_path, game, sizeof(game));
    DeviceGameWindowFacts facts;
    facts.status = &devices->status;
    facts.game = game;
    facts.device = devices->device_name;
    facts.link_busy = devices->link_busy;
    facts.rate_kbps = devices->rate_kbps;
    facts.free_bytes = devices->free_bytes;
    device_game_window_state(state, &facts, &app->strings);
}

void app_devices_window_apply(App* app, const DeviceGameWindowAction* action)
{
    if (!app->devices.waiting)
    {
        return;
    }
    switch (action->answer)
    {
        case DeviceGameAnswered::none:
            break;
        case DeviceGameAnswered::cancel:
            forget_waiting(app);
            break;
        case DeviceGameAnswered::again:
            begin(app, false);
            break;
        case DeviceGameAnswered::without_save:
            begin(app, true);
            break;
    }
}

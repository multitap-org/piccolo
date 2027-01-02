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
#include "host_fs.h"
#include "libretro_host.h"
#include "net_share_link.h"
#include "piccolo_settings.h"

#include "app_cache.h"
#include "app_files.h"
#include "app_game.h"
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

static DeviceGameSource source_for(App* app, const uint8_t* key)
{
    DeviceGameSource nobody;
    nobody.connect = nobody_connects;
    app->devices.link_busy = link_copies(app);
    if (app->devices.link_busy || !start_share_link(app))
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
    device_browse_stop(&devices->browse);   // one connection, one worker on it
    DeviceGameSource source = source_for(app, key);
    devices->device_name = name_of(app, key, content_file(address).c_str());

    char core[256] = {};
    char game[LIBRETRO_PATH_MAX] = {};
    char folder[LIBRETRO_PATH_MAX] = {};
    libretro_core_short_name(devices->choice.core_path, core, sizeof(core));
    content_archive_game_name(address, game, sizeof(game));
    core_session_folder_name(address, folder, sizeof(folder));

    DeviceGameRequest request;
    request.address = address;
    request.device_name = devices->device_name;
    request.core = core;
    request.cache = app->session.cache_directory;
    request.cache_max = piccolo_settings_cache_limit(&app->settings);
    if (game_running(app))
    {
        request.keep.push_back(app->session.host->content_path);
    }
    request.saves = app->session.saves_directory;
    request.saves_folder = core_session_saves_folder(saves_scope(app), core, folder, game);
    request.saves_record = app->paths.settings + "/device_saves.cfg";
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
        device_game_stop(&app->devices.game);
        app->devices.waiting = false;
        app->devices.resume_skip = false;
    }
}

// The game `content_path` is here already: it just came, it is the one that
// runs (HARD RESET), or SAFE START asked about it meanwhile.
static bool is_here(const App* app, const char* content_path)
{
    const AppDevices* devices = &app->devices;
    return devices->here_address == content_path &&
           (devices->here_fresh || app->files.safe_start_confirmed ||
            (game_running(app) && app->files.marker_content_path == content_path));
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
    if (is_here(app, choice->content_path))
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
    devices->here_address = devices->choice.content_path;
    devices->here_path = devices->status.content_path;
    devices->here_folder = devices->status.own_folder;
    devices->here_fresh = true;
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

// The folder of its own a game's saves and states have ("": the ordinary ones).
const char* app_devices_own_folder(const App* app, const char* content_path)
{
    return app->devices.here_address == content_path ? app->devices.here_folder.c_str() : "";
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

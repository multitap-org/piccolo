// GAME CACHE: counting and clearing it off the main thread (app_cache.h).

#include "app_cache.h"

#include "app.h"

#include <string>
#include <vector>

#include <SDL3/SDL_thread.h>

#include "content_cache.h"
#include "piccolo_settings.h"
#include "settings_window.h"

#include "app_devices.h"
#include "app_game.h"
#include "app_menus.h"

static void count(AppCache* cache, std::string folder)
{
    cache->bytes = content_cache_size(folder.c_str());
    SDL_CleanupTLS();   // SDL's per-thread data: it didn't start this thread
    cache->ended = true;
}

static void trim(AppCache* cache, std::string folder, uint64_t most, std::vector<std::string> keep)
{
    cache->bytes = content_cache_trim(folder.c_str(), most, &keep);
    SDL_CleanupTLS();
    cache->ended = true;
}

// Its worker is free. (Joined here: it has ended, so this doesn't wait.)
static bool take_worker(AppCache* cache)
{
    if (!cache->ended)
    {
        return false;
    }
    if (cache->worker.joinable())
    {
        cache->worker.join();
        cache->known = true;
    }
    return true;
}

// Something is being put in the cache (Andrés, 2027-01-02: "no permitimos clear
// mientras hay una operacion de copia"): a game of another device, or a LINK
// CABLE room's other game, taken out of an archive. Nothing is thrown out
// meanwhile, by CLEAR or by SIZE LIMIT. (A game extracted to start is done on
// the main thread, where no trim can begin.)
static bool filling(const App* app)
{
    return device_game_busy(&app->devices.game) || game_finder_busy(&app->rollback.finder) ||
           game_finder_busy(&app->join.host_game);
}

std::vector<std::string> app_cache_open_games(App* app)
{
    std::vector<std::string> keep;
    if (filling(app))
    {
        keep.push_back(app->session.cache_directory);   // all of it: every trim's `keep` comes from here
    }
    if (game_running(app))
    {
        content_cache_keep_game(&keep, app->files.played_content_path.c_str(), app->session.host->content_path);
    }
    // The link cable's other consoles. One still starting has no loaded file to tell yet.
    for (uint32_t i = 0; i < APP_LINK_FOLLOWERS_MAX; i++)
    {
        const LinkConsole* console = &app->second.consoles[i];
        if (console->running)
        {
            const LibretroHost* host = app_second_host(app, i + 2);   // (1 is the game)
            content_cache_keep_game(&keep, console->game_path.c_str(), host != nullptr ? host->content_path : "");
        }
    }
    // A LINK CABLE room's other game, found here for its console: as its host, or as its guest.
    content_cache_keep_game(&keep, app->rollback.finder.path.c_str(), app->join.host_game.path.c_str());
    // A start that came and waits for an answer (SAFE START, a newer save).
    if ((app->game.has_pending_start || app_start_asks(app)) && !app->devices.here_path.empty())
    {
        content_cache_keep_game(&keep, app->devices.here_path.c_str(), app->devices.here_path.c_str());
    }
    return keep;
}

// Down to `most` bytes; the running game's files stay.
static void start_trim(App* app, uint64_t most)
{
    AppCache* cache = &app->cache;
    if (!take_worker(cache) || filling(app))
    {
        return;
    }
    std::vector<std::string> keep = app_cache_open_games(app);
    cache->ended = false;
    cache->trimmed = true;
    cache->worker = std::thread(trim, cache, std::string(app->session.cache_directory), most, keep);
}

// Once per loop: counted each time SETTINGS opens.
void app_cache_update(App* app)
{
    AppCache* cache = &app->cache;
    bool open = app->settings_state.settings_window.open;
    bool opened = open && !cache->was_open;
    bool closed = !open && cache->was_open;
    bool free = take_worker(cache);
    if (free && cache->trimmed)
    {
        cache->trimmed = false;
        refresh_recent_labels(app);
    }
    if (opened && !free)
    {
        return;   // (the last one still runs: again at the next loop)
    }
    cache->was_open = open;
    if (opened)
    {
        cache->known = false;
        cache->ended = false;
        cache->worker = std::thread(count, cache, std::string(app->session.cache_directory));
    }
    else if (closed && cache->known && cache->bytes > piccolo_settings_cache_limit(&app->settings))
    {
        start_trim(app, piccolo_settings_cache_limit(&app->settings));
    }
}

void app_cache_notes(const App* app, SettingsWindowNotes* notes)
{
    notes->cache_known = app->cache.known && app->cache.ended;
    notes->cache_bytes = app->cache.bytes;
    notes->cache_can_clear = notes->cache_known && notes->cache_bytes > 0 && !filling(app);
    notes->cache_game_running = game_running(app);
}

// CLEAR, once it was answered.
void app_cache_clear(App* app)
{
    start_trim(app, 0);
}

// Before a game puts files in the cache (a CLEAR still going would take them
// too), and at exit: one pass over its folders at most.
void app_cache_wait(App* app)
{
    if (app->cache.worker.joinable())
    {
        app->cache.worker.join();
        app->cache.known = true;
    }
}

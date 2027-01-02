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

// Down to `most` bytes; the running game's files stay. Not while a game is
// coming from another device: its files aren't a whole copy yet.
static void start_trim(App* app, uint64_t most)
{
    AppCache* cache = &app->cache;
    if (!take_worker(cache) || app_devices_busy(app))
    {
        return;
    }
    std::vector<std::string> keep;
    if (game_running(app))
    {
        keep.push_back(app->session.host->content_path);
    }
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
    notes->cache_can_clear = notes->cache_known && notes->cache_bytes > 0 && !app_devices_busy(app);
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

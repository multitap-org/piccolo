#pragma once

// SETTINGS > GENERAL > GAME CACHE (Andrés, 2027-01-01): what the cache holds
// (content_cache.h), CLEAR, and a smaller SIZE LIMIT taking effect when
// SETTINGS closes. Each reads every folder of the cache, so it's done on a
// thread of its own, one at a time. Nothing is thrown out while something is
// being put in the cache. (app_cache.cpp.)

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

struct App;
struct SettingsWindowNotes;

struct AppCache
{
    std::thread           worker;
    std::atomic<bool>     ended{true};
    std::atomic<uint64_t> bytes{0};
    bool                  known = false;      // `bytes` was counted since SETTINGS opened
    bool                  trimmed = false;    // the last pass took copies away: RECENT looks again
    bool                  was_open = false;   // SETTINGS, last loop
};

void app_cache_update(App* app);
void app_cache_notes(const App* app, SettingsWindowNotes* notes);
void app_cache_clear(App* app);
void app_cache_wait(App* app);
// What the games open now use in the cache: never thrown out (content_cache_trim's
// `keep`). The whole cache while something is being put in it.
std::vector<std::string> app_cache_open_games(App* app);

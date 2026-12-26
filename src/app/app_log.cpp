// SETTINGS > GENERAL > LOGGING (app_log.h).

#include "app_log.h"

#include <cstdio>

#include <SDL3/SDL.h>

#include "app.h"
#include "host_log.h"
#include "piccolo_settings.h"

// Windows' debug build (piccolo-debug.exe): the log file always, whatever LOG
// TO FILE says, under its own name next to the normal piccolo's (Andrés, 2026-12-25).
#if defined(PICCOLO_WINDOWS_DEBUG)
constexpr bool ALWAYS_TO_FILE = true;
constexpr const char* LOG_FILE = "/piccolo-debug.log";
#else
constexpr bool ALWAYS_TO_FILE = false;
constexpr const char* LOG_FILE = "/piccolo.log";
#endif

static const char* priority_name(SDL_LogPriority priority)
{
    switch (priority)
    {
        case SDL_LOG_PRIORITY_TRACE:    return "trace";
        case SDL_LOG_PRIORITY_VERBOSE:  return "verbose";
        case SDL_LOG_PRIORITY_DEBUG:    return "debug";
        case SDL_LOG_PRIORITY_INFO:     return "info";
        case SDL_LOG_PRIORITY_WARN:     return "warn";
        case SDL_LOG_PRIORITY_ERROR:    return "error";
        case SDL_LOG_PRIORITY_CRITICAL: return "critical";
        default:                        break;
    }
    return "?";
}

// Every SDL_Log line: where SDL writes it (stderr, logcat), and the log file
// while one is open (host_log does nothing without one). Any thread.
static void SDLCALL output(void* data, int category, SDL_LogPriority priority, const char* message)
{
    const AppLog* log = static_cast<const AppLog*>(data);
    if (log->default_output != nullptr)
    {
        log->default_output(log->default_data, category, priority, message);
    }
    char line[2048] = {};
    std::snprintf(line, sizeof(line), "[%s] %s", priority_name(priority), message);
    host_log_file_write(line);
}

static SDL_LogPriority sdl_priority(LogLevel level)
{
    switch (level)
    {
        case LogLevel::debug:   return SDL_LOG_PRIORITY_DEBUG;
        case LogLevel::info:    return SDL_LOG_PRIORITY_INFO;
        case LogLevel::warning: return SDL_LOG_PRIORITY_WARN;
        case LogLevel::error:   return SDL_LOG_PRIORITY_ERROR;
    }
    return SDL_LOG_PRIORITY_INFO;
}

void app_log_start(App* app)
{
    AppLog* log = &app->log;
    if (!log->installed)
    {
        SDL_GetLogOutputFunction(&log->default_output, &log->default_data);
        SDL_SetLogOutputFunction(output, log);
        log->installed = true;
    }
    if (!app->paths.root.empty())
    {
        log->file_path = app->paths.root + LOG_FILE;
    }
    app_log_apply(app);
}

void app_log_apply(App* app)
{
    AppLog* log = &app->log;
    LogLevel level = piccolo_settings_log_level(&app->settings);
    LogLevel core_level = LogLevel::warning;
    bool core_off = !piccolo_settings_core_log_level(&app->settings, &core_level);
    bool to_file = (ALWAYS_TO_FILE || settings_get_bool(&app->settings, PICCOLO_LOG_TO_FILE)) && !log->file_path.empty();
    if (!log->applied || log->level != static_cast<int32_t>(level))
    {
        host_log_set_min_level(level);
        SDL_SetLogPriorities(sdl_priority(level));   // (every category: Vulkan's validation too)
        log->level = static_cast<int32_t>(level);
    }
    if (!log->applied || log->core_level != static_cast<int32_t>(core_level) || log->core_off != core_off)
    {
        host_log_set_core_min_level(core_level, core_off);
        log->core_level = static_cast<int32_t>(core_level);
        log->core_off = core_off;
    }
    if (!log->applied || log->to_file != to_file)
    {
        if (to_file)
        {
            host_log_file_open(log->file_path.c_str());   // (a failure is logged; tried again only when turned on again)
        }
        else
        {
            host_log_file_close();
        }
        log->to_file = to_file;
    }
    log->applied = true;
}

void app_log_stop(App* app)
{
    AppLog* log = &app->log;
    if (log->installed)
    {
        SDL_SetLogOutputFunction(log->default_output, log->default_data);
        log->installed = false;
    }
    host_log_file_close();
}

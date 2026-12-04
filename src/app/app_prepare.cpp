#include "app_prepare.h"

#include <SDL3/SDL.h>

#include "app_assets.h"
#include "app_loop.h"
#include "bundled_files.h"
#include "loading_screen.h"
#include "retro_ui.h"

// PREPARING FILES shows only once the copy has taken this long: an ordinary
// start (nothing to copy) never flashes it.
constexpr uint64_t LOADING_SHOW_AFTER_MS = 200;

// What the thread does and hands back. Only `progress` and `finished` are
// read while it runs (atomics); the rest is read after SDL_WaitThread.
struct PrepareJob
{
    std::string        cores_directory;   // "": no cores to install (no piccolo folder)
    const char* const* folders = nullptr;
    uint32_t           count = 0;
    AppAssetsProgress  progress = {};
    SDL_AtomicInt      finished = {};
    std::string        shipped;           // app_assets_shipped_folder's answer
};

// "Start: <step> took N ms (at T ms)": T counts from SDL's start, which is
// where logcat's first piccolo line is.
void app_start_log(const char* step, uint64_t began_ns)
{
    uint64_t now_ns = SDL_GetTicksNS();
    SDL_Log("Start: %s took %llu ms (at %llu ms)", step, static_cast<unsigned long long>((now_ns - began_ns) / 1000000),
            static_cast<unsigned long long>(now_ns / 1000000));
}

static void run_job(PrepareJob* job)
{
    uint64_t began_ns = SDL_GetTicksNS();
    job->shipped = app_assets_shipped_folder_counted(job->folders, job->count, &job->progress);
    app_start_log("shipped files (asset copy)", began_ns);
    if (!job->cores_directory.empty())
    {
        began_ns = SDL_GetTicksNS();
        bundled_files_install_cores(job->cores_directory.c_str());   // before the catalog first looks
        app_start_log("bundled cores", began_ns);
    }
    SDL_SetAtomicInt(&job->finished, 1);
}

static int prepare_thread(void* data)
{
    run_job(static_cast<PrepareJob*>(data));
    return 0;
}

// One frame of PREPARING FILES. Events are only pumped, not taken: the loop
// handles them once piccolo is up (a link dropped, a quit). On Android the
// pump also blocks while the app is in the background.
static void draw_loading_frame(App* app, PrepareJob* job)
{
    if (!app_shell_begin_frame(&app->shell))
    {
        return;   // minimized: nothing to show
    }
    LoadingViewState state;
    loading_screen_state(&app->strings, SDL_GetAtomicInt(&job->progress.done), SDL_GetAtomicInt(&job->progress.total),
                         SDL_GetTicks(), &state);
    loading_screen_draw(&state, app->pixel_font);
    app_shell_acquire(&app->shell);
    uint32_t back = retro_ui_palette()->background;   // the screen's own color around it
    ClearColor background = {static_cast<float>((back >> 16) & 0xFFu) / 255.0f,
                             static_cast<float>((back >> 8) & 0xFFu) / 255.0f, static_cast<float>(back & 0xFFu) / 255.0f,
                             1.0f};
    app_shell_present(&app->shell, background);   // (a failure shows again in the loop's first frame)
}

// The shipped files' folder (app_assets_shipped_folder), with the copy and
// the bundled cores (into `cores_directory`; nullptr: none) done on a thread
// while the window shows PREPARING FILES after LOADING_SHOW_AFTER_MS. Where
// the loop can't wait (the browser, which copies nothing) or no thread
// starts, they run here, the window still.
std::string app_prepare_files(App* app, const char* cores_directory, const char* const* folders, uint32_t count)
{
    PrepareJob job;
    job.cores_directory = cores_directory != nullptr ? cores_directory : "";
    job.folders = folders;
    job.count = count;
    uint64_t began_ms = SDL_GetTicks();
    SDL_Thread* thread = app_loop_can_wait() ? SDL_CreateThread(prepare_thread, "prepare files", &job) : nullptr;
    if (thread == nullptr)
    {
        run_job(&job);
        return job.shipped;
    }
    bool shown = false;
    while (SDL_GetAtomicInt(&job.finished) == 0)
    {
        SDL_PumpEvents();
        if (SDL_GetTicks() - began_ms >= LOADING_SHOW_AFTER_MS)
        {
            if (!shown)
            {
                SDL_Log("Start: PREPARING FILES shown");
                shown = true;
            }
            draw_loading_frame(app, &job);   // paced by the display (vsync)
        }
        else
        {
            SDL_Delay(5);
        }
    }
    SDL_WaitThread(thread, nullptr);
    return job.shipped;
}

// Screenshots: RAW, GPU or BOTH, as PNGs, and their SNAP / SHUTTER (app_screenshots.h).

#include "app_screenshots.h"

#include "app.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "core_session.h"
#include "frame_pixel_format.h"
#include "host_fs.h"
#include "libretro_video.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "screen_effect_params.h"
#include "settings.h"
#include "video_output.h"

#include "app_files.h"
#include "app_game.h"

// ---------------------------------------------------------------------------
// Screenshots (GAME > SCREENSHOT, the screenshot hotkey; SETTINGS > GENERAL:
// SCREENSHOTS mode and folder). RAW copies the core's frame now; GPU asks
// video_output for the picture as shown, which comes back a frame or two
// later (collect_screenshots). PNGs are written on screenshot_writer's thread.
// Memory is only taken when one is taken, never per frame.
// ---------------------------------------------------------------------------

// "<folder>/<game> 2026-11-22 15-04-05<suffix>.png", with " (2)"... when that
// file is already there (two in one second).
static std::string screenshot_path(const App* app, const std::string* folder, const char* suffix)
{
    SDL_Time now = 0;
    SDL_DateTime date = {};
    char stamp[80] = "";
    if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &date, true))
    {
        std::snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d-%02d-%02d", date.year, date.month, date.day,
                      date.hour, date.minute, date.second);
    }
    const char* name = app->game.game_name;
    if (name[0] == '\0')
    {
        name = app->game.core_name[0] != '\0' ? app->game.core_name : "piccolo";   // a core without content
    }
    std::string base = *folder + "/" + name + " " + stamp + suffix;
    std::string path = base + ".png";
    for (uint32_t n = 2; n < 100 && host_fs_exists(path.c_str()); n++)
    {
        path = base + " (" + std::to_string(n) + ").png";
    }
    return path;
}

// A frame's pixel format as the screenshot writer names it (the writer also
// takes the GPU's formats, which a core's frame never has).
static ScreenshotPixels screenshot_pixels_for(FramePixelFormat format)
{
    switch (format)
    {
        case FramePixelFormat::rgb565:
            return ScreenshotPixels::rgb565;
        case FramePixelFormat::xrgb1555:
            return ScreenshotPixels::xrgb1555;
        case FramePixelFormat::xrgb8888:
            break;
    }
    return ScreenshotPixels::xrgb8888;
}

// The core's frame as the host keeps it (its own pixel format), copied.
static bool raw_screenshot(App* app, const std::string* path)
{
    const LibretroVideoFrame* video = &app->session.host->video;
    if (video->pixels == nullptr || video->width == 0 || video->height == 0)
    {
        return false;
    }
    ScreenshotImage image = {};
    image.width = video->width;
    image.height = video->height;
    image.pitch = video->width * video->bytes_per_pixel;
    image.format = screenshot_pixels_for(core_session_pixel_format(video->format));
    size_t size = static_cast<size_t>(image.pitch) * image.height;
    image.pixels = new uint8_t[size];
    std::memcpy(image.pixels, video->pixels, size);
    image.path = *path;
    return screenshot_writer_submit(&app->screenshots.writer, &image);
}

void take_screenshot(App* app)
{
    if (!game_running(app) || app->session.host == nullptr)
    {
        return;
    }
    if (app->screenshots.gpu_pending || screenshot_writer_busy(&app->screenshots.writer))
    {
        set_status(app, piccolo_text(&app->strings, Str::status_screenshot_busy));
        return;
    }
    std::string folder = folder_setting(app, PICCOLO_PATH_SCREENSHOTS, &app->paths.screenshots);
    if ((app->screenshots.writer.thread == nullptr && !screenshot_writer_create(&app->screenshots.writer)) ||
        folder.empty() || !host_fs_make_directories(folder.c_str()))
    {
        set_status(app, piccolo_text(&app->strings, Str::status_screenshot_failed));
        return;
    }
    const char* mode = settings_get(&app->settings, PICCOLO_SCREENSHOT_MODE, nullptr);
    bool both = std::strcmp(mode, "both") == 0;
    bool raw = both || std::strcmp(mode, "raw") == 0;
    bool gpu = both || !raw;
    std::string gpu_path = screenshot_path(app, &folder, both ? " gpu" : "");
    if (gpu && !video_output_request_capture(&app->picture.video))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Screenshot: no GPU capture here; saving the RAW frame instead");
        gpu = false;
        raw = true;
        both = false;
    }
    bool ok = true;
    if (raw)
    {
        std::string raw_path = screenshot_path(app, &folder, both ? " raw" : "");
        ok = raw_screenshot(app, &raw_path);
    }
    if (gpu)
    {
        app->screenshots.gpu_pending = true;
        app->screenshots.gpu_path = gpu_path;
    }
    if (!ok && !gpu)
    {
        set_status(app, piccolo_text(&app->strings, Str::status_screenshot_failed));
        return;
    }
    screen_effects_shutter(&app->screenshots.screen_effects, SDL_GetTicks());
}

// Every frame, after the GPU work is recorded: a GPU capture that came back
// goes to the writer; finished files go to the status line.
void collect_screenshots(App* app)
{
    if (!game_running(app))
    {
        app->screenshots.gpu_pending = false;   // the game closed first: its capture is dropped when it comes
    }
    VideoCapture capture = {};
    if (video_output_take_capture(&app->picture.video, &capture))
    {
        if (app->screenshots.gpu_pending)
        {
            ScreenshotImage image = {};
            image.pixels = capture.pixels;   // handed over: the writer frees it
            image.width = capture.width;
            image.height = capture.height;
            image.pitch = capture.pitch;
            image.format = capture.format == VideoCaptureFormat::bgra8 ? ScreenshotPixels::bgra8 : ScreenshotPixels::rgba8;
            image.path = app->screenshots.gpu_path;
            capture = VideoCapture{};
            screenshot_writer_submit(&app->screenshots.writer, &image);
            app->screenshots.gpu_pending = false;
        }
        video_capture_free(&capture);
    }
    else if (video_output_capture_lost(&app->picture.video))
    {
        // The pass couldn't run this frame (video_output.h): no capture will
        // come. Left pending, every later screenshot would be refused as busy.
        if (app->screenshots.gpu_pending)
        {
            app->screenshots.gpu_pending = false;
            set_status(app, piccolo_text(&app->strings, Str::status_screenshot_failed));
        }
    }
    ScreenshotResult result = {};
    while (screenshot_writer_poll(&app->screenshots.writer, &result))
    {
        if (!result.ok)
        {
            set_status(app, piccolo_text(&app->strings, Str::status_screenshot_failed));
            continue;
        }
        set_status(app, piccolo_text(&app->strings, Str::status_screenshot_saved));
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Screenshot: %s", result.path.c_str());
    }
}

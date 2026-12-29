#include "piccolo_window.h"

#include <cmath>

#include <SDL3/SDL.h>

#include "android_activity.h"
#include "app_window.h"   // app_window_rotate
#include "debug_ui.h"     // debug_ui_set_zoom
#include "piccolo_settings.h"
#include "platform.h"
#include "window_size.h"

// The room a window can have on its display, in pixels: the usable area
// (without task bars / panels) minus the window's own frame. `density` =
// pixels per window coordinate (HiDPI).
static bool usable_area(SDL_Window* window, uint32_t* width, uint32_t* height, float* density)
{
    SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    if (display == 0)
    {
        display = SDL_GetPrimaryDisplay();
    }
    SDL_Rect bounds = {};
    if (!SDL_GetDisplayUsableBounds(display, &bounds))
    {
        return false;
    }
    int top = 0;
    int left = 0;
    int bottom = 0;
    int right = 0;
    SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right);   // stays 0 where unknown
    *density = SDL_GetWindowPixelDensity(window);
    if (*density <= 0.0f)
    {
        *density = 1.0f;
    }
    int room_width = bounds.w - left - right;
    int room_height = bounds.h - top - bottom;
    if (room_width <= 0 || room_height <= 0)
    {
        return false;
    }
    *width = static_cast<uint32_t>(static_cast<float>(room_width) * *density);
    *height = static_cast<uint32_t>(static_cast<float>(room_height) * *density);
    return true;
}

// Sets the window's size from pixels.
static void set_window_pixels(SDL_Window* window, uint32_t width, uint32_t height, float density)
{
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED)
    {
        SDL_RestoreWindow(window);   // a maximized window ignores size requests
    }
    int window_width = static_cast<int>(std::lround(static_cast<float>(width) / density));
    int window_height = static_cast<int>(std::lround(static_cast<float>(height) / density));
    SDL_SetWindowSize(window, window_width, window_height);
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Window: %ux%u pixels", width, height);
}

// How much of the saved rectangle must lie on a display to put the window
// there: less and it could not be grabbed (a monitor unplugged since).
static constexpr int32_t RESTORE_MIN_VISIBLE = 64;

// The usable bounds of the display the saved rectangle belongs to, and whether
// at least RESTORE_MIN_VISIBLE pixels each way of it are inside them.
static bool saved_rect_on_display(const PiccoloWindow* state, SDL_Rect* usable)
{
    SDL_Rect saved = {state->saved_x, state->saved_y, state->saved_width, state->saved_height};
    if (saved.w < RESTORE_MIN_VISIBLE)
    {
        saved.w = RESTORE_MIN_VISIBLE;   // no size saved (not FIXED): its corner is what counts
    }
    if (saved.h < RESTORE_MIN_VISIBLE)
    {
        saved.h = RESTORE_MIN_VISIBLE;
    }
    SDL_DisplayID display = SDL_GetDisplayForRect(&saved);
    if (display == 0 || !SDL_GetDisplayUsableBounds(display, usable))
    {
        return false;
    }
    SDL_Rect common = {};
    if (!SDL_GetRectIntersection(&saved, usable, &common))
    {
        return false;
    }
    return common.w >= RESTORE_MIN_VISIBLE && common.h >= RESTORE_MIN_VISIBLE;
}

// KMS/DRM (SDL's kmsdrm driver: no X11 or Wayland, straight on the
// console): always full screen at the display's own mode. A window there
// is the whole screen anyway, and SDL sets the display to the mode closest
// to the window's size, so the window modes would keep changing the
// screen's resolution (a new size for every game).
bool piccolo_window_kms_drm()
{
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver != nullptr && SDL_strcmp(driver, "kmsdrm") == 0;
}

void piccolo_window_zoom_phone(PiccoloWindow* state, SDL_Window* window, int32_t width, int32_t height)
{
    state->zoom_width = width;
    state->zoom_height = height;
    float density = SDL_GetWindowPixelDensity(window);
    density = density > 0.0f ? density : 1.0f;
    float points_x = static_cast<float>(width) / density;
    float points_y = static_cast<float>(height) / density;
    float shrink = 1.0f;
    SDL_Rect room = {};
    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &room) && room.w > 0 && room.h > 0)
    {
        // The size is the client area's: it shrinks only when it and the window's
        // frame don't fit. Where the frame isn't known (Wayland) a tenth is left for it.
        float room_x = static_cast<float>(room.w) * 0.9f;
        float room_y = static_cast<float>(room.h) * 0.9f;
        int top = 0;
        int left = 0;
        int bottom = 0;
        int right = 0;
        bool borderless = (SDL_GetWindowFlags(window) & SDL_WINDOW_BORDERLESS) != 0;   // (--borderless)
        if (SDL_GetWindowBordersSize(window, &top, &left, &bottom, &right) && (top > 0 || borderless) && room.w > left + right &&
            room.h > top + bottom)
        {
            room_x = static_cast<float>(room.w - left - right);
            room_y = static_cast<float>(room.h - top - bottom);
        }
        float fit_x = room_x / points_x;
        float fit_y = room_y / points_y;
        shrink = fit_x < shrink ? fit_x : shrink;
        shrink = fit_y < shrink ? fit_y : shrink;
    }
    SDL_SetWindowAspectRatio(window, 0.0f, 0.0f);   // turned: SDL would keep the new size in the old shape
    SDL_SetWindowSize(window, static_cast<int>(std::lround(points_x * shrink)), static_cast<int>(std::lround(points_y * shrink)));
    float aspect = static_cast<float>(width) / static_cast<float>(height);
    SDL_SetWindowAspectRatio(window, aspect, aspect);   // a resize keeps the phone's shape
    debug_ui_set_zoom(static_cast<float>(width), static_cast<float>(height));
    SDL_Log("Phone UI: %dx%d, shown at %.0f%%", static_cast<int>(width), static_cast<int>(height),
            static_cast<double>(shrink * 100.0f));
}

void piccolo_window_rotate(PiccoloWindow* state, SDL_Window* window)
{
    if (state->zoom_width > 0)
    {
        piccolo_window_zoom_phone(state, window, state->zoom_height, state->zoom_width);
        return;
    }
    app_window_rotate(window);
}

void piccolo_window_restore(PiccoloWindow* state, SDL_Window* window, const Settings* settings)
{
    if (state->phone_window || piccolo_window_kms_drm() || !state->has_saved || !settings_get_bool(settings, PICCOLO_WINDOW_REMEMBER))
    {
        return;   // the first piccolo_window_apply() sets the mode's size (KMS/DRM: full screen)
    }
    uint32_t mode = settings_get_enum(settings, PICCOLO_WINDOW_MODE);
    // A display that is gone (or a resolution that shrank) must not leave the
    // window off screen: then the system places it and the size is clamped.
    SDL_Rect usable = {};
    bool on_display = saved_rect_on_display(state, &usable);
    if (mode == PICCOLO_WINDOW_FIXED && state->saved_width > 0 && state->saved_height > 0)
    {
        int32_t width = state->saved_width;
        int32_t height = state->saved_height;
        if (on_display)
        {
            if (width > usable.w)
            {
                width = usable.w;
            }
            if (height > usable.h)
            {
                height = usable.h;
            }
        }
        else
        {
            SDL_Rect primary = {};
            if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &primary))
            {
                width = width < primary.w ? width : primary.w;
                height = height < primary.h ? height : primary.h;
            }
        }
        SDL_SetWindowSize(window, width, height);
        // Counts as applied: the remembered size wins over the preset.
        state->fixed_aspect = piccolo_settings_window_aspect(settings);
        state->fixed_height = piccolo_settings_window_height(settings);
    }
    // Ignored where the desktop places windows itself (Wayland).
    if (on_display)
    {
        SDL_SetWindowPosition(window, state->saved_x, state->saved_y);
        state->position_restored = true;
    }
    state->mode = mode;
    state->applied = true;
}

void piccolo_window_ask_size(PiccoloWindow* state, SDL_Window* window, const Settings* settings, int32_t width, int32_t height)
{
    if (state->phone_window || PICCOLO_MOBILE || piccolo_window_kms_drm())
    {
        return;
    }
    float density = SDL_GetWindowPixelDensity(window);
    set_window_pixels(window, static_cast<uint32_t>(width), static_cast<uint32_t>(height), density > 0.0f ? density : 1.0f);
    SDL_SyncWindow(window);
    int real_width = 0;
    int real_height = 0;
    if (SDL_GetWindowSizeInPixels(window, &real_width, &real_height) && (real_width != width || real_height != height))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "--resolution %dx%d: the window is %dx%d", static_cast<int>(width),
                    static_cast<int>(height), real_width, real_height);
    }
    // Counts as applied, as a remembered size.
    state->size_asked = true;
    state->mode = settings_get_enum(settings, PICCOLO_WINDOW_MODE);
    state->fixed_aspect = piccolo_settings_window_aspect(settings);
    state->fixed_height = piccolo_settings_window_height(settings);
    state->applied = true;
}

// Android: FULLSCREEN TYPE's NATIVE PANEL to PiccoloActivity when it changes (it
// sizes the surface and logs both sizes), and whether the row is worth
// showing, asked again when the window's size changes. Nothing elsewhere.
static void native_panel(PiccoloWindow* state, SDL_Window* window, const Settings* settings)
{
    if (!PICCOLO_MOBILE)
    {
        return;
    }
    bool wanted = settings_get_enum(settings, PICCOLO_DISPLAY_FULLSCREEN_TYPE) == PICCOLO_FULLSCREEN_NATIVE_PANEL;
    if ((!state->native_panel_told || state->native_panel != wanted) && android_activity_set_native_panel(wanted))
    {
        state->native_panel_told = true;
        state->native_panel = wanted;
        SDL_Log("Fullscreen type: %s (PiccoloActivity logs the sizes)", wanted ? "native panel" : "standard");
    }
    int32_t width = 0;
    int32_t height = 0;
    SDL_GetWindowSize(window, &width, &height);
    if (width != state->panel_checked_width || height != state->panel_checked_height)
    {
        state->panel_checked_width = width;
        state->panel_checked_height = height;
        state->panel_differs = android_activity_panel_differs();
    }
}

void piccolo_window_apply(PiccoloWindow* state, SDL_Window* window, const Settings* settings,
                          const ViewportInput* picture)
{
    if (state->phone_window)
    {
        return;   // --mobile: the phone's size, turned only by ROTATE
    }
    native_panel(state, window, settings);
    // A phone is always full screen, borderless (PICCOLO_MOBILE).
    // KMS/DRM too, at the display's mode (piccolo_window_kms_drm), whatever the setting says.
    bool always_fullscreen = PICCOLO_MOBILE || piccolo_window_kms_drm();
    bool fullscreen = always_fullscreen || settings_get_bool(settings, PICCOLO_DISPLAY_FULLSCREEN);
    uint32_t fullscreen_type =
        always_fullscreen ? PICCOLO_FULLSCREEN_BORDERLESS : settings_get_enum(settings, PICCOLO_DISPLAY_FULLSCREEN_TYPE);   // (Android's values: native_panel above)
    bool was_fullscreen = state->fullscreen;
    if (fullscreen != state->fullscreen || (fullscreen && fullscreen_type != state->fullscreen_type))
    {
        if (fullscreen)
        {
            // Exclusive: the display's own (desktop) mode; borderless: none.
            const SDL_DisplayMode* display_mode = nullptr;
            if (fullscreen_type == PICCOLO_FULLSCREEN_EXCLUSIVE)
            {
                display_mode = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window));
            }
            SDL_SetWindowFullscreenMode(window, display_mode);
            SDL_SetWindowFullscreen(window, true);
        }
        else
        {
            SDL_SetWindowFullscreen(window, false);   // SDL brings back the windowed size
        }
        state->fullscreen = fullscreen;
        state->fullscreen_type = fullscreen_type;
        const char* kind = fullscreen_type == PICCOLO_FULLSCREEN_EXCLUSIVE ? "exclusive" : "borderless";
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Fullscreen: %s", fullscreen ? kind : "off");
    }

    uint32_t room_width = 0;
    uint32_t room_height = 0;
    float density = 1.0f;
    if (!usable_area(window, &room_width, &room_height, &density))
    {
        return;
    }

    // What the mode wants (also shown in the settings window).
    uint32_t mode = settings_get_enum(settings, PICCOLO_WINDOW_MODE);
    double aspect = piccolo_settings_window_aspect(settings);
    uint32_t height = piccolo_settings_window_height(settings);
    state->target_width = 0;
    state->target_height = 0;
    state->target_scale = 0;
    if (mode == PICCOLO_WINDOW_FIXED)
    {
        window_size_fixed(aspect, height, room_width, room_height, &state->target_width, &state->target_height);
    }
    else if (picture != nullptr)
    {
        uint32_t scale = static_cast<uint32_t>(settings_get_int(settings, PICCOLO_WINDOW_SCALE));
        window_size_dynamic(picture, scale, room_width, room_height, &state->target_width, &state->target_height,
                            &state->target_scale);
    }

    // Fullscreen covers the screen; the windowed size waits until it's off
    // (or right after it was switched off: SDL restores the old size first).
    if (fullscreen || was_fullscreen)
    {
        return;
    }

    bool mode_changed = !state->applied || mode != state->mode;
    if (mode == PICCOLO_WINDOW_FIXED)
    {
        if (mode_changed || aspect != state->fixed_aspect || height != state->fixed_height)
        {
            set_window_pixels(window, state->target_width, state->target_height, density);
            state->fixed_aspect = aspect;
            state->fixed_height = height;
        }
    }
    else if (state->target_width > 0 && (mode_changed || !state->size_asked))
    {
        if (mode_changed || state->target_width != state->dynamic_width || state->target_height != state->dynamic_height)
        {
            set_window_pixels(window, state->target_width, state->target_height, density);
            state->dynamic_width = state->target_width;
            state->dynamic_height = state->target_height;
        }
    }
    state->mode = mode;
    state->applied = true;
}

void piccolo_window_capture(PiccoloWindow* state, SDL_Window* window)
{
    SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    if (state->phone_window || state->size_asked || (flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED)))
    {
        return;   // keep the windowed size we had (not --mobile's phone nor --resolution's)
    }
    int width = 0;
    int height = 0;
    int x = 0;
    int y = 0;
    if (!SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0)
    {
        return;
    }
    SDL_GetWindowPosition(window, &x, &y);
    state->saved_width = width;
    state->saved_height = height;
    state->saved_x = x;
    state->saved_y = y;
    state->has_saved = true;
}

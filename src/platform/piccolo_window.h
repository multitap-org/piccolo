#pragma once

// Applies the Display settings to piccolo's window: fullscreen (borderless /
// exclusive at the desktop resolution), window mode (fixed size / dynamic,
// window_size.h) and the remembered size and position.
//
// Called every frame; it only touches the window when what it should be
// changes (a setting, the game's picture size, the mode), so the user can
// still resize the window by hand in between.

#include <cstdint>

#include "settings.h"
#include "viewport.h"

struct SDL_Window;

struct PiccoloWindow
{
    // The phone UI on the desktop (--mobile): a phone-shaped window that the
    // Display settings leave alone (no full screen, no window modes).
    bool     phone_window       = false;
    int32_t  zoom_width         = 0;   // --resolution: the phone's screen in pixels, as it is held now (0: none)
    int32_t  zoom_height        = 0;

    // --resolution without --mobile: the size asked for this run. The window's
    // settings only apply once one is changed, and nothing is remembered.
    bool     size_asked         = false;

    // The remembered position was put back: the first show doesn't center it.
    bool     position_restored  = false;

    // What was applied last (to notice changes).
    bool     applied            = false;
    bool     fullscreen         = false;
    uint32_t fullscreen_type    = 0;
    uint32_t mode               = 0;
    double   fixed_aspect       = 0.0;
    uint32_t fixed_height       = 0;
    uint32_t dynamic_width      = 0;   // the size dynamic mode asked for
    uint32_t dynamic_height     = 0;

    // For the settings window: the size the current mode gives (pixels).
    uint32_t target_width  = 0;
    uint32_t target_height = 0;
    uint32_t target_scale  = 0;   // dynamic: the factor that fit

    // Remembered windowed size and position (window coordinates), from and
    // for the "last used" file.
    bool    has_saved   = false;
    int32_t saved_x     = 0;
    int32_t saved_y     = 0;
    int32_t saved_width = 0;
    int32_t saved_height = 0;

    // Android's FULLSCREEN TYPE NATIVE PANEL (PiccoloActivity.applyNativePanel):
    // what PiccoloActivity was last told, and whether Android lays out at
    // another size than the panel's (DISPLAY shows only then), asked again
    // when the window's size changes.
    bool    native_panel_told = false;
    bool    native_panel = false;
    bool    panel_differs = false;
    int32_t panel_checked_width = 0;
    int32_t panel_checked_height = 0;
};

// SDL's kmsdrm driver (no X11 or Wayland, straight on the console): the
// window is always full screen at the display's mode, so DISPLAY (fullscreen,
// the window modes) is hidden and F11 / Alt+Enter do nothing. After SDL_Init.
bool piccolo_window_kms_drm();

// --resolution: the phone's screen in its own pixels, laid out at that size
// and shown in a window that fits this screen, with the same shape (the
// zoom: debug_ui_set_zoom; Andrés, 2026-12-21: "se renderice a la resolución
// nativa y se haga zoom para que quepa en mi pantalla").
void piccolo_window_zoom_phone(PiccoloWindow* state, SDL_Window* window, int32_t width, int32_t height);

// The phone UI's ROTATE: app_window_rotate, or the zoomed phone on its other side.
void piccolo_window_rotate(PiccoloWindow* state, SDL_Window* window);

// At startup, after the window exists and the settings are loaded: the
// remembered size and position, if that setting is on.
void piccolo_window_restore(PiccoloWindow* state, SDL_Window* window, const Settings* settings);

// --resolution on the desktop (Andrés, 2026-12-26: screenshots and videos):
// what's inside the window is width x height pixels, whatever the settings and
// the remembered size say. Not shrunk to fit the screen; when the system gives
// another size, the log says so. After piccolo_window_restore.
void piccolo_window_ask_size(PiccoloWindow* state, SDL_Window* window, const Settings* settings, int32_t width, int32_t height);

// Every frame. `picture` = the running game's frame and Picture settings
// (window fields unused), or nullptr when no game runs. On Android it tells
// PiccoloActivity FULLSCREEN TYPE's NATIVE PANEL when it changes, and keeps
// `panel_differs` up to date.
void piccolo_window_apply(PiccoloWindow* state, SDL_Window* window, const Settings* settings,
                          const ViewportInput* picture);

// Before saving the "last used" file: the window's current windowed size and
// position (skipped while fullscreen, so the windowed ones are kept, and
// after piccolo_window_ask_size).
void piccolo_window_capture(PiccoloWindow* state, SDL_Window* window);

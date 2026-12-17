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

// At startup, after the window exists and the settings are loaded: the
// remembered size and position, if that setting is on.
void piccolo_window_restore(PiccoloWindow* state, SDL_Window* window, const Settings* settings);

// Every frame. `picture` = the running game's frame and Picture settings
// (window fields unused), or nullptr when no game runs. On Android it tells
// PiccoloActivity FULLSCREEN TYPE's NATIVE PANEL when it changes, and keeps
// `panel_differs` up to date.
void piccolo_window_apply(PiccoloWindow* state, SDL_Window* window, const Settings* settings,
                          const ViewportInput* picture);

// Android's back button at the root: the app goes behind the others, as
// Android's own apps do (the activity's moveTaskToBack, through JNI; SDL has
// no call for it). False where there is no such thing (the desktop: back at
// the root does nothing there) or the call failed.
bool piccolo_window_to_background();

// A real keyboard is connected (Android: one with letters that isn't virtual
// nor the device's power / volume keys; PiccoloActivity.hasKeyboard).
bool piccolo_window_has_keyboard();

// Android: some app takes a shared text (PiccoloActivity.canShareText; Android
// TV usually has none). Asked once, then remembered. False elsewhere.
bool piccolo_window_can_share();

// Android: the share sheet with `text` (PiccoloActivity.shareText). False
// elsewhere, if nothing takes it, or if it couldn't be asked for: copy it instead.
bool piccolo_window_share_text(const char* text);

// Android: while `menus`, BACK on a gamepad reaches the app as the system's back
// (SDL_SCANCODE_AC_BACK), not as the gamepad's button (PiccoloActivity, which is
// told only when it changes). Nothing elsewhere.
void piccolo_window_gamepad_back(bool menus);

// Before saving the "last used" file: the window's current windowed size and
// position (skipped while fullscreen, so the windowed ones are kept).
void piccolo_window_capture(PiccoloWindow* state, SDL_Window* window);

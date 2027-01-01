#pragma once

// HEADLESS MODE (Andrés, 2026-11-20): the game is played on other devices.
// piccolo's window goes away while it keeps running for their streams (when,
// and for which consoles: headless_follow, app_net_remote.cpp):
// the window is hidden and a tray icon (SHOW PICCOLO, PLAY HERE AGAIN) brings
// it back. Where there's no tray (GNOME without the AppIndicator extension,
// for one) the window is minimized instead, so the taskbar brings it back.
// On Android piccolo goes behind the other apps and its notification brings it
// back (app_background.h).
//
// Only the window and the tray here. The app (src/app/) does the rest while
// `on`: the loop runs off the Exact timer and doesn't present (a hidden window
// gets no frame callbacks on Wayland: presenting would stall the game and the
// stream), local audio is muted if the player wants it so, menus don't pause
// the game; and it brings the window back.

#include <cstdint>

#include "app_shell.h"

struct SDL_Tray;
struct SDL_Window;

struct Headless
{
    bool      on = false;
    SDL_Tray* tray = nullptr;      // while on, if the desktop has a tray
    bool      minimized = false;   // no tray: minimized instead of hidden
    bool      back_asked = false;  // SHOW PICCOLO / PLAY HERE AGAIN (set by the tray's callbacks)
    bool      seen_minimized = false;   // no tray: the window was seen minimized (the minimize is asynchronous)
};

// Hides the window behind a tray icon (or minimizes it). `icon` is one PNG of
// the app's icon; `show` / `play_here` / `tooltip` are the tray's texts.
void headless_enter(Headless* headless, SDL_Window* window, const AppShellIcon* icon,
                    const char* tooltip, const char* show, const char* play_here);
// No tray: true once the user restored the minimized window (taskbar), which
// is the way back there. False with a tray, and until the minimize has taken effect.
bool headless_window_restored(Headless* headless, SDL_Window* window);
// Shows the window again and removes the tray icon.
void headless_leave(Headless* headless, SDL_Window* window);

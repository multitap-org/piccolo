#include "headless.h"

#include <clocale>

#include <SDL3/SDL.h>

#include "android_activity.h"

// The tray's entries call back on the main thread (while SDL pumps events):
// they only ask, headless_follow (app_net_remote.cpp) brings the window back.
static void SDLCALL on_back(void* userdata, SDL_TrayEntry* entry)
{
    (void)entry;
    static_cast<Headless*>(userdata)->back_asked = true;
}

static SDL_Tray* create_tray(Headless* headless, const AppShellIcon* icon, const char* tooltip, const char* show,
                             const char* play_here)
{
    SDL_Surface* surface = nullptr;
    if (icon != nullptr)
    {
        SDL_IOStream* io = SDL_IOFromConstMem(icon->png, icon->size);
        surface = io != nullptr ? SDL_LoadPNG_IO(io, true) : nullptr;
    }
    SDL_Tray* tray = SDL_CreateTray(surface, tooltip);
    // GTK, which the Linux tray starts, takes the process to the user's locale.
    // piccolo writes and reads its numbers with a decimal point in any
    // language: with a comma, what it saves now would be misread at its next start.
    std::setlocale(LC_NUMERIC, "C");
    if (surface != nullptr)
    {
        SDL_DestroySurface(surface);   // the tray keeps its own copy
    }
    if (tray == nullptr)
    {
        return nullptr;
    }
    SDL_TrayMenu* menu = SDL_CreateTrayMenu(tray);
    SDL_TrayEntry* show_entry = menu != nullptr ? SDL_InsertTrayEntryAt(menu, -1, show, SDL_TRAYENTRY_BUTTON) : nullptr;
    SDL_TrayEntry* play_entry =
        menu != nullptr ? SDL_InsertTrayEntryAt(menu, -1, play_here, SDL_TRAYENTRY_BUTTON) : nullptr;
    if (show_entry == nullptr || play_entry == nullptr)
    {
        SDL_DestroyTray(tray);   // a tray without its menu couldn't bring the window back
        return nullptr;
    }
    SDL_SetTrayEntryCallback(show_entry, on_back, headless);
    SDL_SetTrayEntryCallback(play_entry, on_back, headless);
    return tray;
}

void headless_enter(Headless* headless, SDL_Window* window, const AppShellIcon* icon,
                    const char* tooltip, const char* show, const char* play_here)
{
    if (headless->on)
    {
        return;
    }
    headless->on = true;
    headless->back_asked = false;
    headless->seen_minimized = false;
    headless->tray = create_tray(headless, icon, tooltip, show, play_here);
    headless->minimized = headless->tray == nullptr;
    if (headless->minimized)
    {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Headless: no tray (%s): minimizing instead", SDL_GetError());
        // Android: behind the other apps, unless it is there already (a
        // device took the game meanwhile), or in the small window, which stays.
        // Its notification brings it back.
        bool away = (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0 || android_activity_small_window_shown() ||
                    android_activity_to_background();
        if (!away)
        {
            SDL_MinimizeWindow(window);
        }
    }
    else
    {
        SDL_HideWindow(window);
    }
}

bool headless_window_restored(Headless* headless, SDL_Window* window)
{
    if (!headless->on || !headless->minimized)
    {
        return false;
    }
    // Some window systems minimize later: "not minimized" only means the user
    // came back once the window has been seen minimized.
    bool minimized = (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0;
    if (minimized)
    {
        headless->seen_minimized = true;
        return false;
    }
    return headless->seen_minimized;
}

void headless_leave(Headless* headless, SDL_Window* window)
{
    if (!headless->on)
    {
        return;
    }
    // The window first: SDL asks the app to quit when its last tray icon goes
    // and no window shows (SDL_UnregisterTray), and piccolo closed (Andrés,
    // 2026-12-25).
    if (headless->minimized)
    {
        SDL_RestoreWindow(window);
    }
    else
    {
        SDL_ShowWindow(window);
    }
    if (headless->tray != nullptr)
    {
        SDL_DestroyTray(headless->tray);
        headless->tray = nullptr;
    }
    SDL_RaiseWindow(window);
    headless->on = false;
    headless->minimized = false;
    headless->back_asked = false;
    headless->seen_minimized = false;
}

#pragma once

// The link cable's UI (design-notes, "PORT MANAGER: link cable consoles";
// Andrés, 2026-12-08 / 2026-12-13), on app_second.h's API, behind MENU >
// DEBUG > EXPERIMENTAL FEATURES (app_second_supported):
//
//   - PORT MANAGER: no ADD CONSOLE row. When the game's core takes the cable,
//     a row of console cards sits above the ports (2026-12-16): GBA 1 over
//     port 1, GBA N (the system's short name, link_names.h) over port N
//     (2, 3, 4) with someone on it, with START (dimmed until console N-1
//     runs). ACCEPT on it (the cursor's, or that port's own controller) or a
//     tap opens the choice below. Once it runs, the port belongs to it: STOP,
//     held (the yellow ring; a tap says HOLD TO STOP). START pressed by a pad
//     on that port, while no menu or window is up, opens the same choice
//     (link_start.h).
//   - The choice (link_choice_window.h): START THE SAME GAME starts it at
//     once; START A DIFFERENT GAME opens LOAD GAME with the CORE read-only
//     (the game's) in console 1's game folder, titled LOAD GAME · GAME BOY
//     ADVANCE 2.
//   - A console that couldn't start says why on a HUD card (and is cleared).
//
// Where the consoles' pictures go (SCREEN MANAGER, the reflow, QUICK SWITCH)
// is the shared screen engine's (app_views): console N is view N - 1
// (app_second_views).

#include <cstddef>
#include <cstdint>

#include "app_second.h"
#include "link_start.h"

struct App;
struct UiView;
struct UiActions;
struct FilePickerChoice;
struct InputFrame;

struct AppLinkUi
{
    // The choice: open for console `choice_console` (0: closed), started from
    // `choice_port` (0-based) by `choice_controller` (-1: touch / the mouse).
    uint32_t choice_console = 0;
    uint32_t choice_port = 0;
    int32_t  choice_controller = -1;
    // START A DIFFERENT GAME: LOAD GAME is open for this console (0: not).
    uint32_t picking_console = 0;
    uint32_t picking_port = 0;
    // START on a console's port (link_start.h).
    LinkStart start;
    // Each console's state as last seen (its failure is said once).
    AppConsoleState seen[APP_LINK_CONSOLES_MAX + 1] = {};
};

// Console `console`'s short (GBA 2) or long (GAME BOY ADVANCE 2) name.
void app_link_ui_console_name(const App* app, uint32_t console, bool long_form, char* out, size_t out_size);

// Every loop, before PORT MANAGER's board reads the pads: each port's console
// button.
void app_link_ui_ports(App* app);
// After it did: what was pressed (START opens the choice, STOP held stops,
// a tap says HOLD TO STOP), and a console that failed.
void app_link_ui_follow(App* app);

// After input_update: START pressed on port N, whose console N could start,
// opens the choice for it (and START never reaches the game there).
// `ui_up`: the interface layer is up.
void app_link_ui_start(App* app, InputFrame* frame, bool ui_up);

// The choice window in the frame's UI, and its answer.
void app_link_ui_view(App* app, UiView* view);
void app_link_ui_apply(App* app, const UiActions* actions);

// LOAD GAME picked `picked`: true when it was START A DIFFERENT GAME's (the
// console starts with it; the game isn't changed).
bool app_link_ui_picked(App* app, const FilePickerChoice* picked);

#pragma once

// The link cable's UI (design-notes, "PORT MANAGER: link cable consoles";
// Andrés, 2026-12-08 / 2026-12-13), on app_second.h's API, behind MENU >
// DEBUG > EXPERIMENTAL FEATURES > LINK CABLE (app_second_supported):
//
//   - PORT MANAGER: no ADD CONSOLE row. When the game's core takes the cable,
//     a row of console cards sits above the ports (2026-12-16): GBA 1 over
//     port 1, GBA N (the system's short name, link_names.h) over port N
//     (2, 3, 4) with someone on it, with START (dimmed until console N-1
//     runs). ACCEPT on it (the cursor's, or that port's own controller) or a
//     tap opens LINK CABLE below. Once it runs, the port belongs to it: STOP,
//     held (the yellow ring; a tap says HOLD TO STOP). START pressed by a pad
//     on that port, while no menu or window is up, opens it too
//     (link_start.h).
//   - LINK CABLE (link_cable_window.h; Andrés, 2026-12-16, mockup
//     link-request): how many players join (2 up to the cable's most,
//     counting console 1), the game's own or LOAD A DIFFERENT GAME (LOAD
//     GAME with the CORE read-only, in console 1's game folder, titled LOAD
//     GAME · GAME BOY ADVANCE 2, once per console), and COPY GBA 1'S SAVE TO
//     THE OTHERS (the game's own, GBA 1 has a save; off by default). START
//     starts the consoles past the ones running, console N on port N.
//     Opened by START on pad N (the count N), a console card's START (the
//     count its console), and the HOLD START card (the count 2).
//   - The HOLD START card (link_request.h): the game tried the cable with
//     nobody on it (its core says so, EXT_LINK_WANTED); P1 holding START
//     opens LINK CABLE; its CANCEL silences the card until the game changes.
//   - A console that couldn't start says why on a HUD card (and is cleared).
//
// Where the consoles' pictures go (SCREEN MANAGER, the reflow, QUICK SWITCH)
// is the shared screen engine's (app_views): console N is view N - 1
// (app_second_views).

#include <cstddef>
#include <cstdint>

#include "app_second.h"
#include "game_choice.h"
#include "link_cable_window.h"
#include "link_request.h"
#include "link_start.h"

struct App;
struct UiView;
struct UiActions;
struct InputFrame;
struct HudStack;

struct AppLinkUi
{
    // LINK CABLE: open (and its first frame), from the card (`asked`: CANCEL
    // silences the card), its line under the title, and the choices so far.
    bool     open = false;
    bool     opening = false;
    bool     asked = false;
    char     lead[192] = {};
    uint32_t count = 2;
    uint32_t game = 0;        // 0: the game's own, 1: LOAD A DIFFERENT GAME
    bool     copy = false;
    // Read when it opened: the consoles running then, GBA 1's save, and
    // which consoles have their own (COPY replaces it).
    uint32_t running = 1;
    bool     copy_offered = false;
    bool     own_save[LINK_CABLE_CONSOLES + 1] = {};
    LinkCableWindowMemory memory;
    // LOAD A DIFFERENT GAME: LOAD GAME is open for `picking_console` (0: not),
    // then for each console up to `picking_last`; `pick_next`: open the next.
    uint32_t picking_console = 0;
    uint32_t picking_last = 0;
    bool     pick_next = false;
    bool     choosing_save = false;   // its game is picked: SAVE FILE asks which of its saves (app_save_file.h)
    // START on a console's port (link_start.h).
    LinkStart start;
    // The HOLD START card.
    LinkRequest request;
    // Each console's state as last seen (its failure is said once).
    LinkConsoleState seen[APP_LINK_CONSOLES_MAX + 1] = {};
};

// Console `console`'s short (GBA 2) or long (GAME BOY ADVANCE 2) name.
void app_link_ui_console_name(const App* app, uint32_t console, bool long_form, char* out, size_t out_size);

// Every loop, before PORT MANAGER's board reads the pads: each port's console
// button.
void app_link_ui_ports(App* app);
// After it did: what was pressed (START opens LINK CABLE, STOP held stops,
// a tap says HOLD TO STOP), and a console that failed.
void app_link_ui_follow(App* app);

// After input_update: START pressed on port N, whose console N could start,
// opens LINK CABLE with the count N (and START never reaches the game there).
// `ui_up`: the interface layer is up.
void app_link_ui_start(App* app, InputFrame* frame, bool ui_up);

// After the remap prompt's update: the HOLD START card (link_request.h);
// P1's START held opens LINK CABLE.
void app_link_ui_request(App* app);
// The card into the frame's HUD stack.
void app_link_ui_add_hud(App* app, HudStack* stack, uint64_t now_ms);
// A game started or stopped: the card asks again.
void app_link_ui_game_changed(App* app);

// LINK CABLE in the frame's UI, and its answer.
void app_link_ui_view(App* app, UiView* view);
void app_link_ui_apply(App* app, const UiActions* actions);
// Its layer closed (BACK): as its CANCEL.
void app_link_ui_cancel(App* app);
bool app_link_ui_open(const App* app);

void app_link_ui_save_chosen(App* app, uint32_t console, const char* content_path, uint32_t save);
void app_link_ui_save_cancelled(App* app);

// LOAD GAME picked `picked`: true when it was LOAD A DIFFERENT GAME's (the
// console starts with it; the game isn't changed).
bool app_link_ui_picked(App* app, const FilePickerChoice* picked);

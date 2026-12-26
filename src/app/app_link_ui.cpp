// The link cable's UI in the app: LINK CABLE, PORT MANAGER's console cards (app_link_ui.h).

#include "app_link_ui.h"

#include <cstdio>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_game.h"
#include "app_ui_modes.h"
#include "app_input.h"
#include "host_fs.h"
#include "hud_action.h"
#include "hud_view.h"
#include "input_window.h"
#include "link_saves.h"
#include "remap_prompt.h"
#include "core_catalog.h"
#include "file_picker.h"
#include "input_bindings.h"
#include "input_devices.h"
#include "link_names.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_HOLD_RING
#include "ports_view.h"
#include "ui.h"

void app_link_ui_console_name(const App* app, uint32_t console, bool long_form, char* out, size_t out_size)
{
    const char* game = game_running(app) ? app->session.host->content_path : "";
    char fallback[64] = {};
    LinkNames names = link_names_for(app_second_protocol(app), game, app_second_core_name(app), fallback, sizeof(fallback));
    link_names_console(&names, console, long_form, out, out_size);
}

// The console whose card sits over `port` (0-based): the one that port plays,
// else the one it would start (console N on port N). 0: none.
static uint32_t console_on_port(const App* app, uint32_t port)
{
    uint32_t max = app_second_max_consoles(app);
    for (uint32_t console = 2; console <= max; console++)
    {
        LinkConsoleState state = app_second_state(app, console);
        bool runs = state == LinkConsoleState::running || state == LinkConsoleState::starting;
        if (runs && app_second_port(app, console) == port)
        {
            return console;
        }
    }
    uint32_t console = port + 1;
    return console >= 2 && console <= max && app_second_state(app, console) == LinkConsoleState::stopped ? console : 0;
}

// A port another console plays (not `console`).
static bool port_taken(const App* app, uint32_t port, uint32_t console)
{
    uint32_t max = app_second_max_consoles(app);
    for (uint32_t other = 2; other <= max; other++)
    {
        LinkConsoleState state = app_second_state(app, other);
        if (other != console && (state == LinkConsoleState::running || state == LinkConsoleState::starting) &&
            app_second_port(app, other) == port)
        {
            return true;
        }
    }
    return false;
}

// Console `console` (stopped) may start on `port`: the console before it
// runs and no other console plays that port.
static bool console_may_start(const App* app, uint32_t port, uint32_t console)
{
    bool before_runs = app_second_state(app, console - 1) == LinkConsoleState::running;
    return before_runs && app_second_state(app, console) == LinkConsoleState::stopped && !port_taken(app, port, console);
}

void app_link_ui_ports(App* app)
{
    // The console cards over the ports (Andrés, 2026-12-16): over port 1 the
    // game's own console (its name, no chip); over port N the console it
    // plays or would start: STOP once it runs, START (dimmed until it can
    // start: the console before it runs). None over a port nobody is on
    // (DISABLED), nor past the cable's consoles; no cable, no cards.
    PortsWidget* widget = &app->input_state.ports_widget;
    uint32_t max = app_second_max_consoles(app);   // 0: not supported (EXPERIMENTAL FEATURES off, no cable)
    for (uint32_t port = 0; port < INPUT_PORT_COUNT; port++)
    {
        PortsViewConsole card = PortsViewConsole::none;
        bool someone = port < PORTS_VIEW_MAX_PORTS && port < widget->port_count && !widget->view.ports[port].chips.empty();
        uint32_t console = 0;
        if (max >= 2 && port == 0 && someone)
        {
            console = 1;
            card = PortsViewConsole::main;
        }
        else if (max >= 2 && port >= 1 && port < widget->port_count)
        {
            console = console_on_port(app, port);
        }
        if (console >= 2)
        {
            LinkConsoleState state = app_second_state(app, console);
            bool runs = state == LinkConsoleState::running || state == LinkConsoleState::starting;
            if (runs)
            {
                card = PortsViewConsole::owned;
            }
            else if (someone)
            {
                card = console_may_start(app, port, console) ? PortsViewConsole::start : PortsViewConsole::waiting;
            }
        }
        char name[64] = {};
        if (card != PortsViewConsole::none)
        {
            app_link_ui_console_name(app, console, false, name, sizeof(name));
        }
        ports_widget_set_console(widget, port, card, name);
    }
}

// The highest console running or starting past the game (1: the game alone).
static uint32_t highest_running(const App* app)
{
    uint32_t highest = 1;
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        LinkConsoleState state = app_second_state(app, console);
        if (state == LinkConsoleState::running || state == LinkConsoleState::starting)
        {
            highest = console;
        }
    }
    return highest;
}

// The most consoles LINK CABLE offers: the cable's, at most its four.
static uint32_t most_consoles(const App* app)
{
    uint32_t most = app_second_max_consoles(app);
    return most < LINK_CABLE_CONSOLES ? most : LINK_CABLE_CONSOLES;
}

// Console 1's save files (SRAM, RTC) as the host keeps them.
static bool is_save_file(const LibretroMemoryFile* file)
{
    return file->type == RETRO_MEMORY_SAVE_RAM || file->type == RETRO_MEMORY_RTC;
}

// GBA 1's save, written now (the game stands between frames), and which
// consoles have one of their own: COPY's row and its warning.
static void read_saves(App* app)
{
    AppLinkUi* ui = &app->link_ui;
    LibretroHost* host = app->session.host;
    libretro_host_save_memory(host);
    ui->copy_offered = false;
    for (uint32_t n = 0; n <= LINK_CABLE_CONSOLES; n++)
    {
        ui->own_save[n] = false;
    }
    for (size_t f = 0; f < host->memory_files.size(); f++)
    {
        const LibretroMemoryFile* file = &host->memory_files[f];
        if (file->type != RETRO_MEMORY_SAVE_RAM || !host_fs_exists(file->path))
        {
            continue;
        }
        ui->copy_offered = true;
        std::string path = file->path;
        for (uint32_t n = 2; n <= LINK_CABLE_CONSOLES; n++)
        {
            std::string copy = link_saves_copy_path(app->session.saves_directory, n, &path);
            ui->own_save[n] = ui->own_save[n] || (!copy.empty() && host_fs_exists(copy.c_str()));
        }
    }
}

// COPY GBA 1'S SAVE TO THE OTHERS: console 1's save files into console
// `console`'s own folder (it starts the same game), replacing its own.
static void copy_save(App* app, uint32_t console)
{
    LibretroHost* host = app->session.host;
    libretro_host_save_memory(host);
    for (size_t f = 0; f < host->memory_files.size(); f++)
    {
        const LibretroMemoryFile* file = &host->memory_files[f];
        if (!is_save_file(file) || !host_fs_exists(file->path))
        {
            continue;
        }
        std::string from = file->path;
        std::string to = link_saves_copy_path(app->session.saves_directory, console, &from);
        size_t slash = to.find_last_of("/\\");
        if (to.empty() || slash == std::string::npos)
        {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: %s isn't in the saves folder: not copied", console, file->path);
            continue;
        }
        if (!host_fs_make_directories(to.substr(0, slash).c_str()) || !host_fs_copy(from.c_str(), to.c_str()))
        {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Link console %u: could not copy %s to %s", console, from.c_str(), to.c_str());
            continue;
        }
        SDL_Log("Link console %u: %s copied from console 1 (%s)", console, file->label, to.c_str());
    }
}

// The game's own name on its tile: its file's, upper-cased (the font's).
static void game_name(const App* app, char* out, size_t out_size)
{
    std::snprintf(out, out_size, "%s", app->session.host->game_name);
    for (size_t i = 0; out[i] != '\0'; i++)
    {
        if (out[i] >= 'a' && out[i] <= 'z')
        {
            out[i] = static_cast<char>(out[i] - 'a' + 'A');
        }
    }
}

// LINK CABLE opens with `count` picked: from the card (`asked`), or START on
// `port` (0-based; -1: none) by `controller` (-1: touch, the mouse).
static void open_link_cable(App* app, uint32_t count, bool asked, int32_t port, int32_t controller)
{
    AppLinkUi* ui = &app->link_ui;
    uint32_t running = highest_running(app);
    uint32_t most = most_consoles(app);
    if (!app_second_supported(app) || running + 1 > most)
    {
        return;   // (no cable, or every console it takes runs)
    }
    ui->running = running;
    ui->count = count < running + 1 ? running + 1 : (count > most ? most : count);
    ui->game = 0;
    ui->copy = false;
    ui->asked = asked;
    read_saves(app);
    const char* lead = piccolo_text(&app->strings, Str::link_cable_lead);
    if (!asked && port >= 0 && controller >= 0 && static_cast<size_t>(controller) < app->input.controllers.size())
    {
        std::string device = input_controller_label(&app->input, static_cast<uint32_t>(controller));
        std::snprintf(ui->lead, sizeof(ui->lead), "%s %s %d.", device.c_str(),
                      piccolo_text(&app->strings, Str::link_cable_lead_pressed), port + 1);
    }
    else
    {
        std::snprintf(ui->lead, sizeof(ui->lead), "%s", asked ? lead : piccolo_text(&app->strings, Str::link_cable_lead_manual));
    }
    ui->open = true;
    ui->opening = true;
    SDL_Log("Link: LINK CABLE opens (count %u, %u running, %s)", ui->count, running, asked ? "the card" : "START");
}

void app_link_ui_start(App* app, InputFrame* frame, bool ui_up)
{
    AppLinkUi* ui = &app->link_ui;
    uint32_t max = app_second_supported(app) ? app_second_max_consoles(app) : 0;
    bool offers[INPUT_PORT_COUNT] = {};
    uint32_t consoles[INPUT_PORT_COUNT] = {};
    for (uint32_t port = 1; max >= 2 && port < INPUT_PORT_COUNT; port++)
    {
        uint32_t console = console_on_port(app, port);
        offers[port] = console != 0 && console_may_start(app, port, console);
        consoles[port] = console;
    }
    bool may_open = game_running(app) && !ui_up && ui_top(&app->ui) == UiLayer::none && !ui->open &&
                    ui->picking_console == 0;
    int32_t opened = link_start_update(&ui->start, frame->pad_buttons, INPUT_PORT_COUNT, offers, frame->joined_port, may_open);
    if (opened < 0)
    {
        return;
    }
    uint32_t port = static_cast<uint32_t>(opened);
    // Who pressed it: a controller on that port holding START.
    int32_t controller = -1;
    uint32_t start = static_cast<uint32_t>(InputAction::pad_start);
    for (size_t c = 0; c < app->input.controllers.size() && controller < 0; c++)
    {
        uint32_t index = static_cast<uint32_t>(c);
        if (input_port_has(&app->input, port, index) && app->input.controllers[c].held_last[start])
        {
            controller = static_cast<int32_t>(index);
        }
    }
    input_hold_until_released(&app->input);   // the START that opened it doesn't press it
    SDL_Log("Link: START on port %u opens LINK CABLE (count %u)", port + 1, consoles[port]);
    open_link_cable(app, consoles[port], false, static_cast<int32_t>(port), controller);
}

// "GBA 2 <text>" as a HUD card.
static void say(App* app, uint32_t console, Str text)
{
    char name[64] = {};
    app_link_ui_console_name(app, console, false, name, sizeof(name));
    char line[256] = {};
    std::snprintf(line, sizeof(line), "%s %s", name, piccolo_text(&app->strings, text));
    set_status(app, line);
}

static Str error_text(LinkConsoleError error)
{
    switch (error)
    {
        case LinkConsoleError::core_copy:
            return Str::link_failed_core_copy;
        case LinkConsoleError::no_console:
            return Str::link_failed_no_console;
        case LinkConsoleError::core_load:
            return Str::link_failed_core_load;
        case LinkConsoleError::game_load:
        case LinkConsoleError::none:
            break;
    }
    return Str::link_failed_game_load;
}

// Console 1's game folder (an archive's: the folder it's in).
static std::string game_folder(const App* app)
{
    std::string path = app->session.host->content_path;
    size_t hash = path.find('#');
    if (hash != std::string::npos)
    {
        path.resize(hash);
    }
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

// LOAD A DIFFERENT GAME: LOAD GAME for the console, its CORE the game's.
static void open_load_game(App* app, uint32_t console)
{
    FilePicker* picker = &app->settings_state.picker;
    core_catalog_scan(&app->game.catalog, app->session.host);
    std::vector<std::string> game_folders;
    piccolo_settings_game_folders(&app->settings, &game_folders);
    std::string folder = game_folder(app);
    file_picker_open(picker, &app->game.catalog, folder.c_str(), app->session.host->core_path, &game_folders);
    if (app->phone_ui)
    {
        file_picker_on_page(picker);
    }
    char name[64] = {};
    app_link_ui_console_name(app, console, true, name, sizeof(name));
    char title[128] = {};
    std::snprintf(title, sizeof(title), "%s · %s", piccolo_text(&app->strings, Str::picker_title), name);
    if (!file_picker_lock_core(picker, &app->game.catalog, app->session.host->core_path, title))
    {
        picker->open = false;
        say(app, console, Str::link_failed_core_load);
        app->link_ui.picking_console = 0;
        app->link_ui.picking_last = 0;
        return;
    }
    app->link_ui.picking_console = console;
}

void app_link_ui_follow(App* app)
{
    AppLinkUi* ui = &app->link_ui;
    PortsWidget* widget = &app->input_state.ports_widget;
    bool supported = app_second_supported(app);
    if (widget->console_start_port >= 0)
    {
        uint32_t port = static_cast<uint32_t>(widget->console_start_port);
        uint32_t console = supported ? console_on_port(app, port) : 0;
        if (console != 0 && app_second_state(app, console) == LinkConsoleState::stopped)
        {
            app_close(app, UiLayer::ports);   // LINK CABLE takes the screen (PORT MANAGER's moves happened already)
            open_link_cable(app, console, false, static_cast<int32_t>(port), widget->console_start_controller);
        }
    }
    if (widget->console_stop_port >= 0)
    {
        uint32_t console = supported ? console_on_port(app, static_cast<uint32_t>(widget->console_stop_port)) : 0;
        if (console >= 2)
        {
            app_second_stop(app, console, "STOP held in PORT MANAGER");
            say(app, console, Str::link_stopped);
        }
    }
    if (widget->console_hint_port >= 0)
    {
        uint32_t console = supported ? console_on_port(app, static_cast<uint32_t>(widget->console_hint_port)) : 0;
        if (console >= 2)
        {
            char name[64] = {};
            app_link_ui_console_name(app, console, false, name, sizeof(name));
            char line[256] = {};
            // GBA 2: o STOP (held, as the card's STOP; no "HOLD" words, Andrés 2026-12-16; the ring before, 2026-12-17).
            std::snprintf(line, sizeof(line), "%s: %s %s", name, PIXEL_FONT_UTF8_HOLD_RING, piccolo_text(&app->strings, Str::ports_stop));
            set_status(app, line);
        }
    }
    widget->console_start_port = -1;
    widget->console_start_controller = -1;
    widget->console_stop_port = -1;
    widget->console_hint_port = -1;

    // LINK CABLE and LOAD GAME go with the cable (EXPERIMENTAL FEATURES off,
    // the game ended); LOAD GAME closed without a pick ends its round.
    if (!supported)
    {
        ui->open = false;
        ui->pick_next = false;
    }
    if (ui->pick_next && supported)
    {
        ui->pick_next = false;
        open_load_game(app, ui->picking_console);
    }
    else if (ui->picking_console != 0 && (!supported || !app->settings_state.picker.open))
    {
        ui->picking_console = 0;
        ui->picking_last = 0;
    }
    // A console that couldn't start: why, once, and it's cleared.
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        LinkConsoleState state = app_second_state(app, console);
        if (state == LinkConsoleState::failed && ui->seen[console] != LinkConsoleState::failed)
        {
            say(app, console, error_text(app_second_error(app, console)));
            app_second_stop(app, console, "it couldn't start (cleared)");
            state = app_second_state(app, console);
        }
        ui->seen[console] = state;
    }
}

// The state LINK CABLE draws.
static void fill_state(App* app, LinkCableWindowState* state)
{
    AppLinkUi* ui = &app->link_ui;
    *state = {};
    state->strings = &app->strings;
    const char* game = app->session.host->content_path;
    char fallback[64] = {};
    LinkNames names = link_names_for(app_second_protocol(app), game, app_second_core_name(app), fallback, sizeof(fallback));
    std::snprintf(state->long_name, sizeof(state->long_name), "%s", names.long_name);
    for (uint32_t n = 1; n <= LINK_CABLE_CONSOLES; n++)
    {
        link_names_console(&names, n, false, state->names[n], sizeof(state->names[n]));
        state->own_save[n] = ui->own_save[n];
    }
    game_name(app, state->game_name, sizeof(state->game_name));
    std::snprintf(state->lead, sizeof(state->lead), "%s", ui->lead);
    state->running = ui->running;
    state->most = most_consoles(app);
    state->copy_offered = ui->copy_offered;
    state->asked = ui->asked;
    state->count = ui->count;
    state->game = ui->game;
    state->copy = ui->copy;
    state->now_ms = SDL_GetTicks();
}

void app_link_ui_view(App* app, UiView* view)
{
    AppLinkUi* ui = &app->link_ui;
    view->link_cable_shown = ui->open && ui_top(&app->ui) == UiLayer::link_cable;
    view->link_cable_opening = ui->opening && view->link_cable_shown;
    if (view->link_cable_shown)
    {
        ui->opening = false;
        fill_state(app, &view->link_cable);
    }
}

bool app_link_ui_open(const App* app)
{
    return app->link_ui.open;
}

void app_link_ui_cancel(App* app)
{
    AppLinkUi* ui = &app->link_ui;
    if (ui->open && ui->asked)
    {
        link_request_silence(&ui->request);   // not again this game
    }
    ui->open = false;
}

void app_link_ui_apply(App* app, const UiActions* actions)
{
    AppLinkUi* ui = &app->link_ui;
    const LinkCableWindowAction* action = &actions->link_cable;
    if (!ui->open || !actions->link_cable_drawn)
    {
        return;
    }
    ui->count = action->count;
    ui->game = action->game;
    ui->copy = action->copy;
    if (action->cancel)
    {
        app_close(app, UiLayer::link_cable);   // (its close is app_link_ui_cancel)
        return;
    }
    if (!action->start)
    {
        return;
    }
    ui->open = false;   // answered: it closes
    uint32_t first = ui->running + 1;
    if (ui->game == 1)
    {
        // LOAD GAME for each console, the first now.
        ui->picking_console = first;
        ui->picking_last = ui->count;
        open_load_game(app, first);
        return;
    }
    for (uint32_t console = first; console <= ui->count; console++)
    {
        if (ui->copy && ui->copy_offered)
        {
            copy_save(app, console);
        }
        app_second_set_port(app, console, console - 1);
        app_second_start(app, console, nullptr);
    }
}

bool app_link_ui_picked(App* app, const FilePickerChoice* picked)
{
    AppLinkUi* ui = &app->link_ui;
    if (ui->picking_console == 0)
    {
        return false;
    }
    uint32_t console = ui->picking_console;
    if (picked->content_path[0] == '\0' || !app_second_supported(app))
    {
        ui->picking_console = 0;
        ui->picking_last = 0;
        return true;   // (no game for it: nothing more starts, the game stays)
    }
    app_second_set_port(app, console, console - 1);
    app_second_start(app, console, picked->content_path);
    if (console < ui->picking_last)
    {
        ui->picking_console = console + 1;
        ui->pick_next = true;   // the next console's LOAD GAME, next loop (this one is closing)
    }
    else
    {
        ui->picking_console = 0;
        ui->picking_last = 0;
    }
    return true;
}

// --- The HOLD START card ------------------------------------------------------

// P1's START: a controller on port 1 holding it.
static int32_t p1_start(const App* app)
{
    uint32_t start = static_cast<uint32_t>(InputAction::pad_start);
    for (size_t c = 0; c < app->input.controllers.size(); c++)
    {
        uint32_t index = static_cast<uint32_t>(c);
        if (input_port_has(&app->input, 0, index) && app->input.controllers[c].held_last[start])
        {
            return static_cast<int32_t>(index);
        }
    }
    return -1;
}

// The controller the card names START for: on port 1, the one used last (the
// keyboard sits there too, before a pad that joined later); the first one when
// none was used yet. Not a mouse: it has no START. -1: none.
static int32_t p1_controller(const App* app)
{
    int32_t found = -1;
    uint64_t used_ms = 0;
    const std::vector<uint32_t>* members = &app->input.ports[0];
    for (size_t m = 0; m < members->size(); m++)
    {
        uint32_t index = (*members)[m];
        if (index >= app->input.controllers.size())
        {
            continue;
        }
        const InputDevice* device = input_devices_find_const(&app->input.devices, app->input.controllers[index].device_id);
        if (device == nullptr || !device->connected || device->kind == InputDeviceKind::mouse)
        {
            continue;
        }
        if (found < 0 || device->active_ms > used_ms)
        {
            found = static_cast<int32_t>(index);
            used_ms = device->active_ms;
        }
    }
    return found;
}

void app_link_ui_request(App* app)
{
    AppLinkUi* ui = &app->link_ui;
    LinkRequestInput input = {};
    input.wanted = app->second.session_made ? libretro_link_session_wanted(&app->second.session) : 0;
    input.may_ask = game_running(app) && app_second_supported(app) && most_consoles(app) >= 2 && highest_running(app) == 1 &&
                    !ui->open && ui->picking_console == 0 && !headless_game_away(app);
    input.in_game = game_running(app) && ui_top(&app->ui) == UiLayer::none;
    input.blocked = !app->input_state.remap_prompt.cards.empty();
    input.start_held = p1_start(app) >= 0 || app->input_state.hud_finger == HUD_PRESS_LINK;   // or a finger on the card
    input.now_ms = SDL_GetTicks();
    LinkRequestResult result = link_request_update(&ui->request, &input);
    if (!result.accepted)
    {
        return;
    }
    input_hold_until_released(&app->input);   // the START that accepted doesn't reach the game
    SDL_Log("Link: P1 held START on the card");
    open_link_cable(app, 2, true, -1, -1);
}

void app_link_ui_add_hud(App* app, HudStack* stack, uint64_t now_ms)
{
    const LinkRequest* request = &app->link_ui.request;
    if (!request->card)
    {
        return;
    }
    HudCard card = {};
    char name[sizeof(HudCard::chip)] = {};
    app_link_ui_console_name(app, 1, false, name, sizeof(name));
    std::snprintf(card.chip, sizeof(card.chip), "%s", name);
    std::snprintf(card.title, sizeof(card.title), "%s", piccolo_text(&app->strings, Str::link_card_title));
    std::snprintf(card.corner, sizeof(card.corner), "%u", link_request_seconds_left(request));
    char key[sizeof(HudCard::key)] = {};
    int32_t controller = p1_controller(app);
    if (controller >= 0)
    {
        input_window_action_label(&app->input, &app->input_state.input_sdl, &app->files.layouts, static_cast<uint32_t>(controller),
                                  InputAction::pad_start, key, sizeof(key));
    }
    if (key[0] == '\0')
    {
        std::snprintf(key, sizeof(key), "%s", "START");
    }
    // o [START] ACCEPT, or o TAP AND HOLD HERE TO ACCEPT (hud_action.h).
    hud_action_line(&card, &app->strings, HudAction::accept, key, app_hud_touch(app), link_request_hold_fill(request, now_ms),
                    HUD_PRESS_LINK);
    card.bar = link_request_bar(request);
    card.since_ms = request->card_since_ms;
    hud_view_add_card(stack, &card);
}

void app_link_ui_game_changed(App* app)
{
    link_request_game_changed(&app->link_ui.request);
}

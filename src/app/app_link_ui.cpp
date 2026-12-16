#include "app_link_ui.h"

#include <cstdio>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app.h"
#include "app_game.h"
#include "app_ui_modes.h"
#include "core_catalog.h"
#include "file_picker.h"
#include "input_bindings.h"
#include "link_names.h"
#include "piccolo_settings.h"
#include "piccolo_text.h"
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
        AppConsoleState state = app_second_state(app, console);
        bool runs = state == AppConsoleState::running || state == AppConsoleState::starting;
        if (runs && app_second_port(app, console) == port)
        {
            return console;
        }
    }
    uint32_t console = port + 1;
    return console >= 2 && console <= max && app_second_state(app, console) == AppConsoleState::stopped ? console : 0;
}

// A port another console plays (not `console`).
static bool port_taken(const App* app, uint32_t port, uint32_t console)
{
    uint32_t max = app_second_max_consoles(app);
    for (uint32_t other = 2; other <= max; other++)
    {
        AppConsoleState state = app_second_state(app, other);
        if (other != console && (state == AppConsoleState::running || state == AppConsoleState::starting) &&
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
    bool before_runs = app_second_state(app, console - 1) == AppConsoleState::running;
    return before_runs && app_second_state(app, console) == AppConsoleState::stopped && !port_taken(app, port, console);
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
            AppConsoleState state = app_second_state(app, console);
            bool runs = state == AppConsoleState::running || state == AppConsoleState::starting;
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
    bool may_open = game_running(app) && !ui_up && ui_top(&app->ui) == UiLayer::none && ui->choice_console == 0 &&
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
    ui->choice_console = consoles[port];
    ui->choice_port = port;
    ui->choice_controller = controller;
    input_hold_until_released(&app->input);   // the START that opened it doesn't press the choice
    SDL_Log("Link: START on port %u opens console %u's choice", port + 1, consoles[port]);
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

static Str error_text(AppConsoleError error)
{
    switch (error)
    {
        case AppConsoleError::core_copy:
            return Str::link_failed_core_copy;
        case AppConsoleError::no_console:
            return Str::link_failed_no_console;
        case AppConsoleError::core_load:
            return Str::link_failed_core_load;
        case AppConsoleError::game_load:
        case AppConsoleError::none:
            break;
    }
    return Str::link_failed_game_load;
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
        if (console != 0 && app_second_state(app, console) == AppConsoleState::stopped)
        {
            ui->choice_console = console;
            ui->choice_port = port;
            ui->choice_controller = widget->console_start_controller;
            app_close(app, UiLayer::ports);   // the choice takes the screen (its moves happen now)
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
            std::snprintf(line, sizeof(line), "%s %s", piccolo_text(&app->strings, Str::link_hold_to_stop), name);
            set_status(app, line);
        }
    }
    widget->console_start_port = -1;
    widget->console_start_controller = -1;
    widget->console_stop_port = -1;
    widget->console_hint_port = -1;

    // The choice and LOAD GAME go with the cable (EXPERIMENTAL FEATURES off,
    // the game ended); LOAD GAME closed without a pick.
    if (!supported)
    {
        ui->choice_console = 0;
    }
    if (ui->picking_console != 0 && (!supported || !app->settings_state.picker.open))
    {
        ui->picking_console = 0;
    }
    // A console that couldn't start: why, once, and it's cleared.
    for (uint32_t console = 2; console <= APP_LINK_CONSOLES_MAX; console++)
    {
        AppConsoleState state = app_second_state(app, console);
        if (state == AppConsoleState::failed && ui->seen[console] != AppConsoleState::failed)
        {
            say(app, console, error_text(app_second_error(app, console)));
            app_second_stop(app, console, "it couldn't start (cleared)");
            state = app_second_state(app, console);
        }
        ui->seen[console] = state;
    }
}

void app_link_ui_view(App* app, UiView* view)
{
    AppLinkUi* ui = &app->link_ui;
    view->link_choice_shown = ui->choice_console != 0;
    if (!view->link_choice_shown)
    {
        return;
    }
    char title[64] = {};
    app_link_ui_console_name(app, ui->choice_console, true, title, sizeof(title));
    std::string device;
    if (ui->choice_controller >= 0 && static_cast<size_t>(ui->choice_controller) < app->input.controllers.size())
    {
        device = input_controller_label(&app->input, static_cast<uint32_t>(ui->choice_controller));
    }
    link_choice_window_state(&view->link_choice, &app->strings, title, device.c_str());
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

// START A DIFFERENT GAME: LOAD GAME for the console, its CORE the game's.
static void open_load_game(App* app, uint32_t console, uint32_t port)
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
        return;
    }
    app->link_ui.picking_console = console;
    app->link_ui.picking_port = port;
}

void app_link_ui_apply(App* app, const UiActions* actions)
{
    AppLinkUi* ui = &app->link_ui;
    LinkChoice choice = actions->link_choice.choice;
    if (ui->choice_console == 0 || choice == LinkChoice::none)
    {
        return;
    }
    uint32_t console = ui->choice_console;
    uint32_t port = ui->choice_port;
    ui->choice_console = 0;   // answered: it closes
    if (choice == LinkChoice::same)
    {
        app_second_set_port(app, console, port);
        app_second_start(app, console, nullptr);
    }
    else if (choice == LinkChoice::different)
    {
        open_load_game(app, console, port);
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
    ui->picking_console = 0;
    if (picked->content_path[0] == '\0' || !app_second_supported(app))
    {
        return true;   // (no game for it: nothing starts, the game stays)
    }
    app_second_set_port(app, console, ui->picking_port);
    app_second_start(app, console, picked->content_path);
    return true;
}

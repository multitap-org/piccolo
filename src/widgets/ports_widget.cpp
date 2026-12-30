#include "ports_widget.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#include "retro_ui.h"

#include "host_hash.h"
#include "input_devices.h"
#include "piccolo_text.h"
#include "touch_device.h"   // an on-screen pad: no REMAP

// The directions and BACK, as bits of PortsWidget::held.
constexpr uint8_t HELD_LEFT  = 1;
constexpr uint8_t HELD_RIGHT = 2;
constexpr uint8_t HELD_UP    = 4;
constexpr uint8_t HELD_DOWN  = 8;
constexpr uint8_t HELD_BACK  = 16;
constexpr uint8_t HELD_ACCEPT = 32;

// ---------------------------------------------------------------------------
// State (no GUI): who is where
// ---------------------------------------------------------------------------

// A controller the view shows: its device connected, not ignored. The mouse
// is a chip like the keyboard: on port 1 by default, moved, linked and taken
// off like any other (Andrés, 2026-12-25).
static const InputDevice* shown_device(const InputSystem* input, uint32_t controller)
{
    if (controller >= input->controllers.size())
    {
        return nullptr;
    }
    const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
    if (device == nullptr || !device->connected || input_devices_ignored(device))
    {
        return nullptr;
    }
    return device;
}

static uint32_t port_bit(int32_t port)
{
    return 1u << static_cast<uint32_t>(port);
}

static uint32_t count_ports(uint32_t ports)
{
    uint32_t count = 0;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        count += (ports >> p) & 1u;
    }
    return count;
}

static int32_t first_port(uint32_t ports)
{
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        if ((ports & (1u << p)) != 0)
        {
            return static_cast<int32_t>(p);
        }
    }
    return INPUT_NO_PORT;
}

// The ports the router has a controller on (a bit each).
static uint32_t router_ports(const InputSystem* input, uint32_t controller)
{
    uint32_t ports = 0;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        ports |= input_port_has(input, p, controller) ? 1u << p : 0u;
    }
    return ports;
}

static bool chip_before(const PortsViewChip& a, const PortsViewChip& b)   // (std::stable_sort's)
{
    return a.label < b.label;
}

// MULTIPORT: a device's copies first, alphabetically (Andrés, 2026-12-08);
// the rest as they joined.
static void order_copies(PortsViewColumn* column)
{
    std::vector<PortsViewChip> copies;
    std::vector<PortsViewChip> rest;
    for (size_t i = 0; i < column->chips.size(); i++)
    {
        const PortsViewChip* chip = &column->chips[i];
        if (chip->linked && !chip->gone)
        {
            copies.push_back(*chip);
        }
        else
        {
            rest.push_back(*chip);
        }
    }
    std::stable_sort(copies.begin(), copies.end(), chip_before);
    column->chips = copies;
    for (size_t i = 0; i < rest.size(); i++)
    {
        column->chips.push_back(rest[i]);
    }
}

static uint64_t port_summary(const PortsWidget* widget, const InputSystem* input, uint32_t port)
{
    const std::string* player = &widget->players[port].name;
    uint64_t summary = HOST_HASH_START;
    for (size_t i = 0; i < player->size(); i++)
    {
        summary = host_hash_mix(summary, static_cast<uint8_t>((*player)[i]));
    }
    const std::vector<uint32_t>* members = &input->ports[port];
    for (size_t m = 0; m < members->size(); m++)
    {
        const InputDevice* device = shown_device(input, (*members)[m]);
        if (device != nullptr)
        {
            summary = host_hash_mix(host_hash_mix(summary, (*members)[m]), device->id);
        }
    }
    return summary;
}

static uint64_t out_summary(const InputSystem* input)
{
    uint64_t summary = HOST_HASH_START;
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        const InputDevice* device = shown_device(input, controller);
        if (device != nullptr && input_controller_port(input, controller) == INPUT_NO_PORT)
        {
            summary = host_hash_mix(host_hash_mix(summary, controller), device->id);
        }
    }
    return summary;
}

// A remote pad: whose (the network's peer), or false.
static bool remote_peer(const InputNet* net, uint32_t device_id, uint32_t* peer)
{
    if (net == nullptr)
    {
        return false;
    }
    for (uint32_t owner = 0; owner < NET_MAX_PEERS; owner++)
    {
        for (uint32_t pad = 0; pad < NET_INPUT_MAX_PADS; pad++)
        {
            if (net->pads[owner][pad].active && net->pads[owner][pad].device == device_id)
            {
                *peer = owner;
                return true;
            }
        }
    }
    return false;
}

// `ports`: the ports it's on (two or more: a linked copy).
static void add_chip(PortsViewColumn* column, const std::vector<PortsViewChip>* before, const InputSystem* input,
                     const InputNet* net, uint32_t controller, const InputDevice* device, uint32_t ports)
{
    PortsViewChip chip;
    chip.key = controller;
    chip.label = input_controller_label(input, controller);
    chip.linked = count_ports(ports) > 1;
    chip.adds = device->kind == InputDeviceKind::keyboard;   // no LINK: SPLIT
    chip.no_remap = touch_device_screen_pad(device);          // its EDIT LAYOUT instead
    // GUI's flag; dimmed on what always drives the UI (the keyboard, the
    // touch pad, the mouse: its pointer).
    chip.gui = input_controller_drives_ui(input, controller) || device->kind == InputDeviceKind::mouse;
    chip.gui_dim = chip.gui && !input_controller_in_gui(input, controller);
    chip.shows_activity = true;   // lit while used (set_activity), as in INPUT's lists
    uint32_t peer = 0;
    chip.has_ping = remote_peer(net, device->id, &peer);
    // The last ping it had (refreshed every so often).
    for (size_t i = 0; i < before->size(); i++)
    {
        if ((*before)[i].key == controller && !(*before)[i].gone)
        {
            chip.ping_known = (*before)[i].ping_known;
            chip.ping_ms = (*before)[i].ping_ms;
        }
    }
    column->chips.push_back(chip);
}

// NETPLAY's players on other devices: chips with no controller behind them.
constexpr uint32_t PLAYER_KEY = 0xFFFFFF00u;   // + the port

static void add_player_chip(const PortsWidget* widget, PortsViewColumn* column, int32_t port)
{
    if (port < 0 || widget->players[port].name.empty())
    {
        return;
    }
    const PortsWidgetPlayer* player = &widget->players[port];
    PortsViewChip chip;
    chip.key = PLAYER_KEY + static_cast<uint32_t>(port);
    chip.label = player->name;
    chip.no_remap = true;
    chip.has_ping = true;
    chip.ping_known = player->ping_known;
    chip.ping_ms = player->ping_ms;
    column->chips.push_back(chip);
}

void ports_widget_set_player(PortsWidget* widget, uint32_t port, const char* name, bool ping_known, uint32_t ping_ms)
{
    if (port >= INPUT_PORT_COUNT || port >= PORTS_VIEW_MAX_PORTS)
    {
        return;
    }
    PortsWidgetPlayer* player = &widget->players[port];
    if (player->name != name)
    {
        player->name = name;   // (the same name every frame: no allocation)
    }
    player->ping_known = ping_known;
    player->ping_ms = ping_ms;
    std::vector<PortsViewChip>* chips = &widget->view.ports[port].chips;
    for (size_t i = 0; i < chips->size(); i++)
    {
        if ((*chips)[i].key == PLAYER_KEY + port)
        {
            (*chips)[i].ping_known = ping_known;
            (*chips)[i].ping_ms = ping_ms;
        }
    }
}

static bool has_chip(const PortsViewColumn* column, uint32_t key, bool gone)
{
    for (size_t i = 0; i < column->chips.size(); i++)
    {
        if (column->chips[i].key == key && column->chips[i].gone == gone)
        {
            return true;
        }
    }
    return false;
}

// A port's chips again (`port` INPUT_NO_PORT: OUT). Greyed ones stay (until
// the tabs go down) unless that controller is back.
static void rebuild(const PortsWidget* widget, PortsViewColumn* column, const InputSystem* input, const InputNet* net, int32_t port)
{
    std::vector<PortsViewChip> before;
    before.swap(column->chips);
    if (port >= 0)
    {
        const std::vector<uint32_t>* members = &input->ports[port];
        for (size_t m = 0; m < members->size(); m++)
        {
            const InputDevice* device = shown_device(input, (*members)[m]);
            if (device != nullptr)
            {
                add_chip(column, &before, input, net, (*members)[m], device, router_ports(input, (*members)[m]));
            }
        }
    }
    else
    {
        for (size_t c = 0; c < input->controllers.size(); c++)
        {
            uint32_t controller = static_cast<uint32_t>(c);
            const InputDevice* device = shown_device(input, controller);
            if (device != nullptr && input_controller_port(input, controller) == INPUT_NO_PORT)
            {
                add_chip(column, &before, input, net, controller, device, 0);
            }
        }
    }
    add_player_chip(widget, column, port);
    for (size_t i = 0; i < before.size(); i++)
    {
        if (before[i].gone && !has_chip(column, before[i].key, false))
        {
            column->chips.push_back(before[i]);
        }
    }
    order_copies(column);
}

// Who is in GUI (the flags).
static uint64_t gui_summary(const InputSystem* input)
{
    uint64_t summary = HOST_HASH_START;
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        if (input_controller_drives_ui(input, controller))
        {
            summary = host_hash_mix(summary, controller);
        }
    }
    return summary;
}

// (DEVICES' columns: below, with the board.)
static void rebuild_board(PortsWidget* widget, const InputSystem* input, const InputNet* net);

void ports_widget_update(PortsWidget* widget, const InputSystem* input, const InputNet* net, const InputFrame* frame,
                         uint32_t port_count, bool quiet, uint64_t now_ms)
{
    PortsView* view = &widget->view;
    if (port_count == 0)
    {
        if (widget->known || widget->open)
        {
            ports_view_reset(view);
            widget->port_count = 0;
            widget->known = false;
            widget->open = false;
        }
        return;
    }
    port_count = port_count > INPUT_PORT_COUNT ? INPUT_PORT_COUNT : port_count;
    // Another number of ports while DEVICES is open (a link console stopped
    // or started): the board keeps its pick and its scroll, shown on the new
    // columns (a pick on a column gone is dropped).
    if (widget->known && widget->open && port_count != widget->port_count)
    {
        widget->port_count = port_count;
        view->port_count = port_count;
        if (view->has_pick && view->picked_port >= static_cast<int32_t>(port_count))
        {
            view->has_pick = false;
        }
        rebuild_board(widget, input, net);
        return;
    }
    // A new game, or another number of ports: taken as they are, no tabs.
    if (!widget->known || port_count != widget->port_count)
    {
        ports_view_reset(view);
        widget->port_count = port_count;
        widget->known = true;
        view->port_count = port_count;
        for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
        {
            rebuild(widget, &view->ports[p], input, net, static_cast<int32_t>(p));
            widget->summary[p] = port_summary(widget, input, p);
        }
        rebuild(widget, &view->out, input, net, INPUT_NO_PORT);
        widget->out_summary = out_summary(input);
        widget->gui_summary = gui_summary(input);
        return;
    }
    uint64_t gui = gui_summary(input);
    bool gui_changed = gui != widget->gui_summary;
    widget->gui_summary = gui;
    if (widget->open)
    {
        // DEVICES: the columns again when the router changes (a move, a
        // join, a pad gone) or GUI does; no tabs meanwhile.
        bool router_changed = gui_changed;
        uint64_t board_out = out_summary(input);
        router_changed = router_changed || board_out != widget->board_out_summary;
        widget->board_out_summary = board_out;
        for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
        {
            uint64_t summary = port_summary(widget, input, p);
            router_changed = router_changed || summary != widget->board_summary[p];
            widget->board_summary[p] = summary;
        }
        if (router_changed)
        {
            rebuild_board(widget, input, net);
        }
        // (The summaries stay as before DEVICES: when it closes, what moved
        // makes the tabs rise and shows it.)
        return;
    }
    bool changed[PORTS_VIEW_MAX_PORTS] = {};
    bool any = false;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        uint64_t summary = port_summary(widget, input, p);
        if (summary != widget->summary[p] || gui_changed)
        {
            changed[p] = summary != widget->summary[p] && p < port_count;   // (ports not shown change unseen; GUI's flags only redrawn)
            widget->summary[p] = summary;
            rebuild(widget, &view->ports[p], input, net, static_cast<int32_t>(p));
            any = any || changed[p];
        }
    }
    uint64_t out = out_summary(input);
    if (out != widget->out_summary || gui_changed)
    {
        widget->out_summary = out;
        rebuild(widget, &view->out, input, net, INPUT_NO_PORT);
    }
    // A controller whose device went away: greyed on the port it left.
    if (frame->left_port >= 0 && frame->left_port < static_cast<int32_t>(port_count) && frame->left_controller >= 0 &&
        !widget->open)
    {
        uint32_t controller = static_cast<uint32_t>(frame->left_controller);
        PortsViewColumn* column = &view->ports[frame->left_port];
        if (!has_chip(column, controller, true) && controller < input->controllers.size())
        {
            PortsViewChip gone;
            gone.key = controller;
            gone.label = input_controller_label(input, controller);
            gone.gone = true;
            column->chips.push_back(gone);
        }
        changed[frame->left_port] = true;
        any = true;
    }
    if (any && !widget->open && !quiet)
    {
        ports_view_pop(view, changed, now_ms);
    }
}

bool ports_widget_showing(const PortsWidget* widget)
{
    return widget->open || ports_view_tabs_visible(&widget->view);
}

static void set_pings_in(PortsViewColumn* column, const InputSystem* input, const InputNet* net, const bool* known,
                         const uint32_t* ping_ms)
{
    for (size_t i = 0; i < column->chips.size(); i++)
    {
        PortsViewChip* chip = &column->chips[i];
        uint32_t peer = 0;
        if (!chip->has_ping || chip->gone || chip->key >= input->controllers.size() ||
            !remote_peer(net, input->controllers[chip->key].device_id, &peer))
        {
            continue;
        }
        chip->ping_known = known[peer];
        chip->ping_ms = ping_ms[peer];
    }
}

void ports_widget_set_pings(PortsWidget* widget, const InputSystem* input, const InputNet* net, const bool* known,
                            const uint32_t* ping_ms)
{
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        set_pings_in(&widget->view.ports[p], input, net, known, ping_ms);
    }
    set_pings_in(&widget->view.out, input, net, known, ping_ms);
}

static PortsViewText view_text(const Localization* strings)
{
    PortsViewText text;
    text.tab = piccolo_text(strings, Str::ports_tab);
    text.port = piccolo_text(strings, Str::ports_port);
    text.ping = piccolo_text(strings, Str::ports_ping);
    text.nobody = piccolo_text(strings, Str::ports_nobody);
    text.off = piccolo_text(strings, Str::ports_off);
    text.out = piccolo_text(strings, Str::ports_out);
    text.title = piccolo_text(strings, Str::ports_title);
    text.done = piccolo_text(strings, Str::ports_done);
    text.help = "";   // (the button guide's line says the keys, or where to tap)
    text.remap = piccolo_text(strings, Str::ports_remap);
    text.link = piccolo_text(strings, Str::ports_link);
    text.unlink = piccolo_text(strings, Str::ports_unlink);
    text.add_mapping = piccolo_text(strings, Str::ports_split);   // (retroui's name for SPLIT's label)
    text.move_here = piccolo_text(strings, Str::ports_move_here);
    text.start = piccolo_text(strings, Str::ports_start);
    text.stop = piccolo_text(strings, Str::ports_stop);
    text.gui = piccolo_text(strings, Str::ports_gui);
    return text;
}

void ports_widget_state(PortsWidgetState* state, const Localization* strings, bool menu_shown, bool rows, bool touch,
                        uint64_t now_ms)
{
    state->text = view_text(strings);
    state->menu_shown = menu_shown;
    state->rows = rows;
    state->touch = touch;
    state->not_in_gui = piccolo_text(strings, Str::ports_not_in_gui);
    state->now_ms = now_ms;
}

// ---------------------------------------------------------------------------
// Drawing (retroui's ports_view, in piccolo's words)
// ---------------------------------------------------------------------------

void ports_widget_draw_tabs(PortsWidget* widget, const PortsWidgetState* state, RetroUiFont* pixel_font, int32_t scale)
{
    widget->view.waiting = state->waiting;
    ports_view_draw_tabs(&widget->view, pixel_font, scale, &state->text, state->menu_shown, widget->open, state->front, state->now_ms);
}

// How long a pad not in GUI sees its line.
constexpr uint64_t GUI_NOTE_MS = 4000;

// What a mouse did on it goes to the action (the moves happen in apply).
void ports_widget_draw_board(PortsWidget* widget, const PortsWidgetState* state, RetroUiFont* pixel_font, int32_t scale,
                             PortsWidgetAction* action)
{
    if (!widget->open)
    {
        return;
    }
    // A pad not in GUI pressed a menu button: one line, in the lit color
    // (the board's help row; otherwise the button guide's line says the keys).
    PortsViewText text = state->text;
    bool note = widget->gui_note_ms != 0 && state->now_ms >= widget->gui_note_ms && state->now_ms - widget->gui_note_ms < GUI_NOTE_MS;
    widget->view.help_lit = note;
    if (note)
    {
        std::snprintf(widget->help, sizeof(widget->help), state->not_in_gui, widget->gui_note_name.c_str());
        text.help = widget->help;
    }
    PortsViewBoardInput clicks;
    widget->view.rows = state->rows;
    widget->view.touch = state->touch;
    widget->view.bottom_room = retro_ui_guide_height();   // the button guide's line stays uncovered (r2a041)
    for (uint32_t p = 0; p < INPUT_PORT_COUNT && p < PORTS_VIEW_MAX_PORTS; p++)
    {
        widget->view.ports[p].console = widget->console_button[p];
        widget->view.ports[p].console_name = widget->console_name[p];
        widget->view.ports[p].console_held = widget->console_held[p];
    }
    ports_view_draw_board(&widget->view, pixel_font, scale, &text, state->now_ms, &clicks);
    action->move = clicks.move;
    action->link = clicks.link;
    action->unlink = clicks.unlink;
    action->gui = clicks.gui;
    action->key = clicks.key;
    action->port = clicks.port;
    action->from = clicks.from;
    action->done = clicks.done;
    action->remap = clicks.remap;
    action->console = clicks.console;
    action->console_down = clicks.console_down;
    if (clicks.console || clicks.console_down)
    {
        action->port = clicks.port;
    }
}

void ports_widget_set_console(PortsWidget* widget, uint32_t port, PortsViewConsole button, const char* name)
{
    if (port >= INPUT_PORT_COUNT)
    {
        return;
    }
    widget->console_button[port] = button;
    if (port < PORTS_VIEW_MAX_PORTS)
    {
        widget->view.ports[port].console = button;   // (the cursor's stops, before the board draws it)
    }
    if (widget->console_name[port] != name)
    {
        widget->console_name[port] = name;   // (the same name every frame: no allocation)
    }
    if (button != PortsViewConsole::owned)
    {
        widget->console_held[port] = 0.0f;
    }
}

// How far a held STOP has gone (0 .. 1): while down and not fired yet.
static float stop_progress(const InputTapHold* button, uint64_t now_ms)
{
    if (!button->down || button->hold.fired || button->hold.since_ms == 0 || now_ms < button->hold.since_ms)
    {
        return 0.0f;
    }
    float progress = static_cast<float>(now_ms - button->hold.since_ms) / static_cast<float>(INPUT_LONG_PRESS_MS);
    return progress > 1.0f ? 1.0f : progress;
}

// ---------------------------------------------------------------------------
// Apply (no GUI): DEVICES' moves, at once
// ---------------------------------------------------------------------------

static uint8_t held_bits(const InputSystem* input, uint32_t controller)
{
    uint32_t bits = 0;
    bits |= input_controller_action_held(input, controller, InputAction::ui_left) ? HELD_LEFT : 0u;
    bits |= input_controller_action_held(input, controller, InputAction::ui_right) ? HELD_RIGHT : 0u;
    bits |= input_controller_action_held(input, controller, InputAction::ui_up) ? HELD_UP : 0u;
    bits |= input_controller_action_held(input, controller, InputAction::ui_down) ? HELD_DOWN : 0u;
    bits |= input_controller_action_held(input, controller, InputAction::ui_back) ? HELD_BACK : 0u;
    bits |= input_controller_action_held(input, controller, InputAction::ui_accept) ? HELD_ACCEPT : 0u;
    return static_cast<uint8_t>(bits);
}

// A controller on those ports only (0 = on none: DISABLED, which takes it
// out of GUI too, unless it's the last one there). The ports it stays on
// keep their place in the members' order.
static void set_ports(InputSystem* input, uint32_t controller, uint32_t ports)
{
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        if ((ports & (1u << p)) != 0)
        {
            input_port_add(input, p, controller);
        }
        else
        {
            input_port_remove(input, p, controller);
        }
    }
    if (ports == 0)
    {
        input_gui_set(input, controller, false);   // (refused for the last one)
        input_controller_disable(input, controller);   // DISABLED: its START doesn't join it again
    }
}

// No shown controller is on this port.
static bool port_empty(const InputSystem* input, int32_t port)
{
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        if (shown_device(input, controller) != nullptr && (router_ports(input, controller) & port_bit(port)) != 0)
        {
            return false;
        }
    }
    return true;
}

// Another device's player has this port (input_ports_only).
static bool port_elsewhere(const InputSystem* input, int32_t port)
{
    return port >= 0 && input->only_port != INPUT_NO_PORT && port != input->only_port;
}

// A mouse's move: the copy on `from` to `to`, unless `to` has it already.
static int32_t move_to(InputSystem* input, uint32_t controller, int32_t from, int32_t to)
{
    uint32_t ports = router_ports(input, controller);
    if (shown_device(input, controller) == nullptr || to == from || port_elsewhere(input, to) || (to >= 0 && (ports & port_bit(to)) != 0))
    {
        return from;
    }
    uint32_t next = from >= 0 ? ports & ~port_bit(from) : ports;
    next |= to >= 0 ? port_bit(to) : 0u;
    set_ports(input, controller, next);
    return to == INPUT_NO_PORT && next != 0 ? first_port(next) : to;
}

// The copy on `from` (-1: OUT) one port to the left or right, over the ports
// that have it already (Andrés, 2026-12-08: it skips ahead). OUT takes that
// copy off. Returns the column the pick goes to: the copy's new port, or
// another copy when it went OUT and the controller is still on some.
static int32_t move_by(const PortsWidget* widget, InputSystem* input, uint32_t controller, int32_t from, int32_t direction)
{
    uint32_t ports = router_ports(input, controller);
    int32_t last = static_cast<int32_t>(widget->port_count) - 1;
    int32_t to = from + direction;
    while (to >= 0 && to <= last && ((ports & port_bit(to)) != 0 || port_elsewhere(input, to)))
    {
        to += direction;
    }
    if (to < INPUT_NO_PORT || to > last || to == from)
    {
        return from;
    }
    return move_to(input, controller, from, to);
}

// LINK: a copy on the next empty port after `from` (round); with none empty,
// the next port without it, which it then shares (Andrés, 2026-12-08).
// Returns the new copy's port, or -1 when it's on every port already.
static int32_t link_copy(const PortsWidget* widget, InputSystem* input, uint32_t controller, int32_t from)
{
    uint32_t ports = router_ports(input, controller);
    int32_t count = static_cast<int32_t>(widget->port_count);
    int32_t start = from >= 0 ? from : -1;
    for (int32_t pass = 0; pass < 2; pass++)
    {
        for (int32_t step = 1; step <= count; step++)
        {
            int32_t port = (start + step + count) % count;
            if ((ports & port_bit(port)) == 0 && !port_elsewhere(input, port) && (pass == 1 || port_empty(input, port)))
            {
                set_ports(input, controller, ports | port_bit(port));
                return port;
            }
        }
    }
    return INPUT_NO_PORT;
}

// UNLINK: the copy on `from` off (only one of several). Returns the column
// the pick goes to (another copy).
static int32_t unlink_copy(InputSystem* input, uint32_t controller, int32_t from)
{
    uint32_t ports = router_ports(input, controller);
    if (from < 0 || (ports & port_bit(from)) == 0 || count_ports(ports) < 2)
    {
        return from;
    }
    uint32_t next = ports & ~port_bit(from);
    set_ports(input, controller, next);
    return first_port(next);
}

// SPLIT: one more player on keyboard `device_id`, the app's to do (it makes
// it and calls ports_widget_place_split). `picks`: the pick goes to it.
static void ask_split(PortsWidget* widget, uint32_t device_id, bool picks)
{
    widget->split = true;
    widget->split_device = device_id;
    widget->split_picks = picks;
}

// LINK on a controller (the keyboard's: SPLIT, the app's to do).
// Returns the column the pick goes to.
static int32_t link_or_split(PortsWidget* widget, InputSystem* input, uint32_t controller, int32_t from, bool picks)
{
    const InputDevice* device = shown_device(input, controller);
    if (device == nullptr || device->game_only)
    {
        return from;
    }
    if (device->kind == InputDeviceKind::keyboard)
    {
        ask_split(widget, device->id, picks);
        return from;
    }
    int32_t port = link_copy(widget, input, controller, from);
    return port == INPUT_NO_PORT ? from : port;
}

int32_t ports_widget_port_of(const PortsWidget* widget, const InputSystem* input, uint32_t controller)
{
    if (controller >= input->controllers.size())
    {
        return INPUT_NO_PORT;
    }
    uint32_t ports = router_ports(input, controller);
    int32_t picked = 0;
    if (widget->open && widget->view.picked == controller && ports_view_picked_column(&widget->view, &picked) && picked >= 0 &&
        (ports & port_bit(picked)) != 0)
    {
        return picked;
    }
    return first_port(ports);
}

// The pick, if it's a device shown on the board.
static bool live_pick(const PortsWidget* widget, const InputSystem* input, uint32_t* controller)
{
    int32_t column = 0;
    if (!widget->open || !widget->view.has_pick || widget->view.done_focus ||
        !ports_view_picked_column(&widget->view, &column) || shown_device(input, widget->view.picked) == nullptr)
    {
        return false;
    }
    *controller = widget->view.picked;
    return true;
}

bool ports_widget_gui_can_toggle(const PortsWidget* widget, const InputSystem* input)
{
    uint32_t controller = 0;
    if (!live_pick(widget, input, &controller) || !input_gui_eligible(input, controller))
    {
        return false;
    }
    return !input_controller_in_gui(input, controller) || input_gui_count(input) > 1;
}

void ports_widget_guide_facts(const PortsWidget* widget, const InputSystem* input, ButtonGuideFacts* facts)
{
    // MULTIPORT: Y on the pick (LINK held, a tap to its next copy), as
    // the board does it: on a port or OUT, never a remote pad's (it
    // moves from its own device's DEVICES).
    const PortsView* ports_view = &widget->view;
    int32_t pick_port = 0;
    if (ports_view_picked_column(ports_view, &pick_port) && !ports_view->done_focus)
    {
        const std::vector<PortsViewChip>* chips =
            pick_port >= 0 ? &ports_view->ports[pick_port].chips : &ports_view->out.chips;
        for (size_t i = 0; i < chips->size(); i++)
        {
            const PortsViewChip* chip = &(*chips)[i];
            const InputDevice* device =
                chip->key < input->controllers.size()
                    ? input_devices_find_const(&input->devices, input->controllers[chip->key].device_id)
                    : nullptr;
            if (chip->key == ports_view->picked && !chip->gone && device != nullptr && !device->game_only)
            {
                facts->link = true;
                facts->adds = chip->adds;
                facts->linked = chip->linked;
            }
        }
    }
    // The grid's cursor: A grabs the chip under it; carrying, A drops it.
    facts->carrying = ports_view->grabbed;
    facts->grab = ports_view->has_pick && !ports_view->done_focus && !ports_view->grabbed &&
                  shown_device(input, ports_view->picked) != nullptr;
    // The cursor on a console card: its chip's word (a dimmed START says nothing).
    bool on_card = ports_view->cursor_free && ports_view->console_focus && !ports_view->done_focus &&
                   ports_view->cursor_port >= 0 && ports_view->cursor_port < static_cast<int32_t>(PORTS_VIEW_MAX_PORTS);
    PortsViewConsole card = on_card ? ports_view->ports[ports_view->cursor_port].console : PortsViewConsole::none;
    facts->console_start = card == PortsViewConsole::start;
    facts->console_stop = card == PortsViewConsole::owned;
    // GUI: UP held on the pick, where it can change (never the last one out).
    facts->gui = !ports_view->done_focus && ports_widget_gui_can_toggle(widget, input);
}

// GUI in / out for the pick (never the last one out).
static void toggle_gui(const PortsWidget* widget, InputSystem* input)
{
    uint32_t controller = 0;
    if (ports_widget_gui_can_toggle(widget, input) && live_pick(widget, input, &controller))
    {
        input_gui_set(input, controller, !input_controller_in_gui(input, controller));
    }
}

// The board's columns: who the router has where (on several ports, N:N, too).
static void rebuild_board(PortsWidget* widget, const InputSystem* input, const InputNet* net)
{
    for (int32_t column = -1; column < static_cast<int32_t>(INPUT_PORT_COUNT); column++)
    {
        PortsViewColumn* list = column < 0 ? &widget->view.out : &widget->view.ports[column];
        std::vector<PortsViewChip> before;
        before.swap(list->chips);
        for (size_t c = 0; c < input->controllers.size(); c++)
        {
            uint32_t controller = static_cast<uint32_t>(c);
            const InputDevice* device = shown_device(input, controller);
            if (device == nullptr)
            {
                continue;
            }
            uint32_t ports = router_ports(input, controller);
            bool here = column < 0 ? ports == 0 : (ports & port_bit(column)) != 0;
            if (here)
            {
                add_chip(list, &before, input, net, controller, device, ports);
            }
        }
        add_player_chip(widget, list, column);
        order_copies(list);
    }
}

void ports_widget_place_split(PortsWidget* widget, InputSystem* input, uint32_t controller)
{
    if (!widget->open || controller >= input->controllers.size())
    {
        return;
    }
    // After its keyboard's first player's port, as LINK goes after the copy.
    int32_t first = input_first_controller(input, input->controllers[controller].device_id);
    int32_t from = first >= 0 ? first_port(router_ports(input, static_cast<uint32_t>(first))) : INPUT_NO_PORT;
    int32_t port = link_copy(widget, input, controller, from);
    // Its chip at once, so the pick holds (the next update redraws the
    // columns with the pings).
    rebuild_board(widget, input, nullptr);
    if (widget->split_picks)
    {
        ports_view_pick(&widget->view, controller, port);
    }
}

// The per-controller buttons, sized as controllers come; a new one's held
// buttons do nothing until let go.
static void buttons_fit(PortsWidget* widget, const InputSystem* input)
{
    size_t count = input->controllers.size();
    size_t before = widget->held.size();
    if (before == count && widget->gui_buttons.size() == count)
    {
        return;
    }
    widget->held.resize(count, 0);
    widget->link_buttons.resize(count);
    widget->console_accepts.resize(count);
    widget->gui_buttons.resize(count);
    widget->remap_holds.resize(count);
    for (size_t c = before; c < count; c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        widget->held[c] = held_bits(input, controller);
        bool y_held = input_controller_action_held(input, controller, InputAction::ui_alternate);
        widget->link_buttons[c] = InputTapHold{};
        widget->link_buttons[c].down = y_held;
        widget->link_buttons[c].hold.fired = y_held;   // (neither a tap nor a hold until let go)
        bool accept_held = (widget->held[c] & HELD_ACCEPT) != 0;
        widget->console_accepts[c] = InputTapHold{};
        widget->console_accepts[c].down = accept_held;
        widget->console_accepts[c].hold.fired = accept_held;
        bool up_held = (widget->held[c] & HELD_UP) != 0;
        widget->gui_buttons[c] = InputTapHold{};
        widget->gui_buttons[c].down = up_held;
        widget->gui_buttons[c].hold.fired = up_held;
        widget->remap_holds[c] = InputHold{};
        widget->remap_holds[c].fired = input_controller_action_held(input, controller, InputAction::hotkey_remap);
    }
}

void ports_widget_open(PortsWidget* widget, const InputSystem* input, int32_t opener)
{
    PortsView* view = &widget->view;
    widget->open = true;
    view->popped_ms = 0;
    ports_view_open_board(view);   // slides up again; placed at once on the first draw
    // What's held now (the hotkey that opened it) does nothing until let go.
    widget->held.clear();
    widget->gui_buttons.clear();
    buttons_fit(widget, input);
    widget->wizard_controller = -1;
    widget->wizard_port = -1;
    widget->split = false;
    widget->gui_note_ms = 0;
    widget->back_dropped = false;
    widget->console_touch = InputTapHold{};
    widget->console_touch_port = -1;
    widget->console_start_port = -1;
    widget->console_start_controller = -1;
    widget->console_stop_port = -1;
    widget->console_hint_port = -1;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        widget->board_summary[p] = port_summary(widget, input, p);
    }
    widget->board_out_summary = 0;   // (unlike any: the next update rebuilds the columns with the pings)
    rebuild_board(widget, input, nullptr);
    // The cursor on the opening pad's own chip (Andrés, 2026-12-16), else
    // the first GUI gamepad's (else port 1's first gamepad, else whoever is
    // first there).
    view->has_pick = false;
    view->grabbed = false;
    if (opener >= 0 && shown_device(input, static_cast<uint32_t>(opener)) != nullptr)
    {
        uint32_t controller = static_cast<uint32_t>(opener);
        ports_view_pick(view, controller, first_port(router_ports(input, controller)));
    }
    for (size_t c = 0; c < input->controllers.size() && !view->has_pick; c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        if (shown_device(input, controller) != nullptr && input_controller_in_gui(input, controller))
        {
            ports_view_pick(view, controller, first_port(router_ports(input, controller)));
        }
    }
    const std::vector<PortsViewChip>* first = &view->ports[0].chips;
    for (size_t i = 0; i < first->size() && !view->has_pick; i++)
    {
        const InputDevice* device = shown_device(input, (*first)[i].key);
        if (device != nullptr && device->kind == InputDeviceKind::gamepad)
        {
            ports_view_pick(view, (*first)[i].key, 0);
        }
    }
    if (!view->has_pick && !first->empty())
    {
        ports_view_pick(view, (*first)[0].key, 0);
    }
}

// (Every move already happened: `input` is only for the callers' symmetry with open.)
void ports_widget_close(PortsWidget* widget, InputSystem* input)
{
    (void)input;
    widget->open = false;
    widget->view.grabbed = false;
    widget->gui_note_ms = 0;
}

// The pick, after a change to `controller`'s copies: on `column`, or OUT.
static void pick_copy(PortsWidget* widget, uint32_t controller, int32_t column)
{
    ports_view_pick(&widget->view, controller, column);
}

// Each chip's activity LED, lit while its device is used (every frame the board shows).
static void set_activity_in(PortsViewColumn* column, const InputSystem* input, uint64_t now_ms)
{
    for (size_t i = 0; i < column->chips.size(); i++)
    {
        PortsViewChip* chip = &column->chips[i];
        const InputDevice* device = shown_device(input, chip->key);
        chip->active = device != nullptr && input_devices_active(device, now_ms);
    }
}

static void set_activity(PortsView* view, const InputSystem* input, uint64_t now_ms)
{
    for (uint32_t p = 0; p < PORTS_VIEW_MAX_PORTS; p++)
    {
        set_activity_in(&view->ports[p], input, now_ms);
    }
    set_activity_in(&view->out, input, now_ms);
}

// The first controller on a port as the board shows it (-1: nobody): who a
// console started from the cursor plays with.
static int32_t first_on_port(const PortsWidget* widget, int32_t port)
{
    const std::vector<PortsViewChip>* chips = &widget->view.ports[port].chips;
    for (size_t i = 0; i < chips->size(); i++)
    {
        if (!(*chips)[i].gone)
        {
            return static_cast<int32_t>((*chips)[i].key);
        }
    }
    return -1;
}

void ports_widget_follow_buttons(PortsWidget* widget, const InputSystem* input)
{
    size_t count = input->controllers.size() < widget->held.size() ? input->controllers.size() : widget->held.size();
    for (size_t c = 0; c < count; c++)
    {
        widget->held[c] = held_bits(input, static_cast<uint32_t>(c));
    }
}

void ports_widget_board_update(PortsWidget* widget, InputSystem* input, uint64_t now_ms, uint64_t close_ms)
{
    if (!widget->open)
    {
        return;
    }
    PortsView* view = &widget->view;
    set_activity(view, input, now_ms);
    size_t count = input->controllers.size();
    buttons_fit(widget, input);   // (controllers came: the new ones start as held)
    widget->now_ms = now_ms;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        widget->console_held[p] = 0.0f;   // (filled below by whoever holds STOP)
    }
    if (widget->console_touch_port >= 0 && widget->console_touch_port < static_cast<int32_t>(INPUT_PORT_COUNT))
    {
        widget->console_held[widget->console_touch_port] = stop_progress(&widget->console_touch, now_ms);
    }
    int32_t column = 0;
    if (view->has_pick && !ports_view_picked_column(view, &column))
    {
        view->has_pick = false;
    }
    view->grabbed = view->grabbed && view->has_pick && !view->done_focus;   // (a grabbed chip that went away: nothing carried)
    bool leader_back = false;   // a GUI pad holds CANCEL
    for (size_t c = 0; c < count && widget->open; c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        uint8_t bits = held_bits(input, controller);
        uint8_t pressed = static_cast<uint8_t>(bits & ~widget->held[c]);
        widget->held[c] = bits;
        const InputDevice* device = shown_device(input, controller);
        // Who drives the UI leads the board: GUI's pads and the keyboard,
        // as they are now (a pad added to GUI leads from then on).
        bool leads = input_controller_drives_ui(input, controller);
        // START held: the remapper's wizard for this controller (where the
        // board has it; not OUT), on the picked copy's port.
        bool remap_held = device != nullptr && !device->game_only &&
                          input_controller_action_held(input, controller, InputAction::hotkey_remap);
        if (input_hold_update(&widget->remap_holds[c], remap_held, now_ms, INPUT_LONG_PRESS_MS))
        {
            // Who leads the board remaps the chip it has selected (the
            // keyboard's, say); any other controller, itself (Andrés, 2026-12-17).
            uint32_t target = controller;
            if (leads && view->has_pick && !view->done_focus && view->picked < count &&
                shown_device(input, view->picked) != nullptr)
            {
                target = view->picked;
            }
            int32_t port = ports_widget_port_of(widget, input, target);
            if (port != INPUT_NO_PORT)
            {
                widget->wizard_controller = static_cast<int32_t>(target);
                widget->wizard_port = port;
            }
        }
        leader_back = leader_back || (leads && (bits & HELD_BACK) != 0 && device != nullptr &&
                                      device->kind != InputDeviceKind::keyboard);
        // A remote pad moves from its own device's DEVICES (never the interface here).
        if (device == nullptr || device->game_only)
        {
            continue;
        }
        // Y: a tap picks the pick's next copy (who leads), held it's LINK
        // (who leads: on the pick; another pad: on itself).
        bool y_held = input_controller_action_held(input, controller, InputAction::ui_alternate);
        InputTapHoldEvent y = input_tap_hold_update(&widget->link_buttons[c], y_held, now_ms, INPUT_LONG_PRESS_MS);
        if (y == InputTapHoldEvent::tap && leads && !view->done_focus)
        {
            ports_view_cycle_copy(view);
        }
        else if (y == InputTapHoldEvent::hold && !view->done_focus)
        {
            // The keyboard's hold is always SPLIT for itself, whatever is
            // picked: it never LINKs a pad (Andrés, 2026-12-16).
            if (device->kind == InputDeviceKind::keyboard)
            {
                ask_split(widget, device->id, leads);
            }
            else
            {
                int32_t from = INPUT_NO_PORT;
                uint32_t who = controller;
                if (leads && view->has_pick && ports_view_picked_column(view, &from))
                {
                    who = view->picked;
                }
                else
                {
                    from = first_port(router_ports(input, controller));
                }
                int32_t to = link_or_split(widget, input, who, from, leads);
                if (leads)
                {
                    pick_copy(widget, who, to);
                }
            }
        }
        // UP, for who leads: a tap moves the cursor up; held, GUI in / out
        // for the chip under it (Andrés, 2026-12-16). (Not on DONE.)
        bool up_held = leads && (bits & HELD_UP) != 0;
        InputTapHoldEvent up = input_tap_hold_update(&widget->gui_buttons[c], up_held, now_ms, INPUT_LONG_PRESS_MS);
        if (up == InputTapHoldEvent::tap && !view->grabbed)
        {
            ports_view_cursor_updown(view, -1);
        }
        else if (up == InputTapHoldEvent::hold && !view->done_focus)
        {
            toggle_gui(widget, input);
        }
        // The link cable: ACCEPT on a console card's chip. Who leads presses
        // the one its cursor is on (its A grabs chips); another pad its own
        // port's. A dimmed START and the game's own card press nothing.
        int32_t own = leads ? (view->cursor_free && view->console_focus ? view->cursor_port : INPUT_NO_PORT)
                            : ports_widget_port_of(widget, input, controller);
        PortsViewConsole button = own >= 0 && own < static_cast<int32_t>(INPUT_PORT_COUNT)
                                      ? widget->console_button[own]
                                      : PortsViewConsole::none;
        bool pressable = button == PortsViewConsole::start || button == PortsViewConsole::owned;
        bool on_button = pressable && !(leads && view->done_focus);
        bool accept_held = on_button && (bits & HELD_ACCEPT) != 0;
        InputTapHoldEvent accept = input_tap_hold_update(&widget->console_accepts[c], accept_held, now_ms, INPUT_LONG_PRESS_MS);
        if (button == PortsViewConsole::start && on_button && (pressed & HELD_ACCEPT) != 0)
        {
            widget->console_start_port = own;
            widget->console_start_controller = leads ? first_on_port(widget, own) : static_cast<int32_t>(controller);
        }
        else if (button == PortsViewConsole::owned && on_button)
        {
            if (accept == InputTapHoldEvent::hold)
            {
                widget->console_stop_port = own;
            }
            else if (accept == InputTapHoldEvent::tap)
            {
                widget->console_hint_port = own;
            }
            float progress = stop_progress(&widget->console_accepts[c], now_ms);
            widget->console_held[own] = progress > widget->console_held[own] ? progress : widget->console_held[own];
        }
        if (pressed == 0)
        {
            continue;
        }
        // The keyboard can always close it (Escape), like it always drives
        // the UI; carrying a chip, it drops it first.
        if ((pressed & HELD_BACK) != 0 && device->kind == InputDeviceKind::keyboard)
        {
            if (view->grabbed)
            {
                view->grabbed = false;
                continue;
            }
            ports_widget_close(widget, input);
            break;
        }
        int32_t direction = (pressed & HELD_LEFT) != 0 ? -1 : ((pressed & HELD_RIGHT) != 0 ? 1 : 0);
        if (leads)
        {
            // The grid's cursor (Andrés, 2026-12-16): the D-pad moves it (UP:
            // above, a tap); A grabs the chip under it, LEFT / RIGHT carry
            // that one port to port (at once), A or B drops it. CANCEL held
            // closes (below), not while it drops.
            int32_t from = INPUT_NO_PORT;
            bool carrying = view->grabbed && ports_view_picked_column(view, &from);
            if ((pressed & HELD_DOWN) != 0 && !carrying)
            {
                ports_view_cursor_updown(view, 1);
            }
            if (view->done_focus)
            {
                // On DONE (UP / DOWN got there): A closes; LEFT / RIGHT move nothing.
                if ((pressed & HELD_ACCEPT) != 0)
                {
                    ports_widget_close(widget, input);
                    break;
                }
            }
            else if (carrying)
            {
                if (direction != 0)
                {
                    pick_copy(widget, view->picked, move_by(widget, input, view->picked, from, direction));
                }
                if ((pressed & (HELD_ACCEPT | HELD_BACK)) != 0)
                {
                    view->grabbed = false;
                    widget->back_dropped = (pressed & HELD_BACK) != 0;
                }
            }
            else
            {
                if (direction != 0)
                {
                    ports_view_cursor_across(view, direction);
                }
                if ((pressed & HELD_ACCEPT) != 0 && view->has_pick && !view->console_focus && shown_device(input, view->picked) != nullptr)
                {
                    view->grabbed = true;
                }
            }
        }
        else
        {
            if (direction != 0)
            {
                // Another pad moves itself: its first copy.
                move_by(widget, input, controller, first_port(router_ports(input, controller)), direction);
            }
            // A pad not in GUI pressing a menu button: it can't pick; one
            // line says how to get in (its own console card's ACCEPT aside).
            uint8_t menu = static_cast<uint8_t>(HELD_UP | HELD_DOWN | HELD_BACK | (on_button ? 0u : HELD_ACCEPT));
            if ((pressed & menu) != 0)
            {
                widget->gui_note_name = input_controller_label(input, controller);
                widget->gui_note_ms = now_ms == 0 ? 1 : now_ms;
            }
        }
    }
    // Touch's GUI button, for the pick.
    uint32_t picked = 0;
    view->gui_lit = live_pick(widget, input, &picked) && input_controller_drives_ui(input, picked);
    view->gui_usable = ports_widget_gui_can_toggle(widget, input);
    // The B that dropped a chip closes nothing, until it's let go.
    widget->back_dropped = widget->back_dropped && leader_back;
    if (!widget->open || !leader_back || widget->back_dropped)
    {
        widget->back_since_ms = 0;
    }
    else if (widget->back_since_ms == 0)
    {
        widget->back_since_ms = now_ms == 0 ? 1 : now_ms;
    }
    else if (now_ms - widget->back_since_ms >= close_ms)
    {
        widget->back_since_ms = 0;
        ports_widget_close(widget, input);
        widget->held_closed = true;   // held: to the game, as everywhere (Andrés, 2026-12-21)
    }
}

void ports_widget_apply(PortsWidget* widget, const PortsWidgetAction* action, InputSystem* input)
{
    bool known = action->key < input->controllers.size();
    if (action->move && known)
    {
        pick_copy(widget, action->key, move_to(input, action->key, action->from, action->port));
    }
    if (action->link && known)
    {
        pick_copy(widget, action->key, link_or_split(widget, input, action->key, action->from, true));
    }
    if (action->unlink && known)
    {
        pick_copy(widget, action->key, unlink_copy(input, action->key, action->from));
    }
    if (action->gui && known && widget->view.picked == action->key)
    {
        toggle_gui(widget, input);
    }
    if (action->remap && known)
    {
        int32_t port = ports_widget_port_of(widget, input, action->key);   // as START held does
        if (port != INPUT_NO_PORT)
        {
            widget->wizard_controller = static_cast<int32_t>(action->key);
            widget->wizard_port = port;
        }
    }
    // The link cable's console card under a finger / the mouse: START at
    // once; STOP held (a tap only says HOLD TO STOP).
    int32_t console_port = action->port;
    bool valid_port = console_port >= 0 && console_port < static_cast<int32_t>(INPUT_PORT_COUNT);
    if (action->console && valid_port && widget->console_button[console_port] == PortsViewConsole::start)
    {
        widget->console_start_port = console_port;
        widget->console_start_controller = -1;
    }
    bool touch_down = action->console_down && valid_port && widget->console_button[console_port] == PortsViewConsole::owned;
    if (touch_down && widget->console_touch_port != console_port)
    {
        widget->console_touch = InputTapHold{};   // another port's STOP: from the start
        widget->console_touch_port = console_port;
    }
    if (widget->console_touch_port >= 0)
    {
        InputTapHoldEvent touch = input_tap_hold_update(&widget->console_touch, touch_down, widget->now_ms, INPUT_LONG_PRESS_MS);
        if (touch == InputTapHoldEvent::hold)
        {
            widget->console_stop_port = widget->console_touch_port;
        }
        else if (touch == InputTapHoldEvent::tap)
        {
            widget->console_hint_port = widget->console_touch_port;
        }
        if (!touch_down && !widget->console_touch.down)
        {
            widget->console_touch_port = -1;
        }
    }
    if (action->done)
    {
        ports_widget_close(widget, input);
    }
}

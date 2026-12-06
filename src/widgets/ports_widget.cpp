#include "ports_widget.h"

#include "retro_ui.h"

#include "input_devices.h"
#include "piccolo_text.h"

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

// A controller the view shows: its device connected, not a mouse, not ignored.
static const InputDevice* shown_device(const InputSystem* input, uint32_t controller)
{
    if (controller >= input->controllers.size())
    {
        return nullptr;
    }
    const InputDevice* device = input_devices_find_const(&input->devices, input->controllers[controller].device_id);
    if (device == nullptr || !device->connected || device->kind == InputDeviceKind::mouse || input_devices_ignored(device))
    {
        return nullptr;
    }
    return device;
}

static uint64_t mix(uint64_t summary, uint64_t value)
{
    return (summary ^ value) * 1099511628211ull;
}

static uint64_t port_summary(const InputSystem* input, uint32_t port)
{
    uint64_t summary = 1469598103934665603ull;
    const std::vector<uint32_t>* members = &input->ports[port];
    for (size_t m = 0; m < members->size(); m++)
    {
        const InputDevice* device = shown_device(input, (*members)[m]);
        if (device != nullptr)
        {
            summary = mix(mix(summary, (*members)[m]), device->id);
        }
    }
    return summary;
}

static uint64_t out_summary(const InputSystem* input)
{
    uint64_t summary = 1469598103934665603ull;
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        const InputDevice* device = shown_device(input, controller);
        if (device != nullptr && input_controller_port(input, controller) == INPUT_NO_PORT)
        {
            summary = mix(mix(summary, controller), device->id);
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

static void add_chip(PortsViewColumn* column, const std::vector<PortsViewChip>* before, const InputSystem* input,
                     const InputNet* net, uint32_t controller, const InputDevice* device)
{
    PortsViewChip chip;
    chip.key = controller;
    chip.label = input_controller_label(input, controller);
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
static void rebuild(PortsViewColumn* column, const InputSystem* input, const InputNet* net, int32_t port)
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
                add_chip(column, &before, input, net, (*members)[m], device);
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
                add_chip(column, &before, input, net, controller, device);
            }
        }
    }
    for (size_t i = 0; i < before.size(); i++)
    {
        if (before[i].gone && !has_chip(column, before[i].key, false))
        {
            column->chips.push_back(before[i]);
        }
    }
}

// (DEVICES' columns from the staged moves: below, with the board.)
static void rebuild_staged(PortsWidget* widget, const InputSystem* input, const InputNet* net);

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
    // A new game, or another number of ports: taken as they are, no tabs.
    if (!widget->known || port_count != widget->port_count)
    {
        ports_view_reset(view);
        widget->port_count = port_count;
        widget->known = true;
        view->port_count = port_count;
        for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
        {
            rebuild(&view->ports[p], input, net, static_cast<int32_t>(p));
            widget->summary[p] = port_summary(input, p);
        }
        rebuild(&view->out, input, net, INPUT_NO_PORT);
        widget->out_summary = out_summary(input);
        return;
    }
    if (widget->open)
    {
        // DEVICES: the columns as they'll be (the moves wait until it closes),
        // again when a move is staged or the router changes (a join, a pad
        // gone); no tabs meanwhile.
        bool router_changed = false;
        uint64_t board_out = out_summary(input);
        router_changed = board_out != widget->board_out_summary;
        widget->board_out_summary = board_out;
        for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
        {
            uint64_t summary = port_summary(input, p);
            router_changed = router_changed || summary != widget->board_summary[p];
            widget->board_summary[p] = summary;
        }
        if (router_changed || widget->staged_dirty)
        {
            rebuild_staged(widget, input, net);
            widget->staged_dirty = false;
        }
        // (The summaries stay as before DEVICES: when it closes and the moves
        // happen, the change makes the tabs rise and shows them.)
        return;
    }
    bool changed[PORTS_VIEW_MAX_PORTS] = {};
    bool any = false;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        uint64_t summary = port_summary(input, p);
        if (summary != widget->summary[p])
        {
            widget->summary[p] = summary;
            rebuild(&view->ports[p], input, net, static_cast<int32_t>(p));
            changed[p] = p < port_count;   // (ports not shown change unseen)
            any = any || changed[p];
        }
    }
    uint64_t out = out_summary(input);
    if (out != widget->out_summary)
    {
        widget->out_summary = out;
        rebuild(&view->out, input, net, INPUT_NO_PORT);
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
    text.move_here = piccolo_text(strings, Str::ports_move_here);
    return text;
}

void ports_widget_state(PortsWidgetState* state, const Localization* strings, bool menu_shown, bool rows, bool touch,
                        uint64_t now_ms)
{
    state->text = view_text(strings);
    state->menu_shown = menu_shown;
    state->rows = rows;
    state->touch = touch;
    state->now_ms = now_ms;
}

// ---------------------------------------------------------------------------
// Drawing (retroui's ports_view, in piccolo's words)
// ---------------------------------------------------------------------------

void ports_widget_draw_tabs(PortsWidget* widget, const PortsWidgetState* state, RetroUiFont* pixel_font, int32_t scale)
{
    ports_view_draw_tabs(&widget->view, pixel_font, scale, &state->text, state->menu_shown, widget->open, state->front, state->now_ms);
}

// What a mouse did on it goes to the action (the moves are staged in apply).
void ports_widget_draw_board(PortsWidget* widget, const PortsWidgetState* state, RetroUiFont* pixel_font, int32_t scale,
                             PortsWidgetAction* action)
{
    if (!widget->open)
    {
        return;
    }
    PortsViewBoardInput clicks;
    widget->view.rows = state->rows;
    widget->view.touch = state->touch;
    widget->view.bottom_room = retro_ui_guide_height();   // the button guide's line stays uncovered (r2a041)
    ports_view_draw_board(&widget->view, pixel_font, scale, &state->text, state->now_ms, &clicks);
    action->move = clicks.move;
    action->key = clicks.key;
    action->port = clicks.port;
    action->done = clicks.done;
    action->remap = clicks.remap;
}

// ---------------------------------------------------------------------------
// Apply (no GUI): DEVICES' moves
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

// A controller on that port only (-1 = on none).
static void move_to(InputSystem* input, uint32_t controller, int32_t to)
{
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        input_port_remove(input, p, controller);
    }
    if (to >= 0)
    {
        input_port_add(input, static_cast<uint32_t>(to), controller);
    }
}

// The moves wait until DEVICES closes (a controller moved OUT keeps its
// input meanwhile, so it can still get to DONE). Per controller: where it's
// going and whether it moved; sized as controllers come (only then).
static void staged_fit(PortsWidget* widget, const InputSystem* input)
{
    size_t count = input->controllers.size();
    size_t before = widget->staged.size();
    if (before == count)
    {
        return;
    }
    widget->staged.resize(count, INPUT_NO_PORT);
    widget->moved.resize(count, 0);
    widget->leader.resize(count, 0);   // (a newcomer isn't port 1's)
    for (size_t c = before; c < count; c++)
    {
        widget->staged[c] = input_controller_port(input, static_cast<uint32_t>(c));
    }
}

static int32_t staged_port(const PortsWidget* widget, const InputSystem* input, uint32_t controller)
{
    return widget->moved[controller] != 0 ? widget->staged[controller] : input_controller_port(input, controller);
}

static void stage_to(PortsWidget* widget, uint32_t controller, int32_t to)
{
    widget->staged[controller] = to;
    widget->moved[controller] = 1;
    widget->staged_dirty = true;
}

// One port to the left (OUT before port 1) or right.
static void stage_by(PortsWidget* widget, const InputSystem* input, uint32_t controller, int32_t direction)
{
    int32_t from = staged_port(widget, input, controller);   // INPUT_NO_PORT (-1) = OUT
    int32_t to = from + direction;
    to = to < INPUT_NO_PORT ? INPUT_NO_PORT : to;
    to = to >= static_cast<int32_t>(widget->port_count) ? static_cast<int32_t>(widget->port_count) - 1 : to;
    if (to != from)
    {
        stage_to(widget, controller, to);
    }
}

int32_t ports_widget_port_of(const PortsWidget* widget, const InputSystem* input, uint32_t controller)
{
    if (controller >= input->controllers.size())
    {
        return INPUT_NO_PORT;
    }
    if (controller < widget->moved.size())
    {
        return staged_port(widget, input, controller);
    }
    return input_controller_port(input, controller);
}

// The board's columns as they'll be: moved controllers where they're going,
// the rest where the router has them (on several ports, N:N, too).
static void rebuild_staged(PortsWidget* widget, const InputSystem* input, const InputNet* net)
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
            bool here = false;
            if (c < widget->moved.size() && widget->moved[c] != 0)
            {
                here = widget->staged[c] == column;
            }
            else
            {
                here = column < 0 ? input_controller_port(input, controller) == INPUT_NO_PORT
                                  : input_port_has(input, static_cast<uint32_t>(column), controller);
            }
            if (here)
            {
                add_chip(list, &before, input, net, controller, device);
            }
        }
    }
}

void ports_widget_open(PortsWidget* widget, const InputSystem* input)
{
    PortsView* view = &widget->view;
    widget->open = true;
    view->popped_ms = 0;
    ports_view_open_board(view);   // slides up again; placed at once on the first draw
    // What's held now (the hotkey that opened it) does nothing until let go.
    widget->held.assign(input->controllers.size(), 0);
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        widget->held[c] = held_bits(input, static_cast<uint32_t>(c));
    }
    // Nothing moved yet; port 1's controllers now lead the board until it
    // closes (even if they move themselves elsewhere).
    widget->staged.clear();
    widget->moved.clear();
    widget->leader.clear();
    staged_fit(widget, input);
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        widget->leader[c] = input_port_has(input, 0, static_cast<uint32_t>(c)) ? 1 : 0;
    }
    widget->staged_dirty = true;   // (the board's columns are drawn from the staged state at once)
    // A START held as it opens counts once let go.
    widget->remap_holds.assign(input->controllers.size(), InputHold{});
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        widget->remap_holds[c].fired = input_controller_action_held(input, static_cast<uint32_t>(c), InputAction::hotkey_remap);
    }
    widget->wizard_controller = -1;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        widget->board_summary[p] = port_summary(input, p);
    }
    widget->board_out_summary = out_summary(input);
    // Port 1's first gamepad picked (else whoever is first there).
    view->has_pick = false;
    const std::vector<PortsViewChip>* first = &view->ports[0].chips;
    for (size_t i = 0; i < first->size() && !view->has_pick; i++)
    {
        const InputDevice* device = shown_device(input, (*first)[i].key);
        if (device != nullptr && device->kind == InputDeviceKind::gamepad)
        {
            view->picked = (*first)[i].key;
            view->has_pick = true;
        }
    }
    if (!view->has_pick && !first->empty())
    {
        view->picked = (*first)[0].key;
        view->has_pick = true;
    }
}

void ports_widget_close(PortsWidget* widget, InputSystem* input)
{
    if (!widget->open)
    {
        return;
    }
    widget->open = false;
    // Now the moves happen (the tabs then show what changed).
    for (size_t c = 0; c < widget->moved.size() && c < input->controllers.size(); c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        if (widget->moved[c] != 0 && shown_device(input, controller) != nullptr)
        {
            move_to(input, controller, widget->staged[c]);
        }
    }
    widget->staged.clear();
    widget->moved.clear();
    widget->leader.clear();
}

void ports_widget_board_update(PortsWidget* widget, InputSystem* input, uint64_t now_ms, uint64_t close_ms)
{
    if (!widget->open)
    {
        return;
    }
    PortsView* view = &widget->view;
    size_t count = input->controllers.size();
    if (widget->held.size() != count)
    {
        // Controllers came or went: the new ones start as held (only when the count changes).
        size_t before = widget->held.size();
        widget->held.resize(count, 0);
        for (size_t c = before; c < count; c++)
        {
            widget->held[c] = held_bits(input, static_cast<uint32_t>(c));
        }
    }
    int32_t column = 0;
    if (view->has_pick && !ports_view_find(view, view->picked, &column))
    {
        view->has_pick = false;
    }
    staged_fit(widget, input);
    widget->remap_holds.resize(count);
    bool leader_back = false;   // port 1's pad holds CANCEL
    for (size_t c = 0; c < count && widget->open; c++)
    {
        uint32_t controller = static_cast<uint32_t>(c);
        uint8_t bits = held_bits(input, controller);
        uint8_t pressed = static_cast<uint8_t>(bits & ~widget->held[c]);
        widget->held[c] = bits;
        const InputDevice* device = shown_device(input, controller);
        // START held: the remapper's wizard for this controller (where the
        // board has it; not OUT).
        bool remap_held = device != nullptr && !device->game_only &&
                          input_controller_action_held(input, controller, InputAction::hotkey_remap);
        if (input_hold_update(&widget->remap_holds[c], remap_held, now_ms, INPUT_LONG_PRESS_MS) &&
            staged_port(widget, input, controller) != INPUT_NO_PORT)
        {
            widget->wizard_controller = static_cast<int32_t>(controller);
        }
        leader_back = leader_back || (c < widget->leader.size() && widget->leader[c] != 0 && (bits & HELD_BACK) != 0 &&
                                      device != nullptr && device->kind != InputDeviceKind::keyboard);
        // A remote pad moves from its own device's DEVICES (never the interface here).
        if (pressed == 0 || device == nullptr || device->game_only)
        {
            continue;
        }
        // The keyboard can always close it (Escape), like it always drives the UI.
        if ((pressed & HELD_BACK) != 0 && device->kind == InputDeviceKind::keyboard)
        {
            ports_widget_close(widget, input);
            break;
        }
        int32_t direction = (pressed & HELD_LEFT) != 0 ? -1 : ((pressed & HELD_RIGHT) != 0 ? 1 : 0);
        if (widget->leader[c] != 0)
        {
            // Port 1 (as DEVICES opened): picks anyone, moves the pick; CANCEL held closes (below).
            if ((pressed & HELD_UP) != 0)
            {
                ports_view_pick_next(view, -1);
            }
            if ((pressed & HELD_DOWN) != 0)
            {
                ports_view_pick_next(view, 1);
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
            else if (direction != 0)
            {
                if (!view->has_pick)
                {
                    view->picked = controller;
                    view->has_pick = true;
                }
                stage_by(widget, input, view->picked, direction);
            }
        }
        else if (direction != 0)
        {
            stage_by(widget, input, controller, direction);
        }
    }
    if (!widget->open || !leader_back)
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
    }
}

void ports_widget_apply(PortsWidget* widget, const PortsWidgetAction* action, InputSystem* input)
{
    if (action->move && action->key < input->controllers.size())
    {
        staged_fit(widget, input);
        stage_to(widget, action->key, action->port);   // (happens when DEVICES closes)
    }
    if (action->remap && action->key < input->controllers.size() &&
        staged_port(widget, input, action->key) != INPUT_NO_PORT)
    {
        widget->wizard_controller = static_cast<int32_t>(action->key);   // as START held does
    }
    if (action->done)
    {
        ports_widget_close(widget, input);
    }
}

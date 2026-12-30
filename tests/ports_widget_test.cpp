// PORT MANAGER's MULTIPORT rules (ports_widget.h), with no window: LINK puts
// a copy on the next empty port, then on the next port without it; UNLINK
// and OUT take one copy off; a move onto a port that has it skips ahead; a
// tap of Y picks the next copy, held it's LINK; the keyboard's LINK is SPLIT,
// and a keyboard's own hold is SPLIT whatever is picked; copies come first in a port, underlined; two pads of a name are
// "Pad 1" and "Pad 2"; every move happens at once. GUI: a tap of UP picks,
// UP held toggles the pick's GUI (never the last one out), DISABLED takes a
// pad out of GUI, a pad not in GUI can't pick and gets its line. The input
// devices are fed as remap_prompt_test.cpp feeds them.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "button_names.h"
#include "input_devices.h"
#include "ports_widget.h"
#include "test_check.h"

struct Rig
{
    InputSystem* input = nullptr;
    PortsWidget  widget;
    uint32_t     pad_a_device = 0;
    uint32_t     pad_b_device = 0;
    uint32_t     keyboard_device = 0;
    uint32_t     keyboard = 0;   // controllers
    uint32_t     pad_a = 0;
    uint32_t     pad_b = 0;
    uint64_t     now_ms = 1000;
};

static uint32_t add_pad(Rig* rig, const char* guid, uint32_t* device)
{
    *device = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, guid, "Pad");
    InputBindingSet set = {};
    input_default_bindings_for(input_devices_find_const(&rig->input->devices, *device), &set);
    return input_add_controller(rig->input, *device, "Pad", &set);
}

// The keyboard and pad A on port 1, pad B on port 2; 4 ports shown; pad A in GUI.
static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->keyboard_device = input_devices_add(&rig->input->devices, InputDeviceKind::keyboard, "keyboard", "Keyboard");
    InputBindingSet keys = {};
    input_default_bindings_for(input_devices_find_const(&rig->input->devices, rig->keyboard_device), &keys);
    rig->keyboard = input_add_controller(rig->input, rig->keyboard_device, "Keyboard", &keys);
    rig->pad_a = add_pad(rig, "pad-a", &rig->pad_a_device);
    rig->pad_b = add_pad(rig, "pad-b", &rig->pad_b_device);
    input_port_add(rig->input, 0, rig->keyboard);
    input_port_add(rig->input, 0, rig->pad_a);
    input_port_add(rig->input, 1, rig->pad_b);
    input_gui_set(rig->input, rig->pad_a, true);   // (the first gamepad used, as the router does it)
}

static void rig_destroy(Rig* rig)
{
    delete rig->input;
    rig->input = nullptr;
}

// One frame of what the app does: the board's pads, then who is where.
static void step(Rig* rig)
{
    rig->now_ms += 50;
    ports_widget_board_update(&rig->widget, rig->input, rig->now_ms, 1000);
    InputFrame frame;
    ports_widget_update(&rig->widget, rig->input, nullptr, &frame, 4, false, rig->now_ms);
    input_devices_end_frame(&rig->input->devices);
}

// A controller's binding for an interface action, down or up.
static void press_on(Rig* rig, uint32_t controller, uint32_t device, InputAction action, bool down)
{
    InputSource source = {};
    check(button_names_first_source(&rig->input->controllers[controller].bindings, action, &source), "rig: the action is bound");
    input_devices_set_code(&rig->input->devices, device, source.code, down);
}

// Pad A's.
static void press(Rig* rig, InputAction action, bool down)
{
    press_on(rig, rig->pad_a, rig->pad_a_device, action, down);
}

static void tap(Rig* rig, InputAction action)
{
    press(rig, action, true);
    step(rig);
    press(rig, action, false);
    step(rig);
}

static uint32_t ports_of(const Rig* rig, uint32_t controller)
{
    uint32_t ports = 0;
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        ports |= input_port_has(rig->input, p, controller) ? 1u << p : 0u;
    }
    return ports;
}

static int32_t pick_column(const Rig* rig)
{
    int32_t column = -9;
    return ports_view_picked_column(&rig->widget.view, &column) ? column : -9;
}

static void act(Rig* rig, bool link, bool unlink, bool move, uint32_t key, int32_t from, int32_t port)
{
    PortsWidgetAction action;
    action.link = link;
    action.unlink = unlink;
    action.move = move;
    action.key = key;
    action.from = from;
    action.port = port;
    ports_widget_apply(&rig->widget, &action, rig->input);
    step(rig);
}

static void test_names_and_link()
{
    Rig rig;
    rig_create(&rig);
    step(&rig);
    check(input_controller_label(rig.input, rig.pad_a) == "Pad 1" && input_controller_label(rig.input, rig.pad_b) == "Pad 2",
          "names: Pad 1 and Pad 2");
    ports_widget_open(&rig.widget, rig.input, -1);
    step(&rig);
    check(rig.widget.view.picked == rig.pad_a && pick_column(&rig) == 0, "open: port 1's pad picked");

    // LINK: the next empty port (port 2 has pad B): port 3.
    act(&rig, true, false, false, rig.pad_a, 0, -1);
    check(pick_column(&rig) == 2 && rig.widget.view.picked == rig.pad_a, "link: the new copy on port 3 is picked");
    check(ports_of(&rig, rig.pad_a) == ((1u << 0) | (1u << 2)), "link: the copy is there at once");
    const PortsViewColumn* port1 = &rig.widget.view.ports[0];
    check(port1->chips.size() == 2 && port1->chips[0].key == rig.pad_a && port1->chips[0].linked && !port1->chips[1].linked,
          "link: the copy first in port 1, underlined; the keyboard after it");
    check(rig.widget.view.ports[2].chips.size() == 1 && rig.widget.view.ports[2].chips[0].linked, "link: the copy on port 3");
    // Again: port 4; again: none empty, the next without it (port 2, shared); again: on every port, nothing.
    act(&rig, true, false, false, rig.pad_a, 2, -1);
    check(pick_column(&rig) == 3, "link: then port 4");
    act(&rig, true, false, false, rig.pad_a, 3, -1);
    check(pick_column(&rig) == 1 && rig.widget.view.ports[1].chips.size() == 2, "link: none empty: shares port 2");
    act(&rig, true, false, false, rig.pad_a, 1, -1);
    check(pick_column(&rig) == 1, "link: on every port: nothing");

    // UNLINK: that copy only; the pick goes to a copy left.
    act(&rig, false, true, false, rig.pad_a, 1, -1);
    check(pick_column(&rig) == 0 && rig.widget.view.ports[1].chips.size() == 1, "unlink: port 2's copy off");
    // A mouse's move: a copy to a port without it; onto one that has it, nothing.
    act(&rig, false, false, true, rig.pad_a, 3, 1);
    check(pick_column(&rig) == 1 && rig.widget.view.ports[3].chips.empty(), "move: port 4's copy to port 2");
    act(&rig, false, false, true, rig.pad_a, 1, 0);
    check(pick_column(&rig) == 1 && rig.widget.view.ports[1].chips.size() == 2, "move: onto a port that has it: nothing");
    // OUT takes one copy off, not the device.
    act(&rig, false, false, true, rig.pad_a, 1, -1);
    check(pick_column(&rig) == 0 && rig.widget.view.out.chips.empty(), "move OUT: only that copy off");

    // The keyboard's LINK: SPLIT (the app's to do), no copy.
    act(&rig, true, false, false, rig.keyboard, 0, -1);
    check(rig.widget.split && rig.widget.split_device == rig.keyboard_device, "keyboard: LINK is SPLIT");
    check(rig.widget.view.ports[1].chips.size() == 1, "keyboard: no copy");
    rig.widget.split = false;

    // DONE: nothing more happens; it was all there already.
    check(ports_of(&rig, rig.pad_a) == ((1u << 0) | (1u << 2)), "open: pad A on ports 1 and 3 already");
    PortsWidgetAction done;
    done.done = true;
    ports_widget_apply(&rig.widget, &done, rig.input);
    check(!rig.widget.open && ports_of(&rig, rig.pad_a) == ((1u << 0) | (1u << 2)), "close: pad A on ports 1 and 3");
    check(ports_of(&rig, rig.pad_b) == (1u << 1), "close: pad B where it was");
    rig_destroy(&rig);
}

// NETPLAY: this device is player 2, player 1 plays on another one.
static void test_netplay_player()
{
    Rig rig;
    rig_create(&rig);
    step(&rig);
    input_ports_only(rig.input, 1);
    ports_widget_set_player(&rig.widget, 0, "PC-2", true, 20);
    step(&rig);
    const std::vector<PortsViewChip>* first = &rig.widget.view.ports[0].chips;
    check(first->size() == 1 && (*first)[0].label == "PC-2" && (*first)[0].has_ping && (*first)[0].ping_ms == 20,
          "netplay: the other device's player on port 1");
    check(ports_of(&rig, rig.pad_a) == (1u << 1) && ports_of(&rig, rig.pad_b) == 0, "netplay: ours on port 2");
    ports_widget_open(&rig.widget, rig.input, -1);
    step(&rig);
    PortsWidgetAction action;
    action.move = true;
    action.key = rig.pad_a;
    action.from = 1;
    action.port = 0;
    ports_widget_apply(&rig.widget, &action, rig.input);
    check(ports_of(&rig, rig.pad_a) == (1u << 1), "netplay: not onto the other player's port");
    action.key = (*first)[0].key;
    action.from = 0;
    action.port = 1;
    ports_widget_apply(&rig.widget, &action, rig.input);
    step(&rig);
    check(first->size() == 1, "netplay: the other player can't be moved");
    ports_widget_set_player(&rig.widget, 0, "", false, 0);
    input_ports_only(rig.input, INPUT_NO_PORT);
    step(&rig);
    check(ports_of(&rig, rig.pad_a) == 1u && ports_of(&rig, rig.pad_b) == (1u << 1), "netplay: over, everybody back");
    rig_destroy(&rig);
}

// The keyboard holding its Y with pad A picked: SPLIT for the keyboard, never
// LINK for the pad (Andrés, 2026-12-16). The new player (made by the app)
// goes to the next empty port and is picked; no window.
static void test_keyboard_split()
{
    Rig rig;
    rig_create(&rig);
    step(&rig);
    ports_widget_open(&rig.widget, rig.input, -1);
    step(&rig);
    check(rig.widget.view.picked == rig.pad_a, "keyboard split: pad A picked");
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_alternate, true);
    for (int i = 0; i < 22; i++)
    {
        step(&rig);
    }
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_alternate, false);
    step(&rig);
    check(rig.widget.split && rig.widget.split_device == rig.keyboard_device, "keyboard split: SPLIT for the keyboard");
    check(rig.widget.view.ports[2].chips.empty() && rig.widget.view.ports[3].chips.empty(), "keyboard split: pad A not linked");
    // What the app does: one more keyboard player, placed on the board.
    rig.widget.split = false;
    InputBindingSet empty = {};
    uint32_t second = input_add_controller(rig.input, rig.keyboard_device, "Keyboard 2", &empty);
    ports_widget_place_split(&rig.widget, rig.input, second);
    step(&rig);
    check(rig.widget.view.picked == second && pick_column(&rig) == 2, "keyboard split: the new player on port 3, picked");
    check(ports_of(&rig, second) == (1u << 2), "keyboard split: there at once");
    PortsWidgetAction done;
    done.done = true;
    ports_widget_apply(&rig.widget, &done, rig.input);
    check(ports_of(&rig, second) == (1u << 2) && ports_of(&rig, rig.pad_a) == 1u, "keyboard split: closed, on port 3; pad A as it was");
    rig_destroy(&rig);
}

static void test_pad()
{
    Rig rig;
    rig_create(&rig);
    input_port_add(rig.input, 1, rig.pad_a);   // pad A on ports 1 and 2
    step(&rig);
    check(rig.widget.view.ports[0].chips[0].linked, "pad: a device on two ports is underlined outside DEVICES too");
    ports_widget_open(&rig.widget, rig.input, -1);
    step(&rig);
    check(pick_column(&rig) == 0, "pad: port 1's copy picked");
    // A grabs it; RIGHT: port 2 has it, skipped: port 3.
    tap(&rig, InputAction::ui_accept);
    check(rig.widget.view.grabbed, "pad: A grabs the chip under the cursor");
    tap(&rig, InputAction::ui_right);
    check(pick_column(&rig) == 2 && rig.widget.view.ports[2].chips.size() == 1 && rig.widget.view.ports[0].chips.size() == 1,
          "pad: a move skips the port that has it");
    // A tap of Y: the next copy (round): port 2's.
    tap(&rig, InputAction::ui_alternate);
    check(pick_column(&rig) == 1, "pad: a tap of Y picks the next copy");
    // Y held 1 s: LINK from there: the next empty port, port 4.
    press(&rig, InputAction::ui_alternate, true);
    for (int i = 0; i < 22; i++)
    {
        step(&rig);
    }
    press(&rig, InputAction::ui_alternate, false);
    step(&rig);
    check(pick_column(&rig) == 3 && rig.widget.view.ports[3].chips.size() == 1, "pad: Y held is LINK (port 4), no tap after it");
    // LEFT from port 2's copy: port 1 hasn't got it: there, first (a copy).
    ports_view_pick(&rig.widget.view, rig.pad_a, 1);
    tap(&rig, InputAction::ui_left);
    check(pick_column(&rig) == 0 && rig.widget.view.ports[1].chips.size() == 1 && rig.widget.view.ports[0].chips.size() == 2 &&
              rig.widget.view.ports[0].chips[0].key == rig.pad_a,
          "pad: LEFT moves the picked copy to port 1, first there");
    // LEFT again from port 1: OUT, but it has other copies: only that one off.
    tap(&rig, InputAction::ui_left);
    check(rig.widget.view.out.chips.empty() && rig.widget.view.ports[0].chips.size() == 1 && pick_column(&rig) == 2,
          "pad: OUT with other copies takes that copy off; the pick goes to the next");
    rig_destroy(&rig);
}

// Holds an interface action of a controller ~1.1 s (past INPUT_LONG_PRESS_MS), then lets go.
static void hold_on(Rig* rig, uint32_t controller, uint32_t device, InputAction action)
{
    press_on(rig, controller, device, action, true);
    for (int i = 0; i < 22; i++)
    {
        step(rig);
    }
    press_on(rig, controller, device, action, false);
    step(rig);
}

// GUI (Andrés, 2026-12-15/16) and moves at once.
static void test_gui()
{
    Rig rig;
    rig_create(&rig);
    step(&rig);
    // The flags: pad A (in GUI), the keyboard dimmed (always), pad B none.
    const PortsViewColumn* port1 = &rig.widget.view.ports[0];
    bool pad_flag = false;
    bool keyboard_dim = false;
    for (size_t i = 0; i < port1->chips.size(); i++)
    {
        pad_flag = pad_flag || (port1->chips[i].key == rig.pad_a && port1->chips[i].gui && !port1->chips[i].gui_dim);
        keyboard_dim = keyboard_dim || (port1->chips[i].key == rig.keyboard && port1->chips[i].gui && port1->chips[i].gui_dim);
    }
    check(pad_flag && keyboard_dim, "gui: pad A's flag, the keyboard's dimmed");
    check(!rig.widget.view.ports[1].chips[0].gui, "gui: pad B has none");

    ports_widget_open(&rig.widget, rig.input, -1);
    step(&rig);
    check(rig.widget.view.picked == rig.pad_a, "gui: open picks the GUI pad");
    check(!ports_widget_gui_can_toggle(&rig.widget, rig.input), "gui: the only GUI pad picked can't leave");
    // Pad A carries itself to port 2 (A, RIGHT): at once, and it keeps GUI.
    tap(&rig, InputAction::ui_accept);
    tap(&rig, InputAction::ui_right);
    check(ports_of(&rig, rig.pad_a) == (1u << 1) && input_controller_in_gui(rig.input, rig.pad_a), "gui: moved at once, still in GUI");
    check(rig.widget.view.ports[1].chips.size() == 2, "gui: the board shows it there");
    // Pad A back to port 1, at once (it still leads: GUI, not port 1).
    tap(&rig, InputAction::ui_left);
    check(ports_of(&rig, rig.pad_a) == 1u, "gui: back to port 1 at once");
    tap(&rig, InputAction::ui_accept);
    check(!rig.widget.view.grabbed, "gui: A drops it");

    // Pad B (not in GUI) presses UP: nothing picked, its line.
    uint32_t before = rig.widget.view.picked;
    press_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_up, true);
    step(&rig);
    press_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_up, false);
    step(&rig);
    check(rig.widget.view.picked == before && rig.widget.gui_note_ms != 0 && rig.widget.gui_note_name == "Pad 2",
          "gui: a pad not in GUI can't pick; its line");

    // Pad A: a tap of DOWN picks the next chip; UP held on pad B adds it.
    ports_view_pick(&rig.widget.view, rig.pad_b, 1);
    check(ports_widget_gui_can_toggle(&rig.widget, rig.input), "gui: pad B picked can go in");
    hold_on(&rig, rig.pad_a, rig.pad_a_device, InputAction::ui_up);
    check(input_controller_in_gui(rig.input, rig.pad_b) && rig.widget.view.picked == rig.pad_b, "gui: UP held adds the pick, no tap after");
    step(&rig);
    check(rig.widget.view.ports[1].chips[0].gui, "gui: pad B's chip gets the flag");
    // Pad B now leads: its UP held takes pad A out (pick A first).
    ports_view_pick(&rig.widget.view, rig.pad_a, 0);
    hold_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_up);
    check(!input_controller_in_gui(rig.input, rig.pad_a) && input_controller_in_gui(rig.input, rig.pad_b), "gui: UP held takes the pick out");
    // Pad B, the last one, can't leave (picked on itself).
    ports_view_pick(&rig.widget.view, rig.pad_b, 1);
    hold_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_up);
    check(input_controller_in_gui(rig.input, rig.pad_b), "gui: never the last one out");
    // A tap of UP picks (pad B leads).
    ports_view_pick(&rig.widget.view, rig.pad_b, 1);
    press_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_up, true);
    step(&rig);
    check(rig.widget.view.picked == rig.pad_b, "gui: UP picks on its release, not its press");
    press_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_up, false);
    step(&rig);
    check(rig.widget.view.picked == rig.pad_b && pick_column(&rig) == 1, "gui: a tap of UP at a column's top: the cursor stays");

    // Touch's GUI button: pad A back in; DISABLED takes it out again.
    ports_view_pick(&rig.widget.view, rig.pad_a, 0);
    PortsWidgetAction gui;
    gui.gui = true;
    gui.key = rig.pad_a;
    ports_widget_apply(&rig.widget, &gui, rig.input);
    check(input_controller_in_gui(rig.input, rig.pad_a), "gui: the bar's GUI adds the pick");
    act(&rig, false, false, true, rig.pad_a, 0, -1);
    check(ports_of(&rig, rig.pad_a) == 0 && !input_controller_in_gui(rig.input, rig.pad_a), "gui: DISABLED takes it out of GUI");
    // The last one to DISABLED stays in GUI.
    act(&rig, false, false, true, rig.pad_b, 1, -1);
    check(ports_of(&rig, rig.pad_b) == 0 && input_controller_in_gui(rig.input, rig.pad_b), "gui: the last one stays in GUI, disabled");
    rig_destroy(&rig);
}

static bool cursor_free_on(const Rig* rig, int32_t port)
{
    return !rig->widget.view.has_pick && rig->widget.view.cursor_free && rig->widget.view.cursor_port == port;
}

// The grid's cursor (Andrés, 2026-12-16): LEFT / RIGHT between the columns
// (DISABLED and the empty ones too), UP / DOWN in a column and onto its
// console card; A grabs, LEFT / RIGHT carry, A or B drops (B's ring then
// closes nothing). Nothing moves without a grab.
static void test_cursor()
{
    Rig rig;
    rig_create(&rig);
    step(&rig);
    ports_widget_open(&rig.widget, rig.input, static_cast<int32_t>(rig.pad_b));
    step(&rig);
    check(rig.widget.view.picked == rig.pad_b && pick_column(&rig) == 1, "cursor: starts on the opener's own chip");
    ports_widget_close(&rig.widget, rig.input);
    ports_widget_open(&rig.widget, rig.input, static_cast<int32_t>(rig.pad_a));
    step(&rig);
    check(rig.widget.view.picked == rig.pad_a && pick_column(&rig) == 0, "cursor: pad A's chip");
    // Port 1 holds the keyboard, then pad A: DOWN at the bottom stays, UP goes to the keyboard.
    tap(&rig, InputAction::ui_down);
    check(rig.widget.view.picked == rig.pad_a, "cursor: DOWN at a column's bottom stays");
    tap(&rig, InputAction::ui_up);
    check(rig.widget.view.picked == rig.keyboard && pick_column(&rig) == 0, "cursor: UP to the chip above");
    // Across: port 2 (pad B), port 3 and 4 (empty), then the end.
    tap(&rig, InputAction::ui_right);
    check(rig.widget.view.picked == rig.pad_b && pick_column(&rig) == 1, "cursor: RIGHT to port 2's chip");
    tap(&rig, InputAction::ui_right);
    check(cursor_free_on(&rig, 2), "cursor: an empty column holds it");
    tap(&rig, InputAction::ui_right);
    tap(&rig, InputAction::ui_right);
    check(cursor_free_on(&rig, 3), "cursor: it stops at the last column");
    for (int i = 0; i < 4; i++)
    {
        tap(&rig, InputAction::ui_left);
    }
    check(cursor_free_on(&rig, -1), "cursor: LEFT reaches DISABLED");
    tap(&rig, InputAction::ui_left);
    check(cursor_free_on(&rig, -1), "cursor: it stops at DISABLED");
    check(ports_of(&rig, rig.pad_a) == 1u && ports_of(&rig, rig.pad_b) == 2u && ports_of(&rig, rig.keyboard) == 1u,
          "cursor: nothing moved");
    // A on an empty column grabs nothing.
    tap(&rig, InputAction::ui_accept);
    check(!rig.widget.view.grabbed, "cursor: A on an empty column grabs nothing");

    // Grab pad A (port 1, second row), carry it to port 3, drop it.
    tap(&rig, InputAction::ui_right);
    tap(&rig, InputAction::ui_down);
    check(rig.widget.view.picked == rig.pad_a, "grab: the cursor on pad A");
    tap(&rig, InputAction::ui_accept);
    check(rig.widget.view.grabbed, "grab: A grabs it");
    tap(&rig, InputAction::ui_down);
    check(rig.widget.view.picked == rig.pad_a && rig.widget.view.grabbed, "grab: UP / DOWN don't leave it");
    tap(&rig, InputAction::ui_right);
    check(ports_of(&rig, rig.pad_a) == 2u && pick_column(&rig) == 1, "grab: RIGHT carries it to port 2 at once");
    tap(&rig, InputAction::ui_right);
    check(ports_of(&rig, rig.pad_a) == 4u && pick_column(&rig) == 2, "grab: and on to port 3");
    tap(&rig, InputAction::ui_accept);
    check(!rig.widget.view.grabbed && rig.widget.open, "grab: A drops it");
    tap(&rig, InputAction::ui_right);
    check(cursor_free_on(&rig, 3) && ports_of(&rig, rig.pad_a) == 4u, "grab: dropped, RIGHT moves the cursor only");

    // B drops too, and that B closes nothing while it's held.
    tap(&rig, InputAction::ui_left);
    tap(&rig, InputAction::ui_accept);
    tap(&rig, InputAction::ui_left);
    check(ports_of(&rig, rig.pad_a) == 2u && rig.widget.view.grabbed, "grab: carried back to port 2");
    press(&rig, InputAction::ui_back, true);
    for (int i = 0; i < 30; i++)
    {
        step(&rig);
    }
    check(!rig.widget.view.grabbed && rig.widget.open && rig.widget.back_since_ms == 0, "grab: B drops it, its hold closes nothing");
    press(&rig, InputAction::ui_back, false);
    step(&rig);

    // The keyboard: the same cursor with its arrows; its Escape drops before it closes.
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_accept, true);
    step(&rig);
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_accept, false);
    step(&rig);
    check(rig.widget.view.grabbed, "keyboard: its A grabs");
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_back, true);
    step(&rig);
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_back, false);
    step(&rig);
    check(!rig.widget.view.grabbed && rig.widget.open, "keyboard: Escape drops first");
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_right, true);
    step(&rig);
    press_on(&rig, rig.keyboard, rig.keyboard_device, InputAction::ui_right, false);
    step(&rig);
    check(cursor_free_on(&rig, 2), "keyboard: its arrows move the cursor");

    // A pad outside GUI still moves itself with LEFT / RIGHT; the cursor stays.
    press_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_right, true);
    step(&rig);
    press_on(&rig, rig.pad_b, rig.pad_b_device, InputAction::ui_right, false);
    step(&rig);
    check(ports_of(&rig, rig.pad_b) == 4u && rig.widget.view.cursor_free, "outside GUI: pad B moves itself, the cursor stays");

    // A console card (the link cable): UP from a column's first chip reaches
    // it, A presses its START; DOWN comes back. DOWN past the last chip stays.
    ports_widget_set_console(&rig.widget, 2, PortsViewConsole::start, "GBC 3");
    tap(&rig, InputAction::ui_down);
    check(rig.widget.view.picked == rig.pad_b && pick_column(&rig) == 2, "console: DOWN to port 3's chip");
    tap(&rig, InputAction::ui_down);
    check(rig.widget.view.picked == rig.pad_b && !rig.widget.view.console_focus, "console: DOWN past the last chip stays");
    tap(&rig, InputAction::ui_up);
    check(rig.widget.view.console_focus && cursor_free_on(&rig, 2), "console: UP from the first chip, on its card");
    press(&rig, InputAction::ui_accept, true);
    rig.now_ms += 50;
    ports_widget_board_update(&rig.widget, rig.input, rig.now_ms, 1000);
    check(rig.widget.console_start_port == 2 && rig.widget.console_start_controller == static_cast<int32_t>(rig.pad_b) &&
              !rig.widget.view.grabbed,
          "console: A starts it, with the port's pad");
    press(&rig, InputAction::ui_accept, false);
    step(&rig);
    // Dimmed START (the console before it isn't running): A presses nothing.
    rig.widget.console_start_port = -1;
    ports_widget_set_console(&rig.widget, 2, PortsViewConsole::waiting, "GBC 3");
    tap(&rig, InputAction::ui_accept);
    check(rig.widget.console_start_port == -1 && !rig.widget.view.grabbed && rig.widget.view.console_focus,
          "console: a dimmed START presses nothing");
    ports_widget_set_console(&rig.widget, 2, PortsViewConsole::start, "GBC 3");
    tap(&rig, InputAction::ui_down);
    check(rig.widget.view.picked == rig.pad_b && !rig.widget.view.console_focus, "console: DOWN back to the chip");
    // Carrying a grabbed chip, UP does nothing (no card, no GUI toggle on a tap).
    tap(&rig, InputAction::ui_accept);
    check(rig.widget.view.grabbed, "console: A grabs the chip");
    tap(&rig, InputAction::ui_up);
    check(rig.widget.view.grabbed && !rig.widget.view.console_focus && rig.widget.view.picked == rig.pad_b,
          "console: carrying, UP stays on the chip");
    tap(&rig, InputAction::ui_accept);
    rig_destroy(&rig);
}

int main()
{
    test_names_and_link();
    test_keyboard_split();
    test_netplay_player();
    test_pad();
    test_gui();
    test_cursor();
    return test_result("ports widget");
}

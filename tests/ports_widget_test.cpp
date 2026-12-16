// PORT MANAGER's MULTIPORT rules (ports_widget.h), with no window: LINK puts
// a copy on the next empty port, then on the next port without it; UNLINK
// and OUT take one copy off; a move onto a port that has it skips ahead; a
// tap of Y picks the next copy, held it's LINK; the keyboard's LINK is SPLIT,
// and a keyboard's own hold is SPLIT whatever is picked; copies come first in a port, underlined; two pads of a name are
// "Pad 1" and "Pad 2"; the moves happen when DEVICES closes. The input devices
// are fed as remap_prompt_test.cpp feeds them.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "button_names.h"
#include "input_devices.h"
#include "ports_widget.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

struct Rig
{
    InputSystem* input = nullptr;
    PortsWidget  widget;
    uint32_t     pad_a_device = 0;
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

// The keyboard and pad A on port 1, pad B on port 2; 4 ports shown.
static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->keyboard_device = input_devices_add(&rig->input->devices, InputDeviceKind::keyboard, "keyboard", "Keyboard");
    InputBindingSet keys = {};
    input_default_bindings_for(input_devices_find_const(&rig->input->devices, rig->keyboard_device), &keys);
    rig->keyboard = input_add_controller(rig->input, rig->keyboard_device, "Keyboard", &keys);
    rig->pad_a = add_pad(rig, "pad-a", &rig->pad_a_device);
    uint32_t pad_b_device = 0;
    rig->pad_b = add_pad(rig, "pad-b", &pad_b_device);
    input_port_add(rig->input, 0, rig->keyboard);
    input_port_add(rig->input, 0, rig->pad_a);
    input_port_add(rig->input, 1, rig->pad_b);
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
    ports_widget_open(&rig.widget, rig.input);
    step(&rig);
    check(rig.widget.view.picked == rig.pad_a && pick_column(&rig) == 0, "open: port 1's pad picked");

    // LINK: the next empty port (port 2 has pad B): port 3.
    act(&rig, true, false, false, rig.pad_a, 0, -1);
    check(pick_column(&rig) == 2 && rig.widget.view.picked == rig.pad_a, "link: the new copy on port 3 is picked");
    check(ports_of(&rig, rig.pad_a) == 1u, "link: nothing moves until DEVICES closes");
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

    // DONE: the moves happen.
    PortsWidgetAction done;
    done.done = true;
    ports_widget_apply(&rig.widget, &done, rig.input);
    check(ports_of(&rig, rig.pad_a) == ((1u << 0) | (1u << 2)), "close: pad A on ports 1 and 3");
    check(ports_of(&rig, rig.pad_b) == (1u << 1), "close: pad B where it was");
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
    ports_widget_open(&rig.widget, rig.input);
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
    check(ports_of(&rig, second) == 0, "keyboard split: it gets there when DEVICES closes");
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
    ports_widget_open(&rig.widget, rig.input);
    step(&rig);
    check(pick_column(&rig) == 0, "pad: port 1's copy picked");
    // RIGHT: port 2 has it, skipped: port 3.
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

int main()
{
    test_names_and_link();
    test_keyboard_split();
    test_pad();
    if (g_failures == 0)
    {
        std::printf("ports widget: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}

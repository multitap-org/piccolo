// Checks the touch pad as a router device (touch_device.h) with no window and
// no SDL: plugging and unplugging as the SHOW setting decides (the same device
// comes back), the device's flags, AUTO hiding when a real gamepad on a shared
// port plays (and not one on another port) and a finger showing it again, SHOW
// ON never hiding, and the router receiving the RetroPad only while played.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include "input_devices.h"
#include "touch_device.h"
#include "test_check.h"

constexpr uint32_t HID_BUTTON_SOUTH = 0;

struct Rig
{
    InputSystem* input = nullptr;
    TouchDevice  touch;
    RetroPad     pad;
};

static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->pad.buttons = static_cast<uint16_t>((1u << static_cast<uint32_t>(RetroPadButton::a)) |
                                             (1u << static_cast<uint32_t>(RetroPadButton::start)));
    rig->pad.analog[0][0] = 1234;
}

static void rig_destroy(Rig* rig)
{
    delete rig->input;
    rig->input = nullptr;
}

static void update(Rig* rig, bool enabled, bool automatic, bool finger_began, bool playing)
{
    touch_device_update(&rig->touch, rig->input, enabled, automatic, finger_began, playing, &rig->pad);
    // On port 1, as after its START (this test doesn't run input_update).
    int32_t first = rig->touch.plugged ? input_first_controller(rig->input, rig->touch.device) : -1;
    if (first >= 0 && !input_port_has(rig->input, 0, static_cast<uint32_t>(first)))
    {
        input_port_add(rig->input, 0, static_cast<uint32_t>(first));
    }
}

static const InputDevice* touch_input_device(Rig* rig)
{
    return input_devices_find_const(&rig->input->devices, rig->touch.device);
}

// A real gamepad, with its controller on `port`.
static uint32_t add_gamepad(Rig* rig, const char* guid, uint32_t port)
{
    uint32_t id = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, guid, guid);
    input_add_controllers_for_device(rig->input, id);
    input_port_add(rig->input, port, static_cast<uint32_t>(input_first_controller(rig->input, id)));
    return id;
}

static void test_plug()
{
    Rig rig;
    rig_create(&rig);
    update(&rig, false, true, false, true);
    check(!rig.touch.plugged && rig.input->devices.devices.empty(), "plug: SHOW off plugs nothing");
    check(!touch_device_visible(&rig.touch), "plug: not visible unplugged");
    update(&rig, true, true, false, true);
    check(rig.touch.plugged && touch_input_device(&rig) != nullptr, "plug: enabled plugs it in");
    const InputDevice* device = touch_input_device(&rig);
    check(device->retropad && device->screen_pad && !device->aside && device->ignore == InputIgnore::no && device->connected,
          "plug: a RetroPad device of the screen's, never ignored");
    check(device->name == "TOUCH PAD" && device->kind == InputDeviceKind::gamepad, "plug: named TOUCH PAD");
    check(touch_device_screen_pad(device), "plug: an on-screen pad (no remap, no turbo of its own: EDIT LAYOUT)");
    check(!rig.input->controllers.empty() && rig.input->controllers[0].device_id == rig.touch.device,
          "plug: it has a controller");
    check(touch_device_visible(&rig.touch), "plug: visible");
    uint32_t id = rig.touch.device;
    size_t devices = rig.input->devices.devices.size();
    update(&rig, true, true, false, true);
    check(rig.input->devices.devices.size() == devices && rig.touch.device == id, "plug: once");
    update(&rig, false, true, false, true);
    check(!rig.touch.plugged && !touch_input_device(&rig)->connected, "unplug: disconnected from the router");
    check(!touch_device_visible(&rig.touch), "unplug: not visible");
    update(&rig, true, true, false, true);
    check(rig.touch.plugged && rig.touch.device == id && rig.input->devices.devices.size() == devices &&
              touch_input_device(&rig)->connected,
          "plug: plugged again, the same device comes back");
    rig_destroy(&rig);
}

static void test_retropad()
{
    Rig rig;
    rig_create(&rig);
    update(&rig, true, true, false, true);
    const InputDevice* device = touch_input_device(&rig);
    check(device->retropad_buttons == rig.pad.buttons && device->retropad_analog[0][0] == 1234,
          "retropad: the router gets what the fingers held");
    update(&rig, true, true, false, false);
    check(device->retropad_buttons == 0 && device->retropad_analog[0][0] == 0, "retropad: nothing held when not playing");
    update(&rig, true, true, false, true);
    check(device->retropad_buttons == rig.pad.buttons, "retropad: and again");
    rig.pad = RetroPad{};
    update(&rig, true, true, false, true);
    check(device->retropad_buttons == 0, "retropad: follows the fingers");
    rig_destroy(&rig);
}

static void test_auto_hide()
{
    Rig rig;
    rig_create(&rig);
    update(&rig, true, true, false, true);
    uint32_t other_port = add_gamepad(&rig, "pad-other", 1);
    input_devices_set_code(&rig.input->devices, other_port, HID_BUTTON_SOUTH, true);
    update(&rig, true, true, false, true);
    check(!rig.touch.hidden, "auto: a gamepad on another port leaves the pad alone");

    uint32_t shared = add_gamepad(&rig, "pad-shared", 0);
    check(!rig.touch.hidden, "auto: a gamepad joining doesn't hide it");
    update(&rig, true, true, false, true);
    check(!rig.touch.hidden, "auto: not played, not hidden");
    input_devices_set_code(&rig.input->devices, shared, HID_BUTTON_SOUTH, true);
    update(&rig, true, true, false, true);
    check(rig.touch.hidden && !touch_device_visible(&rig.touch), "auto: a gamepad on its port played: hidden");
    check(!touch_device_in_use(&rig.touch), "auto: ... and not what is played with");
    check(touch_input_device(&rig)->retropad_buttons == 0, "auto: hidden, the router gets nothing");
    input_devices_set_code(&rig.input->devices, shared, HID_BUTTON_SOUTH, false);
    update(&rig, true, true, false, true);
    check(rig.touch.hidden, "auto: stays hidden after the gamepad is let go");
    update(&rig, true, true, true, true);
    check(!rig.touch.hidden && touch_device_visible(&rig.touch), "auto: a finger shows it again");
    check(touch_input_device(&rig)->retropad_buttons == rig.pad.buttons, "auto: shown, the router gets the fingers");

    // The gamepad played and a finger began the same frame: the finger wins.
    input_devices_set_code(&rig.input->devices, shared, HID_BUTTON_SOUTH, true);
    update(&rig, true, true, true, true);
    check(!rig.touch.hidden, "auto: a finger on the same frame keeps it");

    // A real pad that is unplugged doesn't count.
    update(&rig, true, true, false, true);
    check(rig.touch.hidden, "auto: hidden again");
    input_devices_disconnect(&rig.input->devices, shared);
    update(&rig, true, true, true, true);
    update(&rig, true, true, false, true);
    check(!rig.touch.hidden, "auto: a disconnected gamepad doesn't hide it");

    // One on no port yet, played: the player picked it up. Hidden, the pad's port is that gamepad's for START.
    uint32_t waiting = add_gamepad(&rig, "pad-waiting", 2);
    input_leave(rig.input, static_cast<uint32_t>(input_first_controller(rig.input, waiting)));
    check(!touch_input_device(&rig)->aside, "auto: shown, it isn't put aside");
    input_devices_set_code(&rig.input->devices, waiting, HID_BUTTON_SOUTH, true);
    update(&rig, true, true, false, true);
    check(rig.touch.hidden && touch_input_device(&rig)->aside, "auto: a gamepad on no port played: hidden and put aside");
    input_devices_set_code(&rig.input->devices, waiting, HID_BUTTON_SOUTH, false);
    update(&rig, true, true, true, true);
    check(!rig.touch.hidden && !touch_input_device(&rig)->aside, "auto: a finger brings it back to its place");

    // A RetroPad device (a phone's) is not a real gamepad.
    uint32_t phone = add_gamepad(&rig, "phone", 0);
    input_devices_find(&rig.input->devices, phone)->retropad = true;
    input_devices_set_code(&rig.input->devices, phone, HID_BUTTON_SOUTH, true);
    update(&rig, true, true, false, true);
    check(!rig.touch.hidden, "auto: another RetroPad device doesn't hide it");
    rig_destroy(&rig);
}

static void test_show_modes()
{
    Rig rig;
    rig_create(&rig);
    update(&rig, true, true, false, true);
    uint32_t shared = add_gamepad(&rig, "pad-shared", 0);
    input_devices_set_code(&rig.input->devices, shared, HID_BUTTON_SOUTH, true);
    update(&rig, true, true, false, true);
    check(rig.touch.hidden, "show: AUTO hid it");
    update(&rig, true, false, false, true);
    check(!rig.touch.hidden && touch_input_device(&rig)->retropad_buttons == rig.pad.buttons,
          "show: ON (not AUTO) shows it again and never hides it");
    update(&rig, true, true, false, true);
    check(rig.touch.hidden, "show: AUTO again");
    touch_device_unhide(&rig.touch);
    check(!rig.touch.hidden && touch_device_visible(&rig.touch), "show: EDIT LAYOUT shows it");
    // Unplugged while hidden: hiding needs it plugged.
    update(&rig, false, true, false, true);
    check(!rig.touch.plugged, "show: SHOW off while a gamepad plays");
    input_devices_set_code(&rig.input->devices, shared, HID_BUTTON_SOUTH, false);
    rig_destroy(&rig);
}

// Shown or hidden by the player: for the game, whatever SHOW says.
static void test_by_hand()
{
    Rig rig;
    rig_create(&rig);
    update(&rig, true, true, true, true);
    touch_device_hide(&rig.touch, false);
    update(&rig, true, true, true, true);
    check(rig.touch.plugged && !touch_device_visible(&rig.touch), "by hand: hidden, a finger doesn't bring it back");
    check(touch_device_in_use(&rig.touch), "by hand: hidden, the squares stay where SHOW has them");
    touch_device_show(&rig.touch);
    check(touch_device_visible(&rig.touch) && rig.touch.by_hand == TouchByHand::none, "by hand: shown where SHOW shows it: SHOW's again");

    uint32_t shared = add_gamepad(&rig, "pad-shared", 0);
    input_devices_set_code(&rig.input->devices, shared, HID_BUTTON_SOUTH, true);
    update(&rig, true, true, false, true);
    check(!touch_device_visible(&rig.touch) && !touch_device_in_use(&rig.touch), "by hand: AUTO still gives way to a gamepad");
    touch_device_show(&rig.touch);
    update(&rig, true, true, false, true);
    check(touch_device_visible(&rig.touch) && touch_device_in_use(&rig.touch), "by hand: shown, the gamepad doesn't hide it");
    touch_device_hide(&rig.touch, false);
    check(!touch_device_visible(&rig.touch) && !touch_device_in_use(&rig.touch), "by hand: hidden from a menu, the squares go too");
    touch_device_forget(&rig.touch);

    // SHOW OFF.
    update(&rig, false, false, false, true);
    check(!rig.touch.plugged, "by hand: SHOW OFF, unplugged");
    touch_device_show(&rig.touch);
    update(&rig, false, false, false, true);
    check(rig.touch.plugged && touch_device_visible(&rig.touch) && touch_input_device(&rig)->retropad_buttons == rig.pad.buttons,
          "by hand: shown with SHOW OFF, and it plays");
    touch_device_hide(&rig.touch, true);
    update(&rig, false, false, false, true);
    check(!rig.touch.plugged && touch_device_in_use(&rig.touch), "by hand: hidden from its square, the squares stay");
    touch_device_show(&rig.touch);
    touch_device_forget(&rig.touch);
    update(&rig, false, false, false, true);
    check(!rig.touch.plugged && !touch_device_in_use(&rig.touch), "by hand: the game over, SHOW OFF again");
    rig_destroy(&rig);
}

static void test_plug_retropad()
{
    Rig rig;
    rig_create(&rig);
    uint32_t id = touch_device_plug_retropad(rig.input, "screen", "SCREEN PAD");
    const InputDevice* device = input_devices_find_const(&rig.input->devices, id);
    check(device != nullptr && device->kind == InputDeviceKind::gamepad && device->retropad && device->screen_pad &&
              device->ignore == InputIgnore::no,
          "plug_retropad: a gamepad handing a RetroPad, the screen's, not ignored");
    check(input_first_controller(rig.input, id) >= 0, "plug_retropad: its controllers are added");
    rig_destroy(&rig);
}

int main()
{
    test_plug();
    test_retropad();
    test_auto_hide();
    test_show_modes();
    test_by_hand();
    test_plug_retropad();
    return test_result("touch device");
}

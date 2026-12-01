// Checks the SET / BIND ALL process of INPUT and CORE CONFIGURATION's remap
// view (bind_capture.h) with no window and no SDL: a SET taking a control,
// Escape, the time-out (and no time-out while a gamepad's control is held),
// BIND ALL's cool-off, order and end, and the countdown. The input devices are
// fed as input_test.cpp feeds them (input_devices_set_code).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "bind_capture.h"
#include "input_devices.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

constexpr uint32_t HID_F1 = 58, HID_F2 = 59, HID_F3 = 60;
constexpr uint32_t UNKNOWN_DEVICE = 9999;

struct Rig
{
    InputSystem* input = nullptr;
    uint32_t     keyboard = 0;
    uint32_t     pad = 0;
};

static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->keyboard = input_devices_add(&rig->input->devices, InputDeviceKind::keyboard, "keyboard", "Keyboard");
    rig->pad = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "pad-guid", "Pad");
}

static void rig_destroy(Rig* rig)
{
    delete rig->input;
    rig->input = nullptr;
}

static void key(Rig* rig, uint32_t code, bool down)
{
    input_devices_set_code(&rig->input->devices, rig->keyboard, code, down);
}

// One frame of what the window does: update, then forget the taps.
static BindCaptured step(Rig* rig, BindCapture* capture, uint64_t now_ms, InputSource* source)
{
    BindCaptured result = bind_capture_update(capture, rig->input, now_ms, source);
    input_devices_end_frame(&rig->input->devices);
    return result;
}

static void test_set()
{
    Rig rig;
    rig_create(&rig);
    BindCapture capture;
    InputSource source = {};
    check(bind_capture_action(&capture) == InputAction::count, "set: no action when idle");
    check(step(&rig, &capture, 0, &source) == BindCaptured::nothing, "set: idle does nothing");

    bind_capture_start(&capture, rig.input, rig.keyboard, InputAction::pad_b, 2, 1000);
    check(capture.active && !capture.all && capture.row == 2 && rig.input->capture.active, "set: started");
    check(bind_capture_action(&capture) == InputAction::pad_b, "set: the action waiting");
    check(step(&rig, &capture, 1100, &source) == BindCaptured::nothing && capture.active, "set: waits for a control");
    key(&rig, HID_F1, true);
    check(step(&rig, &capture, 1200, &source) == BindCaptured::source && source.type == InputSourceType::key &&
              source.code == HID_F1,
          "set: a key is taken at once");
    check(bind_capture_action(&capture) == InputAction::pad_b && capture.row == 2, "set: the action and row it was for");
    bind_capture_next(&capture, rig.input, 1200);
    check(!capture.active && !rig.input->capture.active, "set: ends after one");
    rig_destroy(&rig);
}

static void test_escape()
{
    Rig rig;
    rig_create(&rig);
    BindCapture capture;
    InputSource source = {};
    bind_capture_start(&capture, rig.input, rig.keyboard, InputAction::pad_a, 0, 0);
    key(&rig, BIND_CAPTURE_HID_ESCAPE, true);
    check(step(&rig, &capture, 100, &source) == BindCaptured::ended && !capture.active && !rig.input->capture.active,
          "escape: stops a SET without a source");
    key(&rig, BIND_CAPTURE_HID_ESCAPE, false);

    InputAction list[3] = {InputAction::pad_b, InputAction::pad_y, InputAction::pad_select};
    bind_capture_start_all(&capture, rig.input, rig.keyboard, list, 3, 1000);
    key(&rig, HID_F1, true);
    check(step(&rig, &capture, 1600, &source) == BindCaptured::source, "escape: the first one taken");
    key(&rig, HID_F1, false);
    bind_capture_next(&capture, rig.input, 1600);
    check(capture.active && capture.at == 1, "escape: on to the second");
    key(&rig, BIND_CAPTURE_HID_ESCAPE, true);
    check(step(&rig, &capture, 2200, &source) == BindCaptured::ended && !capture.active && !capture.all,
          "escape: stops the whole BIND ALL");
    rig_destroy(&rig);
}

static void test_time_out()
{
    Rig rig;
    rig_create(&rig);
    uint64_t press = rig.input->settings.press_ms;
    BindCapture capture;
    InputSource source = {};
    bind_capture_start(&capture, rig.input, rig.keyboard, InputAction::pad_b, 0, 1000);
    check(step(&rig, &capture, 1000 + press, &source) == BindCaptured::nothing && capture.active,
          "time-out: not yet at TIME TO PRESS");
    check(step(&rig, &capture, 1000 + press + 1, &source) == BindCaptured::ended && !capture.active &&
              !rig.input->capture.active,
          "time-out: a SET gives up");

    InputAction list[3] = {InputAction::pad_b, InputAction::pad_y, InputAction::pad_select};
    uint64_t now = 20000;
    bind_capture_start_all(&capture, rig.input, rig.keyboard, list, 3, now);
    uint64_t wait = press + BIND_CAPTURE_COOL_OFF_MS;
    check(step(&rig, &capture, now + wait, &source) == BindCaptured::nothing && capture.at == 0,
          "time-out: BIND ALL waits the cool-off too");
    now += wait + 1;
    check(step(&rig, &capture, now, &source) == BindCaptured::nothing && capture.active && capture.at == 1 &&
              capture.started_ms == now && rig.input->capture.active,
          "time-out: BIND ALL skips to the second");
    check(bind_capture_action(&capture) == InputAction::pad_y && capture.row == 0, "time-out: the second action, row 0");
    now += wait + 1;
    check(step(&rig, &capture, now, &source) == BindCaptured::nothing && capture.at == 2, "time-out: and the third");
    now += wait + 1;
    check(step(&rig, &capture, now, &source) == BindCaptured::ended && !capture.active && !capture.all &&
              !rig.input->capture.active,
          "time-out: the last one ends it");

    // The device is gone: nothing to wait for.
    bind_capture_start(&capture, rig.input, UNKNOWN_DEVICE, InputAction::pad_b, 0, 0);
    check(step(&rig, &capture, 1, &source) == BindCaptured::ended && !capture.active, "time-out: no device ends at once");
    rig_destroy(&rig);
}

static void test_held()
{
    Rig rig;
    rig_create(&rig);
    rig.input->settings.hold_ms = 60000;   // a gamepad's control is not taken while this test holds it
    uint64_t press = rig.input->settings.press_ms;
    BindCapture capture;
    InputSource source = {};
    uint32_t east = static_cast<uint32_t>(InputButton::east);
    bind_capture_start(&capture, rig.input, rig.pad, InputAction::pad_a, 0, 1000);
    input_devices_set_code(&rig.input->devices, rig.pad, east, true);
    check(step(&rig, &capture, 1100, &source) == BindCaptured::nothing, "held: not taken yet");
    check(step(&rig, &capture, 1000 + press + 3000, &source) == BindCaptured::nothing && capture.active,
          "held: no time-out while a control is held");
    input_devices_set_code(&rig.input->devices, rig.pad, east, false);
    check(step(&rig, &capture, 1000 + press + 3100, &source) == BindCaptured::ended && !capture.active,
          "held: let go after the time, it ends");
    rig_destroy(&rig);
}

static void test_bind_all()
{
    Rig rig;
    rig_create(&rig);
    BindCapture capture;
    InputSource source = {};
    InputAction list[3] = {InputAction::pad_b, InputAction::pad_y, InputAction::pad_select};
    bind_capture_start_all(&capture, rig.input, rig.keyboard, list, 3, 1000);
    check(capture.all && capture.actions.size() == 3 && capture.at == 0 && capture.row == 0, "bind all: started");

    // A press within the cool-off isn't taken (and let go: it's gone).
    key(&rig, HID_F1, true);
    check(step(&rig, &capture, 1100, &source) == BindCaptured::nothing, "bind all: no control in the cool-off");
    key(&rig, HID_F1, false);
    check(step(&rig, &capture, 1400, &source) == BindCaptured::nothing && capture.at == 0, "bind all: still the first");
    check(step(&rig, &capture, 1499, &source) == BindCaptured::nothing, "bind all: nothing pressed");
    key(&rig, HID_F1, true);
    check(step(&rig, &capture, 1500, &source) == BindCaptured::source && source.code == HID_F1 &&
              bind_capture_action(&capture) == InputAction::pad_b,
          "bind all: taken from the cool-off on, for the first action");
    key(&rig, HID_F1, false);
    bind_capture_next(&capture, rig.input, 1500);
    check(capture.active && capture.at == 1 && bind_capture_action(&capture) == InputAction::pad_y && capture.row == 0 &&
              capture.started_ms == 1500 && rig.input->capture.active,
          "bind all: on to the second");

    // A press that was held when the second began doesn't count until let go
    // and pressed again; one pressed in its cool-off counts after it.
    key(&rig, HID_F2, true);
    check(step(&rig, &capture, 1700, &source) == BindCaptured::nothing, "bind all: second's cool-off");
    check(step(&rig, &capture, 2000, &source) == BindCaptured::source && source.code == HID_F2 &&
              bind_capture_action(&capture) == InputAction::pad_y,
          "bind all: a key still down after the cool-off is taken for the second");
    key(&rig, HID_F2, false);
    bind_capture_next(&capture, rig.input, 2000);
    check(capture.at == 2 && bind_capture_action(&capture) == InputAction::pad_select, "bind all: on to the third");
    key(&rig, HID_F3, true);
    check(step(&rig, &capture, 2600, &source) == BindCaptured::source && source.code == HID_F3, "bind all: the third taken");
    key(&rig, HID_F3, false);
    bind_capture_next(&capture, rig.input, 2600);
    check(!capture.active && !capture.all && !rig.input->capture.active, "bind all: ends after the last");

    // One action only: BIND ALL over a list of one.
    bind_capture_start_all(&capture, rig.input, rig.keyboard, list, 1, 5000);
    key(&rig, HID_F1, true);
    check(step(&rig, &capture, 5600, &source) == BindCaptured::source, "bind all: a list of one, taken");
    bind_capture_next(&capture, rig.input, 5600);
    check(!capture.active, "bind all: a list of one ends");
    rig_destroy(&rig);
}

static void test_end_and_progress()
{
    Rig rig;
    rig_create(&rig);
    uint64_t press = rig.input->settings.press_ms;
    BindCapture capture;
    uint64_t elapsed = 99;
    uint64_t total = 99;
    bind_capture_progress(&capture, rig.input, 5000, &elapsed, &total);
    check(elapsed == 0 && total == 0 && bind_capture_seconds_left(&capture, rig.input, 5000) == 0, "progress: idle is zero");

    bind_capture_start(&capture, rig.input, rig.keyboard, InputAction::pad_b, 0, 1000);
    bind_capture_progress(&capture, rig.input, 3500, &elapsed, &total);
    check(elapsed == 2500 && total == press, "progress: a SET's countdown");
    check(bind_capture_seconds_left(&capture, rig.input, 3500) == (press - 2500 + 999) / 1000, "progress: seconds rounded up");
    check(bind_capture_seconds_left(&capture, rig.input, 1000) == (press + 999) / 1000, "progress: all of it at the start");
    check(bind_capture_seconds_left(&capture, rig.input, 1000 + press + 7) == 0, "progress: none left after the time");

    InputAction list[2] = {InputAction::pad_b, InputAction::pad_y};
    bind_capture_start_all(&capture, rig.input, rig.keyboard, list, 2, 1000);
    bind_capture_progress(&capture, rig.input, 3500, &elapsed, &total);
    check(elapsed == 2500 && total == press + BIND_CAPTURE_COOL_OFF_MS, "progress: BIND ALL adds the cool-off");

    bind_capture_end(&capture, rig.input);
    check(!capture.active && !capture.all && !rig.input->capture.active, "end: flags off, input capture cancelled");
    bind_capture_end(&capture, rig.input);
    check(!capture.active, "end: safe when not active");
    rig_destroy(&rig);
}

int main()
{
    test_set();
    test_escape();
    test_time_out();
    test_held();
    test_bind_all();
    test_end_and_progress();
    if (g_failures == 0)
    {
        std::printf("bind capture: all checks passed\n");
        return 0;
    }
    std::printf("bind capture: %d checks failed\n", g_failures);
    return 1;
}

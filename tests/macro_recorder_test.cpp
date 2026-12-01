// Checks the macro recorder (macro_recorder.h) with no window and no SDL:
// GET READY, the first press starting the recording, the idle stop, the
// maximum length, STOP, cancelling (the router suspended and let go), and the
// recording turned into steps (equal neighbours merged, changes shorter than
// a frame dropped, the wait at the end trimmed, the frames cap).
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "input_devices.h"
#include "macro_recorder.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

constexpr uint16_t PAD_BIT_B = 1u << 0, PAD_BIT_A = 1u << 8;
constexpr double FPS = 100.0;   // 10 ms a frame: the checks count in tens

struct Rig
{
    InputSystem* input = nullptr;
    uint32_t     pad = 0;
};

static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->pad = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "pad-guid", "Pad");
    input_add_controllers_for_device(rig->input, rig->pad);
}

static void rig_destroy(Rig* rig)
{
    delete rig->input;
    rig->input = nullptr;
}

static void press(Rig* rig, InputButton button, bool down)
{
    input_devices_set_code(&rig->input->devices, rig->pad, static_cast<uint32_t>(button), down);
}

// One frame of the window's update on controller 0, port 0.
static bool run(Rig* rig, MacroRecorder* recorder, uint64_t now_ms, std::vector<InputMacroStep>* steps)
{
    bool finished = macro_recorder_update(recorder, rig->input, 0, 0, FPS, now_ms, steps);
    input_devices_end_frame(&rig->input->devices);   // (a tap is seen once)
    return finished;
}

static void test_fps()
{
    check(macro_recorder_fps(0.0) == 60.0 && macro_recorder_fps(1.0) == 60.0, "fps: no usable rate is 60");
    check(macro_recorder_fps(50.0) == 50.0 && macro_recorder_fps(59.94) == 59.94, "fps: the core's own");
}

static void test_steps()
{
    std::vector<InputMacroStep> steps;
    std::vector<uint64_t> times;
    std::vector<uint16_t> buttons;

    macro_recorder_steps(&times, &buttons, 500, FPS, &steps);
    check(steps.empty(), "steps: nothing pressed, nothing");

    // B for 100 ms, nothing for 200 ms, A for 100 ms: frames at 100 per second.
    times = {1000, 1100, 1300};
    buttons = {PAD_BIT_B, 0, PAD_BIT_A};
    macro_recorder_steps(&times, &buttons, 1400, FPS, &steps);
    check(steps.size() == 3 && steps[0].buttons == PAD_BIT_B && steps[0].frames == 10 && steps[1].buttons == 0 &&
              steps[1].frames == 20 && steps[2].buttons == PAD_BIT_A && steps[2].frames == 10,
          "steps: frames at the rate");
    check(times.size() == 3 && buttons.size() == 3, "steps: the recording itself is left as it was");

    // A release shorter than a frame: dropped, and the two Bs around it merge.
    times = {0, 100, 103, 300};
    buttons = {PAD_BIT_B, 0, PAD_BIT_B, 0};
    macro_recorder_steps(&times, &buttons, 400, FPS, &steps);
    check(steps.size() == 1 && steps[0].buttons == PAD_BIT_B && steps[0].frames == 30, "steps: a sub-frame change merges its neighbours");

    // The wait at the end goes.
    times = {0, 100};
    buttons = {PAD_BIT_B, 0};
    macro_recorder_steps(&times, &buttons, 1100, FPS, &steps);
    check(steps.size() == 1 && steps[0].buttons == PAD_BIT_B && steps[0].frames == 10, "steps: the trailing wait is trimmed");

    // The same button twice in a row (two changes of other bits) merges.
    times = {0, 100, 200};
    buttons = {PAD_BIT_B, PAD_BIT_B, 0};
    macro_recorder_steps(&times, &buttons, 300, FPS, &steps);
    check(steps.size() == 1 && steps[0].frames == 20, "steps: equal neighbours merge");

    // A step is at most MACRO_FRAMES_MAX frames.
    times = {0};
    buttons = {PAD_BIT_B};
    macro_recorder_steps(&times, &buttons, 200000, FPS, &steps);
    check(steps.size() == 1 && steps[0].frames == MACRO_FRAMES_MAX, "steps: the frames cap");

    // The rate: 10 ms is half a frame at 50 fps (rounds up to one), a third at 30 (to none).
    times = {0};
    buttons = {PAD_BIT_B};
    macro_recorder_steps(&times, &buttons, 1000, 30.0, &steps);
    check(steps.size() == 1 && steps[0].frames == 30, "steps: at 30 fps");
}

static void test_recording()
{
    Rig rig;
    rig_create(&rig);
    MacroRecorder recorder;
    std::vector<InputMacroStep> steps;
    check(!run(&rig, &recorder, 100, &steps) && recorder.state == MacroRecording::off, "recorder: off does nothing");

    macro_recorder_start(&recorder, rig.input, 1000);
    check(recorder.state == MacroRecording::getting_ready && rig.input->suspended, "recorder: getting ready, router suspended");
    check(macro_recorder_seconds_left(&recorder, 1000) == 3 && macro_recorder_seconds_left(&recorder, 1001) == 3 &&
              macro_recorder_seconds_left(&recorder, 2000) == 2 && macro_recorder_seconds_left(&recorder, 3999) == 1 &&
              macro_recorder_seconds_left(&recorder, 4000) == 0,
          "recorder: the countdown");

    press(&rig, InputButton::south, true);   // pressed while getting ready: not recorded
    check(!run(&rig, &recorder, 3999, &steps) && recorder.state == MacroRecording::getting_ready && recorder.times.empty(),
          "recorder: GET READY ignores presses");
    check(!run(&rig, &recorder, 4000, &steps) && recorder.state == MacroRecording::recording && recorder.ms == 4000,
          "recorder: recording after 3 s");
    press(&rig, InputButton::south, false);

    // The first press starts it; letting go and resting 1 s ends it.
    check(!run(&rig, &recorder, 4500, &steps) && recorder.times.empty(), "recorder: nothing pressed, not started");
    press(&rig, InputButton::south, true);
    check(!run(&rig, &recorder, 5000, &steps) && recorder.times.size() == 1 && recorder.buttons[0] == PAD_BIT_B,
          "recorder: the first press starts it");
    press(&rig, InputButton::south, false);
    check(!run(&rig, &recorder, 5200, &steps) && recorder.times.size() == 2 && recorder.ms == 5200, "recorder: the release");
    check(!run(&rig, &recorder, 6199, &steps) && recorder.state == MacroRecording::recording, "recorder: resting, not yet");
    steps.clear();
    check(run(&rig, &recorder, 6200, &steps) && recorder.state == MacroRecording::off && !rig.input->suspended,
          "recorder: rested 1 s, finished and the router runs again");
    check(steps.size() == 1 && steps[0].buttons == PAD_BIT_B && steps[0].frames == 20, "recorder: its steps end at the release");

    // Held to the maximum length.
    macro_recorder_start(&recorder, rig.input, 20000);
    run(&rig, &recorder, 23000, &steps);
    press(&rig, InputButton::east, true);
    run(&rig, &recorder, 24000, &steps);
    check(!run(&rig, &recorder, 33999, &steps) && recorder.state == MacroRecording::recording, "recorder: not the maximum yet");
    steps.clear();
    check(run(&rig, &recorder, 34000, &steps) && recorder.state == MacroRecording::off, "recorder: the maximum length ends it");
    check(steps.size() == 1 && steps[0].buttons == PAD_BIT_A && steps[0].frames == 1000, "recorder: and records up to it");
    press(&rig, InputButton::east, false);

    // Nothing ever pressed: ends at the maximum with no steps (the caller's are left).
    macro_recorder_start(&recorder, rig.input, 40000);
    run(&rig, &recorder, 43000, &steps);
    steps.assign(2, InputMacroStep{});
    check(!run(&rig, &recorder, 52999, &steps) && recorder.state == MacroRecording::recording, "recorder: idle, not the maximum yet");
    check(!run(&rig, &recorder, 53000, &steps) && recorder.state == MacroRecording::off && !rig.input->suspended &&
              steps.size() == 2,
          "recorder: nothing pressed ends with no result");
    rig_destroy(&rig);
}

static void test_stop_and_cancel()
{
    Rig rig;
    rig_create(&rig);
    MacroRecorder recorder;
    std::vector<InputMacroStep> steps;

    macro_recorder_start(&recorder, rig.input, 1000);
    run(&rig, &recorder, 4000, &steps);
    press(&rig, InputButton::south, true);
    run(&rig, &recorder, 4100, &steps);
    check(macro_recorder_stop(&recorder, rig.input, FPS, 4600, &steps) && recorder.state == MacroRecording::off &&
              !rig.input->suspended && steps.size() == 1 && steps[0].buttons == PAD_BIT_B && steps[0].frames == 50,
          "stop: while recording finishes at that moment");
    press(&rig, InputButton::south, false);

    macro_recorder_start(&recorder, rig.input, 10000);
    steps.clear();
    check(!macro_recorder_stop(&recorder, rig.input, FPS, 11000, &steps) && recorder.state == MacroRecording::off &&
              !rig.input->suspended && steps.empty(),
          "stop: while getting ready cancels");

    macro_recorder_start(&recorder, rig.input, 20000);
    run(&rig, &recorder, 23000, &steps);
    steps.assign(1, InputMacroStep{});
    check(!macro_recorder_stop(&recorder, rig.input, FPS, 24000, &steps) && steps.size() == 1 && recorder.state == MacroRecording::off,
          "stop: nothing pressed gives no result");

    macro_recorder_start(&recorder, rig.input, 30000);
    macro_recorder_cancel(&recorder, rig.input);
    check(recorder.state == MacroRecording::off && !rig.input->suspended, "cancel: off, the router runs again");
    rig.input->suspended = true;   // somebody else's (MAP CONTROLLER)
    macro_recorder_cancel(&recorder, rig.input);
    check(rig.input->suspended, "cancel: while off it leaves the router alone");
    rig_destroy(&rig);
}

int main()
{
    test_fps();
    test_steps();
    test_recording();
    test_stop_and_cancel();
    if (g_failures == 0)
    {
        std::printf("macro recorder: all checks passed\n");
        return 0;
    }
    std::printf("macro recorder: %d checks failed\n", g_failures);
    return 1;
}

// Checks the remapper's wizard (remap_wizard.h) with no window and no SDL:
// INTRO starts on ACCEPT or by itself; a step binds the control held HOLD TO
// BIND, alone; a step with nothing held skips itself after INPUT TIMEOUT (a
// pad alone never gets stuck); the remapped pad's taps are the UI actions
// (CANCEL back, ALTERNATE skip, RESET default) and another controller's
// presses too, its CANCEL held closing; DONE keeps; any other way out puts
// the remap back; it writes the remap of the device the core has on the port
// (SNES Joypad and SNES Mouse apart) in the scope chosen (the game's own when
// it has one). The input devices are fed as bind_capture_test.cpp feeds them.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "button_names.h"
#include "input_devices.h"
#include "remap_edit.h"
#include "remap_wizard.h"

static int g_failures = 0;

static void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", what);
        g_failures++;
    }
}

constexpr uint64_t FRAME_MS = 50;
constexpr uint64_t CLOSE_MS = 1000;
constexpr uint32_t SNES_JOYPAD = 1;     // the core's device ids on the port (RETRO_DEVICE_JOYPAD...)
constexpr uint32_t SNES_MOUSE = 2;

struct Rig
{
    InputSystem* input = nullptr;
    RemapWizard  wizard;
    uint32_t     device = 0;          // the pad being remapped
    uint32_t     controller = 0;
    uint32_t     other_device = 0;    // another pad, on port 2
    uint32_t     other = 0;
    uint64_t     now_ms = 1000;
    uint32_t     accept = 0;          // the pads' UI buttons (their codes)
    uint32_t     back = 0;
    uint32_t     alternate = 0;
    uint32_t     reset = 0;
};

static uint32_t code_of(const InputBindingSet* set, InputAction action, const char* what)
{
    InputSource source = {};
    check(button_names_first_source(set, action, &source) && source.type == InputSourceType::button, what);
    return source.code;
}

// Two gamepads with the default bindings (ports 1 and 2), playing core
// "core", game "game", the SNES Joypad on port 1.
static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->input->core_name = "core";
    rig->input->game_name = "game";
    rig->input->settings.press_ms = 1000;   // INPUT TIMEOUT
    rig->input->settings.hold_ms = 200;     // HOLD TO BIND
    rig->input->port_devices[0] = SNES_JOYPAD;
    rig->device = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "pad-guid", "Pad");
    rig->other_device = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "pad-guid-2", "Pad 2");
    InputBindingSet set = {};
    input_default_bindings_for(input_devices_find_const(&rig->input->devices, rig->device), &set);
    rig->controller = input_add_controller(rig->input, rig->device, "Pad", &set);
    rig->other = input_add_controller(rig->input, rig->other_device, "Pad 2", &set);
    input_port_add(rig->input, 0, rig->controller);
    input_port_add(rig->input, 1, rig->other);
    rig->accept = code_of(&set, InputAction::ui_accept, "rig: ACCEPT is a button");
    rig->back = code_of(&set, InputAction::ui_back, "rig: CANCEL is a button");
    rig->alternate = code_of(&set, InputAction::ui_alternate, "rig: ALTERNATE is a button");
    rig->reset = code_of(&set, InputAction::ui_reset, "rig: RESET is a button");
}

static void rig_destroy(Rig* rig)
{
    remap_wizard_close(&rig->wizard, rig->input);
    delete rig->input;
    rig->input = nullptr;
}

// Frames for `ms`: update, then forget the taps.
static void run(Rig* rig, uint64_t ms)
{
    for (uint64_t t = 0; t < ms; t += FRAME_MS)
    {
        rig->now_ms += FRAME_MS;
        remap_wizard_update(&rig->wizard, rig->input, rig->now_ms, CLOSE_MS);
        input_devices_end_frame(&rig->input->devices);
    }
}

static void set(Rig* rig, uint32_t device, uint32_t code, bool down)
{
    input_devices_set_code(&rig->input->devices, device, code, down);
}

// A tap: down a frame, up a frame (shorter than HOLD TO BIND).
static void tap(Rig* rig, uint32_t device, uint32_t code)
{
    set(rig, device, code, true);
    run(rig, FRAME_MS);
    set(rig, device, code, false);
    run(rig, FRAME_MS);
}

// A control held for the step until taken, then let go.
static void hold_answer(Rig* rig, uint32_t code)
{
    set(rig, rig->device, code, true);
    run(rig, rig->input->settings.hold_ms + 2 * FRAME_MS);
    set(rig, rig->device, code, false);
    run(rig, FRAME_MS);
}

// Past the cool-off: listening.
static void to_listening(Rig* rig)
{
    run(rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
}

static void open(Rig* rig)
{
    std::vector<InputAction> actions = {InputAction::pad_b, InputAction::pad_a, InputAction::pad_x};
    std::vector<std::string> labels = {"B", "A", "X"};
    check(remap_wizard_open(&rig->wizard, rig->input, rig->controller, 0, actions, labels, rig->now_ms), "open: it opens");
}

static const InputCoreProfile* profile(Rig* rig, const char* game, uint32_t device)
{
    return input_core_profile(rig->input, "core", game, device, input_controller_profile_id(rig->input, rig->controller));
}

static const InputBindingOverride* change(const InputCoreProfile* remap, InputAction action)
{
    for (size_t o = 0; remap != nullptr && o < remap->overrides.size(); o++)
    {
        if (remap->overrides[o].action == action)
        {
            return &remap->overrides[o];
        }
    }
    return nullptr;
}

static bool bound_alone(const InputCoreProfile* remap, InputAction action, uint32_t code)
{
    const InputBindingOverride* found = change(remap, action);
    return found != nullptr && found->sources[0].type == InputSourceType::button && found->sources[0].code == code &&
           input_sources_count(found->sources) == 1;
}

static void test_intro()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    check(rig.wizard.stage == RemapWizardStage::intro, "intro: it opens on INTRO");
    check(remap_wizard_seconds_left(&rig.wizard, rig.input, rig.now_ms) == 1, "intro: it counts down");
    tap(&rig, rig.device, rig.accept);
    check(rig.wizard.stage == RemapWizardStage::step && rig.wizard.at == 0, "intro: ACCEPT starts");
    remap_wizard_close(&rig.wizard, rig.input);
    open(&rig);
    run(&rig, rig.input->settings.press_ms + FRAME_MS);
    check(rig.wizard.stage == RemapWizardStage::step && rig.wizard.at == 0, "intro: it starts by itself");
    rig_destroy(&rig);
}

static void test_steps_and_keep()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    tap(&rig, rig.device, rig.accept);
    check(!remap_wizard_listening(&rig.wizard), "steps: not listening in the cool-off");
    to_listening(&rig);
    check(remap_wizard_listening(&rig.wizard), "steps: listening after it");
    // B: the top button held (ALTERNATE's in the UI; held, it's the answer).
    set(&rig, rig.device, rig.alternate, true);
    run(&rig, FRAME_MS * 2);
    check(remap_wizard_bind_progress(&rig.wizard, rig.input, rig.now_ms) > 0.0f, "steps: the hold ring fills");
    run(&rig, rig.input->settings.hold_ms);
    set(&rig, rig.device, rig.alternate, false);
    run(&rig, FRAME_MS);
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.alternate), "steps: B is the button held, alone");
    check(rig.wizard.at == 1 && rig.wizard.answers[0] == RemapWizardAnswer::bound, "steps: on to A (letting go is no tap)");
    // A: nothing held: it skips itself after INPUT TIMEOUT.
    to_listening(&rig);
    check(remap_wizard_seconds_left(&rig.wizard, rig.input, rig.now_ms) == 1, "steps: the skip counts down");
    run(&rig, rig.input->settings.press_ms + 2 * FRAME_MS);
    check(rig.wizard.at == 2 && rig.wizard.answers[1] == RemapWizardAnswer::skipped &&
              change(profile(&rig, "", SNES_JOYPAD), InputAction::pad_a) == nullptr,
          "steps: nothing in time: A skipped itself (as it was), never stuck");
    // X: a tap of RESET (the pad's own) puts its default back: DONE.
    to_listening(&rig);
    tap(&rig, rig.device, rig.reset);
    check(rig.wizard.stage == RemapWizardStage::done && rig.wizard.answers[2] == RemapWizardAnswer::reset,
          "steps: a tap of RESET on the last step: DONE");
    tap(&rig, rig.device, rig.back);
    check(rig.wizard.stage == RemapWizardStage::step && rig.wizard.at == 2, "steps: CANCEL tapped on DONE: the last step");
    to_listening(&rig);
    tap(&rig, rig.device, rig.alternate);
    check(rig.wizard.stage == RemapWizardStage::done, "steps: a tap of ALTERNATE skips: DONE again");
    tap(&rig, rig.device, rig.accept);
    check(!remap_wizard_open_now(&rig.wizard) && rig.wizard.kept, "steps: ACCEPT on DONE keeps it");
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.alternate), "steps: kept");
    rig_destroy(&rig);
}

static void test_back_and_close()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    tap(&rig, rig.device, rig.accept);
    to_listening(&rig);
    hold_answer(&rig, rig.alternate);
    to_listening(&rig);
    tap(&rig, rig.device, rig.back);
    check(rig.wizard.stage == RemapWizardStage::step && rig.wizard.at == 0, "back: a tap of CANCEL: the step before");
    to_listening(&rig);
    tap(&rig, rig.device, rig.back);
    check(rig.wizard.stage == RemapWizardStage::intro, "back: from the first step, INTRO");
    // CANCEL held on INTRO: closes (the ring shows), the remap as it was.
    set(&rig, rig.device, rig.back, true);
    run(&rig, CLOSE_MS / 2);
    check(remap_wizard_open_now(&rig.wizard) && remap_wizard_close_progress(&rig.wizard, rig.now_ms, CLOSE_MS) > 0.3f,
          "close: half held: still open, its ring filling");
    run(&rig, CLOSE_MS);
    set(&rig, rig.device, rig.back, false);
    check(!remap_wizard_open_now(&rig.wizard) && !rig.wizard.kept, "close: CANCEL held closes, nothing kept");
    const InputCoreProfile* remap = profile(&rig, "", SNES_JOYPAD);
    check(remap == nullptr || (!remap->decided && remap->overrides.empty()), "close: the remap as it was");
    rig_destroy(&rig);
}

static void test_other_controller()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    tap(&rig, rig.other_device, rig.accept);
    check(rig.wizard.stage == RemapWizardStage::step, "other: another pad's ACCEPT starts");
    to_listening(&rig);
    set(&rig, rig.other_device, rig.alternate, true);   // a press (not a tap) from another pad
    run(&rig, FRAME_MS);
    check(rig.wizard.at == 1, "other: another pad's ALTERNATE skips at once");
    set(&rig, rig.other_device, rig.alternate, false);
    to_listening(&rig);
    set(&rig, rig.other_device, rig.back, true);
    run(&rig, CLOSE_MS + 2 * FRAME_MS);
    set(&rig, rig.other_device, rig.back, false);
    check(!remap_wizard_open_now(&rig.wizard), "other: another pad's CANCEL held closes during a step");
    // Escape while listening (the app's cancel_grabs): it closes too.
    open(&rig);
    tap(&rig, rig.device, rig.accept);
    to_listening(&rig);
    check(remap_wizard_listening(&rig.wizard), "escape: listening");
    remap_wizard_close(&rig.wizard, rig.input);
    check(!remap_wizard_open_now(&rig.wizard) && !rig.input->capture.active, "escape: closed, the listening stopped");
    rig_destroy(&rig);
}

static void test_device_and_scope()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    tap(&rig, rig.device, rig.accept);
    to_listening(&rig);
    hold_answer(&rig, rig.reset);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::keep, rig.now_ms);
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.reset), "device: kept for the SNES Joypad");
    check(profile(&rig, "", SNES_MOUSE) == nullptr, "device: nothing for the SNES Mouse");
    // CONTROLS reads the same remap (remap_edit_profile) on the same device.
    check(remap_edit_profile(rig.input, rig.controller, 0) == profile(&rig, "", SNES_JOYPAD),
          "device: CONTROLS' remap is the wizard's");
    rig.input->port_devices[0] = SNES_MOUSE;
    check(remap_edit_profile(rig.input, rig.controller, 0)->overrides.empty(), "device: the mouse on the port: another remap");
    rig.input->port_devices[0] = SNES_JOYPAD;
    // The game's own remap (SCOPE: THIS GAME): written there.
    InputCoreProfile game = {};
    game.core = "core";
    game.game = "game";
    game.device = SNES_JOYPAD;
    game.profile_id = input_controller_profile_id(rig.input, rig.controller);
    game.decided = true;
    game.custom = true;
    rig.input->core_profiles.push_back(game);
    open(&rig);
    tap(&rig, rig.device, rig.accept);
    to_listening(&rig);
    hold_answer(&rig, rig.accept);
    check(bound_alone(profile(&rig, "game", SNES_JOYPAD), InputAction::pad_b, rig.accept), "scope: written in the game's remap");
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.reset), "scope: the core's untouched");
    rig_destroy(&rig);
}

int main()
{
    test_intro();
    test_steps_and_keep();
    test_back_and_close();
    test_other_controller();
    test_device_and_scope();
    if (g_failures != 0)
    {
        std::printf("remap wizard: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("remap wizard: all checks passed\n");
    return 0;
}

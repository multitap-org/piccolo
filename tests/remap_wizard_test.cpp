// Checks the remapper's wizard (remap_wizard.h) with no window and no SDL:
// a step listens after the cool-off and binds the control held HOLD TO BIND
// (its ring filling), alone; a step with nothing taken moves on by itself
// after INPUT TIMEOUT, so the remapped pad walks every button and never gets
// stuck; the widget's buttons (mouse, touch) skip, put the default back, go
// back and close; DONE keeps (ACCEPT on the pad); any other way out puts the
// remap back; the remap is the one of the device the core has on the port
// (SNES Joypad and SNES Mouse apart), the one CONTROLS edits, in the scope
// chosen (the game's own when it has one). The input devices are fed as
// bind_capture_test.cpp feeds them.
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
constexpr uint32_t SNES_JOYPAD = 1;   // the core's device ids on the port
constexpr uint32_t SNES_MOUSE = 2;

struct Rig
{
    InputSystem* input = nullptr;
    RemapWizard  wizard;
    uint32_t     device = 0;
    uint32_t     controller = 0;
    uint64_t     now_ms = 1000;
    uint32_t     accept = 0;      // the pad's UI buttons (their codes)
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

// A gamepad on port 1 with the default bindings, playing core "core", game
// "game", the SNES Joypad on the port.
static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->input->core_name = "core";
    rig->input->game_name = "game";
    rig->input->settings.press_ms = 1000;   // INPUT TIMEOUT
    rig->input->settings.hold_ms = 200;     // HOLD TO BIND
    rig->input->port_devices[0] = SNES_JOYPAD;
    rig->device = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "pad-guid", "Pad");
    InputBindingSet set = {};
    input_default_bindings_for(input_devices_find_const(&rig->input->devices, rig->device), &set);
    rig->controller = input_add_controller(rig->input, rig->device, "Pad", &set);
    input_port_add(rig->input, 0, rig->controller);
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

static void set(Rig* rig, uint32_t code, bool down)
{
    input_devices_set_code(&rig->input->devices, rig->device, code, down);
}

static void tap(Rig* rig, uint32_t code)
{
    set(rig, code, true);
    run(rig, FRAME_MS);
    set(rig, code, false);
    run(rig, FRAME_MS);
}

// A control held for the step until taken, then let go.
static void hold_answer(Rig* rig, uint32_t code)
{
    set(rig, code, true);
    run(rig, rig->input->settings.hold_ms + 2 * FRAME_MS);
    set(rig, code, false);
    run(rig, FRAME_MS);
}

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

static void test_steps_and_keep()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    check(rig.wizard.stage == RemapWizardStage::step && !remap_wizard_listening(&rig.wizard),
          "steps: the first step, not listening in the cool-off");
    to_listening(&rig);
    check(remap_wizard_listening(&rig.wizard), "steps: listening after it");
    // B: the top button held (a UI button too: while listening every button is the answer).
    set(&rig, rig.alternate, true);
    run(&rig, 2 * FRAME_MS);
    check(remap_wizard_bind_progress(&rig.wizard, rig.input, rig.now_ms) > 0.0f, "steps: the hold ring fills");
    run(&rig, rig.input->settings.hold_ms);
    set(&rig, rig.alternate, false);
    run(&rig, FRAME_MS);
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.alternate), "steps: B is the button held, alone");
    check(rig.wizard.at == 1 && rig.wizard.answers[0] == RemapWizardAnswer::bound, "steps: on to A");
    check(remap_wizard_dot(&rig.wizard, 0) == RemapWizardDot::done && remap_wizard_dot(&rig.wizard, 1) == RemapWizardDot::current &&
              remap_wizard_dot(&rig.wizard, 2) == RemapWizardDot::to_do,
          "steps: the dots: done, current, to do");
    // A tap of a UI button while listening is no answer and no action.
    to_listening(&rig);
    tap(&rig, rig.back);
    check(rig.wizard.at == 1 && remap_wizard_listening(&rig.wizard), "steps: a tap (shorter than HOLD TO BIND) is nothing");
    // A: nothing taken: it moves on by itself after INPUT TIMEOUT.
    check(remap_wizard_seconds_left(&rig.wizard, rig.input, rig.now_ms) == 1, "steps: it counts down");
    run(&rig, rig.input->settings.press_ms + 2 * FRAME_MS);
    check(rig.wizard.at == 2 && rig.wizard.answers[1] == RemapWizardAnswer::skipped &&
              change(profile(&rig, "", SNES_JOYPAD), InputAction::pad_a) == nullptr,
          "steps: nothing in time: A moves on by itself (as it was), never stuck");
    // X: nothing either: DONE, the pad alone.
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 3 * FRAME_MS);
    check(rig.wizard.stage == RemapWizardStage::done && rig.wizard.answers[2] == RemapWizardAnswer::skipped,
          "steps: the last step moves on too: DONE");
    tap(&rig, rig.back);
    check(rig.wizard.stage == RemapWizardStage::step && rig.wizard.at == 2, "steps: CANCEL tapped on DONE: the last step");
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::reset, rig.now_ms);
    check(rig.wizard.stage == RemapWizardStage::done && rig.wizard.answers[2] == RemapWizardAnswer::reset,
          "steps: DEFAULT (the widget's) on the last step: DONE");
    run(&rig, FRAME_MS);   // (DONE's first frame: what is held then counts once let go)
    tap(&rig, rig.accept);
    check(!remap_wizard_open_now(&rig.wizard) && rig.wizard.kept, "steps: ACCEPT on DONE keeps it");
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.alternate), "steps: kept");
    rig_destroy(&rig);
}

static void test_back_and_close()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    to_listening(&rig);
    hold_answer(&rig, rig.alternate);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::back, rig.now_ms);
    check(rig.wizard.at == 0 && !remap_wizard_listening(&rig.wizard), "back: BACK (the widget's): the step before");
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    check(rig.wizard.stage == RemapWizardStage::done, "back: SKIP three times: DONE");
    // CANCEL held on DONE: closes (its ring), the remap as it was.
    run(&rig, FRAME_MS);
    set(&rig, rig.back, true);
    run(&rig, CLOSE_MS / 2);
    check(remap_wizard_open_now(&rig.wizard) && remap_wizard_close_progress(&rig.wizard, rig.now_ms, CLOSE_MS) > 0.3f,
          "close: half held: still open, its ring filling");
    run(&rig, CLOSE_MS);
    set(&rig, rig.back, false);
    check(!remap_wizard_open_now(&rig.wizard) && !rig.wizard.kept, "close: CANCEL held closes, nothing kept");
    const InputCoreProfile* remap = profile(&rig, "", SNES_JOYPAD);
    check(remap == nullptr || (!remap->decided && remap->overrides.empty()), "close: the remap as it was");
    // Escape while listening (the app's cancel_grabs closes it).
    open(&rig);
    to_listening(&rig);
    remap_wizard_close(&rig.wizard, rig.input);
    check(!remap_wizard_open_now(&rig.wizard) && !rig.input->capture.active, "escape: closed, the listening stopped");
    rig_destroy(&rig);
}

static void test_device_and_scope()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    to_listening(&rig);
    hold_answer(&rig, rig.reset);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::keep, rig.now_ms);
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.reset), "device: kept for the SNES Joypad");
    check(profile(&rig, "", SNES_MOUSE) == nullptr, "device: nothing for the SNES Mouse");
    check(remap_edit_profile(rig.input, rig.controller, 0) == profile(&rig, "", SNES_JOYPAD),
          "device: CONTROLS' remap (remap_edit) is the wizard's");
    rig.input->port_devices[0] = SNES_MOUSE;
    check(remap_edit_profile(rig.input, rig.controller, 0)->overrides.empty(), "device: the mouse on the port: another remap");
    rig.input->port_devices[0] = SNES_JOYPAD;
    InputCoreProfile game = {};
    game.core = "core";
    game.game = "game";
    game.device = SNES_JOYPAD;
    game.profile_id = input_controller_profile_id(rig.input, rig.controller);
    game.decided = true;
    game.custom = true;
    rig.input->core_profiles.push_back(game);
    open(&rig);
    to_listening(&rig);
    hold_answer(&rig, rig.accept);
    check(bound_alone(profile(&rig, "game", SNES_JOYPAD), InputAction::pad_b, rig.accept), "scope: written in the game's remap");
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.reset), "scope: the core's untouched");
    rig_destroy(&rig);
}

// Another controller (here a second pad; the keyboard the same) drives the
// UI actions on a step: the remapped pad's buttons are answers there.
static void test_other_controller()
{
    Rig rig;
    rig_create(&rig);
    uint32_t other_device = input_devices_add(&rig.input->devices, InputDeviceKind::gamepad, "pad-guid-2", "Pad 2");
    InputBindingSet set = {};
    input_default_bindings_for(input_devices_find_const(&rig.input->devices, other_device), &set);
    uint32_t other = input_add_controller(rig.input, other_device, "Pad 2", &set);
    input_port_add(rig.input, 1, other);
    open(&rig);
    to_listening(&rig);
    input_devices_set_code(&rig.input->devices, other_device, rig.alternate, true);
    run(&rig, FRAME_MS);
    input_devices_set_code(&rig.input->devices, other_device, rig.alternate, false);
    run(&rig, FRAME_MS);
    check(rig.wizard.at == 1 && rig.wizard.answers[0] == RemapWizardAnswer::skipped, "other: another pad's ALTERNATE skips");
    to_listening(&rig);
    input_devices_set_code(&rig.input->devices, other_device, rig.reset, true);
    run(&rig, FRAME_MS);
    input_devices_set_code(&rig.input->devices, other_device, rig.reset, false);
    run(&rig, FRAME_MS);
    check(rig.wizard.at == 2 && rig.wizard.answers[1] == RemapWizardAnswer::reset, "other: another pad's RESET: the default");
    input_devices_set_code(&rig.input->devices, other_device, rig.back, true);
    run(&rig, FRAME_MS);
    input_devices_set_code(&rig.input->devices, other_device, rig.back, false);
    run(&rig, FRAME_MS);
    check(rig.wizard.at == 1, "other: another pad's CANCEL tapped: back a step");
    run(&rig, FRAME_MS);   // (the new step's first frame: what is held then counts once let go)
    input_devices_set_code(&rig.input->devices, other_device, rig.back, true);
    run(&rig, CLOSE_MS + 2 * FRAME_MS);
    input_devices_set_code(&rig.input->devices, other_device, rig.back, false);
    check(!remap_wizard_open_now(&rig.wizard), "other: another pad's CANCEL held closes during a step");
    rig_destroy(&rig);
}

int main()
{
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

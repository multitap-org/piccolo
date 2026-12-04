// Checks the remapper's wizard (remap_wizard.h) with no window and no SDL:
// a step listens after the cool-off and binds the control pressed, alone;
// the time-out leaves the step waiting for the controller's own UI actions
// (ACCEPT listens again, ALTERNATE skips, RESET puts the default back, a tap
// of CANCEL goes back a step, CANCEL held closes); DONE keeps the remap;
// any other way out puts it back as it was; it writes the game's own remap
// when there is one (SCOPE: THIS GAME). The input devices are fed as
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

// A gamepad on port 1 with the default bindings, playing core "core", game "game".
static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->input->core_name = "core";
    rig->input->game_name = "game";
    rig->input->settings.press_ms = 1000;   // TIME TO PRESS
    rig->input->settings.hold_ms = 100;     // a pad's control is taken once held this long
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

// A tap of a button: down a frame, up a frame.
static void tap(Rig* rig, uint32_t code)
{
    set(rig, code, true);
    run(rig, FRAME_MS);
    set(rig, code, false);
    run(rig, FRAME_MS);
}

// A control pressed while the step listens: held until taken, then let go.
static void answer(Rig* rig, uint32_t code)
{
    set(rig, code, true);
    run(rig, 200);
    set(rig, code, false);
    run(rig, FRAME_MS);
}

static void open(Rig* rig)
{
    std::vector<InputAction> actions = {InputAction::pad_b, InputAction::pad_a, InputAction::pad_x};
    std::vector<std::string> labels = {"JUMP", "RUN", "BOMB"};
    check(remap_wizard_open(&rig->wizard, rig->input, rig->controller, 0, actions, labels, rig->now_ms), "open: it opens");
}

static const InputCoreProfile* profile(Rig* rig, const char* game)
{
    return input_core_profile(rig->input, "core", game, rig->input->port_devices[0],
                              input_controller_profile_id(rig->input, rig->controller));
}

// The action's change in that remap, or nullptr.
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
    check(rig.wizard.stage == RemapWizardStage::step && rig.wizard.at == 0 && !remap_wizard_listening(&rig.wizard),
          "steps: the first step, not listening yet (the cool-off)");
    check(!remap_wizard_open(&rig.wizard, rig.input, 99, 0, rig.wizard.actions, rig.wizard.labels, rig.now_ms) ||
              rig.wizard.controller == rig.controller,
          "steps: no such controller: nothing opens");
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
    check(remap_wizard_listening(&rig.wizard), "steps: after the cool-off it listens");
    // JUMP: the top button (ALTERNATE's in the UI: while listening every button is the answer).
    answer(&rig, rig.alternate);
    check(bound_alone(profile(&rig, ""), InputAction::pad_b, rig.alternate), "steps: JUMP is the button pressed, alone");
    check(profile(&rig, "")->custom && profile(&rig, "")->decided, "steps: the core's remap, custom and decided");
    check(rig.wizard.at == 1 && rig.wizard.answers[0] == RemapWizardAnswer::bound, "steps: on to RUN");
    InputSource now = remap_wizard_current_source(&rig.wizard, rig.input);
    check(now.type == InputSourceType::button, "steps: RUN shows what it has now");
    // RUN: nothing pressed: the time-out, then the UI actions.
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 2 * FRAME_MS);
    check(rig.wizard.waiting && !remap_wizard_listening(&rig.wizard) && rig.wizard.at == 1,
          "steps: the time-out leaves RUN waiting");
    tap(&rig, rig.accept);
    check(!rig.wizard.waiting && rig.wizard.at == 1, "steps: ACCEPT listens again");
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 2 * FRAME_MS);
    check(rig.wizard.waiting, "steps: ...and times out again");
    tap(&rig, rig.alternate);
    check(rig.wizard.at == 2 && rig.wizard.answers[1] == RemapWizardAnswer::skipped &&
              change(profile(&rig, ""), InputAction::pad_a) == nullptr,
          "steps: ALTERNATE skips RUN (as it was)");
    // BOMB: RESET puts its default back; then DONE.
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 2 * FRAME_MS);
    tap(&rig, rig.reset);
    check(rig.wizard.stage == RemapWizardStage::done && rig.wizard.answers[2] == RemapWizardAnswer::reset,
          "steps: RESET on the last step: DONE");
    // A tap of CANCEL goes back to the last step; skip it again; ACCEPT keeps.
    tap(&rig, rig.back);
    check(rig.wizard.stage == RemapWizardStage::step && rig.wizard.at == 2, "steps: CANCEL on DONE: the last step again");
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 2 * FRAME_MS);
    tap(&rig, rig.alternate);
    check(rig.wizard.stage == RemapWizardStage::done, "steps: DONE again");
    tap(&rig, rig.accept);
    check(!remap_wizard_open_now(&rig.wizard) && rig.wizard.kept, "steps: ACCEPT on DONE keeps it");
    check(bound_alone(profile(&rig, ""), InputAction::pad_b, rig.alternate), "steps: kept: JUMP stays on the top button");
    rig_destroy(&rig);
}

static void test_back_and_close()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
    answer(&rig, rig.alternate);
    check(rig.wizard.at == 1, "back: on RUN");
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 2 * FRAME_MS);
    tap(&rig, rig.back);
    check(rig.wizard.at == 0 && !rig.wizard.waiting, "back: a tap of CANCEL: JUMP again, listening after the cool-off");
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 2 * FRAME_MS);
    tap(&rig, rig.back);
    check(rig.wizard.at == 0 && remap_wizard_open_now(&rig.wizard), "back: on the first step it stays");
    // CANCEL held: closes, the remap as it was (JUMP's change gone).
    set(&rig, rig.back, true);
    run(&rig, CLOSE_MS / 2);
    check(remap_wizard_open_now(&rig.wizard) && remap_wizard_close_progress(&rig.wizard, rig.now_ms, CLOSE_MS) > 0.3f,
          "close: CANCEL half held: still open, the hold shows");
    run(&rig, CLOSE_MS);
    set(&rig, rig.back, false);
    check(!remap_wizard_open_now(&rig.wizard) && !rig.wizard.kept, "close: CANCEL held closes, nothing kept");
    const InputCoreProfile* remap = profile(&rig, "");
    check(remap == nullptr || (!remap->decided && remap->overrides.empty()), "close: the remap as it was");
    rig_destroy(&rig);
}

static void test_escape_and_presses()
{
    Rig rig;
    rig_create(&rig);
    open(&rig);
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
    answer(&rig, rig.alternate);
    // Listening on RUN: the app's Escape (cancel_grabs) closes it.
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
    check(remap_wizard_listening(&rig.wizard), "escape: listening");
    remap_wizard_close(&rig.wizard, rig.input);
    check(!remap_wizard_open_now(&rig.wizard) && !rig.input->capture.active, "escape: closed, the listening stopped");
    check(change(profile(&rig, ""), InputAction::pad_b) == nullptr, "escape: JUMP's change undone");
    // The widget's buttons (mouse, touch) act while it listens too.
    open(&rig);
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    check(rig.wizard.at == 1 && !rig.input->capture.active, "presses: SKIP while listening: on to RUN");
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::listen, rig.now_ms);
    check(rig.wizard.at == 1, "presses: PRESS AGAIN only on a waiting step");
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::keep, rig.now_ms);
    check(remap_wizard_open_now(&rig.wizard), "presses: DONE only on DONE");
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::close, rig.now_ms);
    check(!remap_wizard_open_now(&rig.wizard), "presses: CLOSE");
    rig_destroy(&rig);
}

static void test_reset_and_scope()
{
    Rig rig;
    rig_create(&rig);
    // The game has its own remap (SCOPE: THIS GAME), RUN changed in it.
    InputCoreProfile game = {};
    game.core = "core";
    game.game = "game";
    game.device = rig.input->port_devices[0];
    game.profile_id = input_controller_profile_id(rig.input, rig.controller);
    game.decided = true;
    game.custom = true;
    InputBindingOverride run_change = {};
    run_change.action = InputAction::pad_a;
    InputSource top = {};
    top.type = InputSourceType::button;
    top.code = static_cast<uint16_t>(rig.alternate);
    input_sources_set(run_change.sources, 0, top);
    game.overrides.push_back(run_change);
    rig.input->core_profiles.push_back(game);
    open(&rig);
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
    answer(&rig, rig.reset);
    check(bound_alone(profile(&rig, "game"), InputAction::pad_b, rig.reset), "scope: JUMP written in the game's remap");
    check(profile(&rig, "") == nullptr, "scope: the core's remap untouched");
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 2 * FRAME_MS);
    tap(&rig, rig.reset);
    check(change(profile(&rig, "game"), InputAction::pad_a) == nullptr && rig.wizard.at == 2,
          "reset: RUN's change dropped (its default)");
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::skip, rig.now_ms);
    remap_wizard_press(&rig.wizard, rig.input, RemapWizardPress::keep, rig.now_ms);
    check(rig.wizard.kept && bound_alone(profile(&rig, "game"), InputAction::pad_b, rig.reset) &&
              change(profile(&rig, "game"), InputAction::pad_a) == nullptr,
          "scope: kept in the game's remap");
    rig_destroy(&rig);
}

int main()
{
    test_steps_and_keep();
    test_back_and_close();
    test_escape_and_presses();
    test_reset_and_scope();
    if (g_failures != 0)
    {
        std::printf("remap wizard: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("remap wizard: all checks passed\n");
    return 0;
}

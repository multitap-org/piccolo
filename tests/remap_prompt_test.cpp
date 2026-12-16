// Checks HOLD START TO REMAP's decision (remap_prompt.h) with no window and no
// SDL: the 5 s countdown (only in GAME, not while REMAP is held), the 1 s hold
// that opens the remap, each controller asked once per game, the scan again
// when who plays where changes, the debug card, and what keeping the RetroPad
// does to the core's profile (or the game's). The input devices are fed as
// bind_capture_test.cpp feeds them.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "button_names.h"
#include "input_devices.h"
#include "remap_prompt.h"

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
    RemapPrompt  prompt;
    uint32_t     device = 0;
    uint32_t     controller = 0;
    uint32_t     remap_code = 0;   // REMAP's button on the pad
};

// A gamepad on port 1 with the default bindings, playing core "core", game "game".
static void rig_create(Rig* rig)
{
    rig->input = new InputSystem{};
    rig->input->core_name = "core";
    rig->input->game_name = "game";
    rig->device = input_devices_add(&rig->input->devices, InputDeviceKind::gamepad, "pad-guid", "Pad");
    InputBindingSet set = {};
    input_default_bindings_for(input_devices_find_const(&rig->input->devices, rig->device), &set);
    rig->controller = input_add_controller(rig->input, rig->device, "Pad", &set);
    input_port_add(rig->input, 0, rig->controller);
    InputSource source = {};
    check(button_names_first_source(&set, InputAction::hotkey_remap, &source), "rig: REMAP is bound by default");
    rig->remap_code = source.code;
    remap_prompt_create(&rig->prompt);
    remap_prompt_game_started(&rig->prompt);
}

static void rig_destroy(Rig* rig)
{
    delete rig->input;
    rig->input = nullptr;
}

static void hold(Rig* rig, bool down)
{
    input_devices_set_code(&rig->input->devices, rig->device, rig->remap_code, down);
}

// One frame of what the app does: update, then forget the taps.
static RemapPromptResult step(Rig* rig, uint64_t now_ms, bool in_game)
{
    RemapPromptResult result = remap_prompt_update(&rig->prompt, rig->input, true, in_game, false, now_ms);
    input_devices_end_frame(&rig->input->devices);
    return result;
}

static const InputCoreProfile* core_profile(Rig* rig, const char* game)
{
    return input_core_profile(rig->input, "core", game, rig->input->port_devices[0],
                              input_controller_profile_id(rig->input, rig->controller));
}

static void test_countdown()
{
    Rig rig;
    rig_create(&rig);
    step(&rig, 1000, true);
    check(rig.prompt.cards.size() == 1 && rig.prompt.cards[0].controller == rig.controller && rig.prompt.cards[0].port == 0,
          "countdown: a card for the undecided controller");
    check(rig.prompt.cards[0].label[0] != '\0', "countdown: it has the controller's name");
    // 50 ms frames: 2 s counted.
    for (uint64_t t = 1050; t <= 3000; t += 50)
    {
        step(&rig, t, true);
    }
    check(rig.prompt.cards.size() == 1 && rig.prompt.cards[0].counted_ms == 2000, "countdown: counts game time");
    // Outside GAME it stops.
    for (uint64_t t = 3050; t <= 4000; t += 50)
    {
        step(&rig, t, false);
    }
    check(rig.prompt.cards[0].counted_ms == 2000, "countdown: not counted outside GAME");
    // A long frame (a load) adds at most 100 ms.
    step(&rig, 9000, true);
    check(rig.prompt.cards[0].counted_ms == 2100, "countdown: a long frame counts 100 ms");
    rig_destroy(&rig);
}

static void test_held_stops_countdown()
{
    Rig rig;
    rig_create(&rig);
    step(&rig, 1000, true);
    hold(&rig, true);
    RemapPromptResult result = {};
    for (uint64_t t = 1050; t <= 1900; t += 50)
    {
        result = step(&rig, t, true);
    }
    check(rig.prompt.cards.size() == 1 && rig.prompt.cards[0].counted_ms == 0 && !result.open_remap,
          "held: not counted while held, not yet opened before 1 s");
    hold(&rig, false);
    step(&rig, 1950, true);
    step(&rig, 2000, true);
    check(rig.prompt.cards[0].counted_ms == 100, "held: counts again once let go");
    rig_destroy(&rig);
}

static void test_hold_opens_remap()
{
    Rig rig;
    rig_create(&rig);
    step(&rig, 1000, true);
    hold(&rig, true);
    RemapPromptResult result = {};
    uint64_t t = 1000;
    while (t < 1000 + REMAP_PROMPT_HOLD_MS + 100 && !result.open_remap)
    {
        t += 50;
        result = step(&rig, t, true);
    }
    check(result.open_remap && result.port == 0 && result.controller == rig.controller && !result.save,
          "hold: REMAP held 1 s opens that controller's remap");
    check(t >= 1000 + REMAP_PROMPT_HOLD_MS, "hold: not before the hold time");
    check(rig.prompt.cards.empty(), "hold: the card goes");
    check(core_profile(&rig, "") == nullptr && core_profile(&rig, "game") == nullptr, "hold: nothing remembered");
    hold(&rig, false);
    step(&rig, t + 50, true);
    step(&rig, t + 100, true);
    check(rig.prompt.cards.empty(), "hold: answered, not asked again this game");
    rig.prompt.scan = true;
    step(&rig, t + 150, true);
    check(rig.prompt.cards.empty(), "hold: a rescan doesn't ask again");
    // Outside GAME the hold does nothing.
    remap_prompt_game_started(&rig.prompt);
    step(&rig, t + 200, false);
    hold(&rig, true);
    result = {};
    for (uint64_t u = t + 250; u < t + 2000; u += 50)
    {
        RemapPromptResult r = step(&rig, u, false);
        result.open_remap = result.open_remap || r.open_remap;
    }
    check(!result.open_remap, "hold: outside GAME REMAP is the UI's");
    rig_destroy(&rig);
}

// A finger (or the mouse) held on the card holds it as REMAP's button does;
// lifted early, nothing opens.
static void test_finger_opens_remap()
{
    Rig rig;
    rig_create(&rig);
    step(&rig, 1000, true);
    rig.prompt.finger_card = 0;
    RemapPromptResult result = {};
    for (uint64_t t = 1050; t <= 1500; t += 50)
    {
        result = step(&rig, t, true);
    }
    rig.prompt.finger_card = -1;   // lifted before the ring closed
    result = step(&rig, 1550, true);
    check(!result.open_remap && rig.prompt.cards.size() == 1, "finger: lifted early, nothing opens");
    rig.prompt.finger_card = 0;
    uint64_t t = 1550;
    while (t < 1600 + REMAP_PROMPT_HOLD_MS + 100 && !result.open_remap)
    {
        t += 50;
        result = step(&rig, t, true);
    }
    check(result.open_remap && result.controller == rig.controller && t >= 1600 + REMAP_PROMPT_HOLD_MS,
          "finger: held on the card for the hold time opens the remap");
    rig_destroy(&rig);
}

static void test_keep_retropad()
{
    Rig rig;
    rig_create(&rig);
    step(&rig, 1000, true);
    RemapPromptResult result = {};
    uint64_t t = 1000;
    while (t < 1000 + REMAP_PROMPT_ASK_MS + 500 && !result.save)
    {
        t += 50;
        result = step(&rig, t, true);
    }
    check(result.save && !result.open_remap, "keep: after 5 s the RetroPad is kept and a save is asked");
    check(t >= 1000 + REMAP_PROMPT_ASK_MS, "keep: not before 5 s");
    const InputCoreProfile* profile = core_profile(&rig, "");
    check(profile != nullptr && profile->decided && !profile->custom && profile->overrides.empty(),
          "keep: the core's profile is decided, as it is");
    check(core_profile(&rig, "game") == nullptr, "keep: no profile for the game made");
    check(rig.prompt.cards.empty(), "keep: the card goes");
    step(&rig, t + 50, true);
    rig.prompt.scan = true;
    result = step(&rig, t + 100, true);
    check(rig.prompt.cards.empty() && !result.save, "keep: not asked again");
    rig_destroy(&rig);

    // A game with its own remap keeps the answer there, the core's stays as it was.
    rig_create(&rig);
    input_core_profile_for(rig.input, "core", "game", 1, input_controller_profile_id(rig.input, rig.controller))->custom = true;
    step(&rig, 1000, true);
    check(rig.prompt.cards.size() == 1, "keep: a game's undecided remap is asked");
    result = {};
    for (t = 1050; t < 7000 && !result.save; t += 50)
    {
        result = step(&rig, t, true);
    }
    profile = core_profile(&rig, "game");
    check(result.save && profile != nullptr && profile->decided && profile->custom, "keep: the game's profile is decided");
    check(core_profile(&rig, "") == nullptr, "keep: the core's is not made");
    rig_destroy(&rig);
}

static void test_decided_not_asked()
{
    Rig rig;
    rig_create(&rig);
    input_core_profile_for(rig.input, "core", "", 1, input_controller_profile_id(rig.input, rig.controller))->decided = true;
    step(&rig, 1000, true);
    check(rig.prompt.cards.empty(), "decided: a decided remap is not asked");
    rig_destroy(&rig);

    rig_create(&rig);
    rig.input->controllers[rig.controller].bindings = InputBindingSet{};
    step(&rig, 1000, true);
    check(rig.prompt.cards.empty(), "unbound: nothing to hold when REMAP is unbound");
    rig_destroy(&rig);

    rig_create(&rig);
    remap_prompt_update(&rig.prompt, rig.input, false, true, false, 1000);
    check(rig.prompt.cards.empty(), "no game: no cards");
    remap_prompt_update(&rig.prompt, rig.input, true, true, true, 1050);
    check(rig.prompt.cards.empty(), "headless: no cards");
    remap_prompt_update(&rig.prompt, rig.input, true, true, false, 1100);
    check(rig.prompt.cards.size() == 1, "back: the card is there again");
    rig_destroy(&rig);
}

static void test_rescan()
{
    Rig rig;
    rig_create(&rig);
    step(&rig, 1000, true);
    check(rig.prompt.cards.size() == 1, "rescan: one card");

    // A second controller joins port 2: a card for it with no rescan asked.
    uint32_t second_device = input_devices_add(&rig.input->devices, InputDeviceKind::gamepad, "pad-two", "Pad two");
    InputBindingSet set = {};
    input_default_bindings_for(input_devices_find_const(&rig.input->devices, second_device), &set);
    uint32_t second = input_add_controller(rig.input, second_device, "Pad two", &set);
    step(&rig, 1050, true);
    check(rig.prompt.cards.size() == 1, "rescan: nothing changed on a port yet");
    input_port_add(rig.input, 1, second);
    step(&rig, 1100, true);
    check(rig.prompt.cards.size() == 2, "rescan: someone playing on a new port gets a card");
    check(rig.prompt.cards[0].counted_ms == 100 || rig.prompt.cards[0].counted_ms == 50,
          "rescan: the first card keeps its countdown");

    // The port's device changes: scanned again (the remap is for that device).
    rig.input->port_devices[1] = 5;
    input_core_profile_for(rig.input, "core", "", 5, input_controller_profile_id(rig.input, second))->decided = true;
    step(&rig, 1150, true);
    check(rig.prompt.cards.size() == 1 && rig.prompt.cards[0].port == 0, "rescan: a decided device's card goes");

    // Somebody leaves.
    input_port_remove(rig.input, 0, rig.controller);
    step(&rig, 1200, true);
    check(rig.prompt.cards.empty(), "rescan: whoever leaves loses the card");

    // A remap decided elsewhere shows only on the rescan the app asks for.
    input_port_add(rig.input, 0, rig.controller);
    step(&rig, 1250, true);
    check(rig.prompt.cards.size() == 1, "rescan: back on a port, asked again");
    input_core_profile_for(rig.input, "core", "", 1, input_controller_profile_id(rig.input, rig.controller))->decided = true;
    step(&rig, 1300, true);
    check(rig.prompt.cards.size() == 1, "rescan: a decision elsewhere isn't noticed by itself");
    remap_prompt_rescan(&rig.prompt);
    step(&rig, 1350, true);
    check(rig.prompt.cards.empty(), "rescan: ...until the app asks for a scan");

    // A new game forgets the answers.
    remap_prompt_game_started(&rig.prompt);
    input_core_profile_for(rig.input, "core", "", 1, input_controller_profile_id(rig.input, rig.controller))->decided = false;
    step(&rig, 1400, true);
    check(rig.prompt.cards.size() == 1, "rescan: a game starting clears the cards and asks again");
    rig_destroy(&rig);
}

static void test_debug_card()
{
    Rig rig;
    rig_create(&rig);
    input_core_profile_for(rig.input, "core", "", 1, input_controller_profile_id(rig.input, rig.controller))->decided = true;
    step(&rig, 1000, true);
    check(rig.prompt.cards.empty(), "debug: no card of its own");
    check(remap_prompt_debug_card(&rig.prompt, rig.input, nullptr, 1000) && rig.prompt.cards.size() == 1 && rig.prompt.cards[0].debug,
          "debug: forced for port 1's first controller");
    rig.prompt.scan = true;
    step(&rig, 1050, true);
    check(rig.prompt.cards.size() == 1, "debug: a scan keeps it");
    for (uint64_t t = 1100; t <= 7000; t += 50)
    {
        step(&rig, t, true);
    }
    check(rig.prompt.cards.empty() && core_profile(&rig, "") != nullptr && core_profile(&rig, "")->decided,
          "debug: the countdown ends it");
    InputCoreProfile* profile = input_core_profile_for(rig.input, "core", "", 1, input_controller_profile_id(rig.input, rig.controller));
    profile->decided = false;
    remap_prompt_debug_card(&rig.prompt, rig.input, nullptr, 8000);
    hold(&rig, true);
    RemapPromptResult result = {};
    for (uint64_t t = 8050; t <= 9500 && !result.open_remap; t += 50)
    {
        result = step(&rig, t, true);
    }
    check(result.open_remap && result.controller == rig.controller, "debug: holding REMAP opens it");
    check(rig.prompt.answered.empty(), "debug: nothing remembered as answered");
    rig_destroy(&rig);

    rig_create(&rig);
    rig.input->ports[0].clear();
    check(!remap_prompt_debug_card(&rig.prompt, rig.input, nullptr, 0), "debug: no controller on port 1, no card");
    rig_destroy(&rig);
    // No game (S20): the preview stays, counts down at once, remembers nothing.
    rig_create(&rig);
    check(remap_prompt_debug_card(&rig.prompt, rig.input, nullptr, 1000), "debug, no game: the card is made");
    remap_prompt_update(&rig.prompt, rig.input, false, false, false, 1000);
    remap_prompt_update(&rig.prompt, rig.input, false, false, false, 1050);
    check(rig.prompt.cards.size() == 1, "debug, no game: the card stays");
    for (uint64_t t = 1100; t <= 7000; t += 50)
    {
        remap_prompt_update(&rig.prompt, rig.input, false, false, false, t);
    }
    check(rig.prompt.cards.empty() && core_profile(&rig, "") == nullptr, "debug, no game: the countdown ends it, nothing kept");
    remap_prompt_debug_card(&rig.prompt, rig.input, nullptr, 8000);
    remap_prompt_update(&rig.prompt, rig.input, false, false, true, 8050);
    check(rig.prompt.cards.empty(), "debug, headless: no card");
    rig_destroy(&rig);
}

int main()
{
    test_countdown();
    test_held_stops_countdown();
    test_hold_opens_remap();
    test_finger_opens_remap();
    test_keep_retropad();
    test_decided_not_asked();
    test_rescan();
    test_debug_card();
    if (g_failures == 0)
    {
        std::printf("remap prompt: all checks passed\n");
        return 0;
    }
    std::printf("remap prompt: %d checks failed\n", g_failures);
    return 1;
}

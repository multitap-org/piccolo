// The overlay's actions played (overlay_run.h): a combo held, a macro to its
// end, a turbo's phase, a hotkey once, FAST FORWARD from a menu until it's
// picked again, the mouse area.

#include "overlay_run.h"
#include "test_check.h"


static PadExtra button_of(PadExtraKind kind, const char* id)
{
    PadExtra extra;
    extra.action.kind = kind;
    extra.action.id = id;
    return extra;
}

int main()
{
    InputSystem input;
    input.core_name = "snes9x";
    InputCombo* combo = input_combo_add(&input, "snes9x", "", 0x0101);
    std::string combo_id = combo->id;
    InputMacro* macro = input_macro_add(&input, "snes9x", "");
    macro->steps.push_back({0x0010, 2});
    macro->steps.push_back({0x0020, 1});
    std::string macro_id = macro->id;

    PadExtras extras;
    extras.extras.push_back(button_of(PadExtraKind::combo, combo_id.c_str()));
    extras.extras.push_back(button_of(PadExtraKind::macro, macro_id.c_str()));
    extras.extras.push_back(button_of(PadExtraKind::turbo, "8"));
    extras.extras.push_back(button_of(PadExtraKind::key, "F1"));
    PadExtra menu;
    menu.shape = PadExtraShape::ring;
    menu.entries.push_back(button_of(PadExtraKind::hotkey, input_action_name(InputAction::hotkey_fast_forward)).action);
    menu.entries.push_back(button_of(PadExtraKind::hotkey, input_action_name(InputAction::hotkey_save_state)).action);
    extras.extras.push_back(menu);
    OverlayRun run;
    PadExtrasPlay play;

    play.plays[0].held = true;
    overlay_run_update(&run, &extras, &play, &input);
    check(run.buttons == 0x0101, "a combo's buttons while held");
    play.plays[0].held = false;
    overlay_run_update(&run, &extras, &play, &input);
    check(run.buttons == 0, "let go");

    play.plays[1].held = true;
    uint16_t steps[4] = {};
    for (uint32_t f = 0; f < 4; f++)
    {
        overlay_run_update(&run, &extras, &play, &input);
        steps[f] = run.buttons;
        play.plays[1].held = false;   // one press plays it whole
    }
    check(steps[0] == 0x0010 && steps[1] == 0x0010 && steps[2] == 0x0020 && steps[3] == 0, "a macro to its end");

    play.plays[2].held = true;
    uint32_t pressed = 0;
    for (uint32_t f = 0; f < 4 * INPUT_TURBO_DEFAULT; f++)
    {
        overlay_run_update(&run, &extras, &play, &input);
        pressed += run.buttons == 0x0100 ? 1 : 0;
    }
    check(pressed == 2 * INPUT_TURBO_DEFAULT, "a turbo pressed half of the time");
    play.plays[2].held = false;

    play.plays[3].held = true;
    overlay_run_update(&run, &extras, &play, &input);
    check(run.key_count == 1 && *run.keys[0] == "F1", "a key while held");
    play.plays[3].held = false;

    uint32_t forward = static_cast<uint32_t>(InputAction::hotkey_fast_forward);
    uint32_t save = static_cast<uint32_t>(InputAction::hotkey_save_state);
    play.plays[4].picked = 0;
    overlay_run_update(&run, &extras, &play, &input);
    play.plays[4].picked = -1;
    for (uint32_t f = 0; f < 10; f++)
    {
        overlay_run_update(&run, &extras, &play, &input);
    }
    check(run.hotkey_held[forward] && run.key_count == 0, "FAST FORWARD goes on");
    check(overlay_run_goes_on(&run, 4, 0) && !overlay_run_goes_on(&run, 4, 1), "the menu can say so");
    play.plays[4].picked = 0;
    overlay_run_update(&run, &extras, &play, &input);
    check(!run.hotkey_held[forward] && !overlay_run_goes_on(&run, 4, 0), "until it's picked again");
    play.plays[4].picked = 0;
    overlay_run_update(&run, &extras, &play, &input);
    play.plays[4].picked = -1;
    InputFrame key;
    key.held[forward] = true;
    key.pressed[forward] = true;
    overlay_run_merge(&run, &key);
    check(!key.held[forward] && !key.pressed[forward] && !overlay_run_goes_on(&run, 4, 0), "or until its key is pressed");
    key.held[forward] = true;
    overlay_run_update(&run, &extras, &play, &input);
    overlay_run_merge(&run, &key);
    check(!key.held[forward], "that press does nothing else");
    key = InputFrame{};
    overlay_run_merge(&run, &key);
    key.held[forward] = true;
    key.pressed[forward] = true;
    overlay_run_merge(&run, &key);
    check(key.held[forward] && key.pressed[forward], "the next one is FAST FORWARD again");
    play.plays[4].picked = 1;
    uint32_t saves = 0;
    for (uint32_t f = 0; f < 10; f++)
    {
        overlay_run_update(&run, &extras, &play, &input);
        saves += run.hotkey_pressed[save] ? 1 : 0;
        play.plays[4].picked = -1;
    }
    check(saves == 1 && !run.hotkey_held[save], "SAVE STATE once");

    run.forward_on = true;
    check(overlay_run_goes_on(&run, 4, 0) && !overlay_run_goes_on(&run, 4, 1), "FAST FORWARD left on by a double tap: the menu says so");
    play.plays[4].picked = 0;
    uint32_t presses = 0;
    for (uint32_t f = 0; f < 10; f++)
    {
        overlay_run_update(&run, &extras, &play, &input);
        presses += run.hotkey_pressed[forward] ? 1 : 0;
        play.plays[4].picked = -1;
    }
    check(presses == 1 && !run.hotkey_held[forward], "picking it then is one press");
    run.forward_on = false;
    check(!overlay_run_goes_on(&run, 4, 0), "and it is off");

    InputFrame frame;
    play.mouse_dx = 1.5f;
    overlay_run_update(&run, &extras, &play, &input);
    overlay_run_merge(&run, &frame);
    int32_t moved = frame.mouse_dx[0];
    frame = InputFrame{};
    overlay_run_update(&run, &extras, &play, &input);
    overlay_run_merge(&run, &frame);
    check(moved == 1 && frame.mouse_dx[0] == 2, "the mouse area's parts of a pixel add up");
    return test_result("overlay run");
}

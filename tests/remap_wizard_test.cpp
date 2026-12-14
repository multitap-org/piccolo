// Checks the remapper widget's flow with no window and no SDL: the menu
// (remapper.h: REMAP ALL, EDIT MAPPING, the creators, BACK, RESTART, RESET
// ALL, SCOPE, CORE DEVICE following the core), REMAP ALL (remap_wizard.h:
// INTRO, a step binding the control held HOLD TO BIND with its ring, a step
// moving on by itself UNCHANGED after INPUT TIMEOUT so the remapped pad runs
// every step, another controller's UI actions, the end back to the menu),
// and the remap edits behind them (remap_edit.h: the device's remap, the
// SCOPE, RESET ALL, TURBO's dedicated input and its frequency). The input
// devices are fed as bind_capture_test.cpp feeds them.
//
// Exit code 0 = all checks passed. Each failure is printed.

#include <cstdio>

#include "button_names.h"
#include "input_devices.h"
#include "remap_edit.h"
#include "remapper.h"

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
    Remapper     remapper;
    uint32_t     device = 0;          // the pad being remapped (port 1)
    uint32_t     controller = 0;
    uint32_t     other_device = 0;    // another pad (port 2)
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

// Two gamepads with the default bindings, playing core "core", game "game",
// the SNES Joypad on port 1; the remapper open on port 1's pad with three steps.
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
    uint32_t other = input_add_controller(rig->input, rig->other_device, "Pad 2", &set);
    input_port_add(rig->input, 0, rig->controller);
    input_port_add(rig->input, 1, other);
    rig->accept = code_of(&set, InputAction::ui_accept, "rig: ACCEPT is a button");
    rig->back = code_of(&set, InputAction::ui_back, "rig: CANCEL is a button");
    rig->alternate = code_of(&set, InputAction::ui_alternate, "rig: ALTERNATE is a button");
    rig->reset = code_of(&set, InputAction::ui_reset, "rig: RESET is a button");
    check(remapper_open(&rig->remapper, rig->input, rig->controller, 0, SNES_JOYPAD), "rig: the remapper opens");
    std::vector<InputAction> actions = {InputAction::pad_b, InputAction::pad_a, InputAction::pad_x};
    std::vector<std::string> labels = {"B", "A", "X"};
    remapper_set_controls(&rig->remapper, actions, labels);
}

static void rig_destroy(Rig* rig)
{
    remapper_close(&rig->remapper, rig->input);
    delete rig->input;
    rig->input = nullptr;
}

// Frames for `ms`: update, then forget the taps.
static void run(Rig* rig, uint64_t ms)
{
    for (uint64_t t = 0; t < ms; t += FRAME_MS)
    {
        rig->now_ms += FRAME_MS;
        remapper_update(&rig->remapper, rig->input, rig->now_ms, CLOSE_MS);
        input_devices_end_frame(&rig->input->devices);
    }
}

static void set(Rig* rig, uint32_t device, uint32_t code, bool down)
{
    input_devices_set_code(&rig->input->devices, device, code, down);
}

static void tap(Rig* rig, uint32_t device, uint32_t code)
{
    set(rig, device, code, true);
    run(rig, FRAME_MS);
    set(rig, device, code, false);
    run(rig, FRAME_MS);
}

static void to_listening(Rig* rig)
{
    run(rig, BIND_CAPTURE_COOL_OFF_MS + FRAME_MS);
}

static const RemapWizard* wizard(const Rig* rig)
{
    return &rig->remapper.wizard;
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

static void test_menu_flow()
{
    Rig rig;
    rig_create(&rig);
    check(rig.remapper.page == RemapperPage::menu, "menu: it opens on the menu");
    remapper_choose(&rig.remapper, rig.input, RemapperItem::edit_mapping, rig.now_ms);
    check(rig.remapper.page == RemapperPage::edit, "menu: EDIT MAPPING");
    remapper_back(&rig.remapper, rig.input);
    check(rig.remapper.page == RemapperPage::menu, "menu: BACK from EDIT MAPPING: the menu");
    remapper_choose(&rig.remapper, rig.input, RemapperItem::combo_creator, rig.now_ms);
    check(rig.remapper.page == RemapperPage::combo, "menu: COMBO CREATOR");
    remapper_back(&rig.remapper, rig.input);
    // A creator opens on the core's saved ones when there are some (r2a064): only this core's count.
    check(!remapper_core_has(rig.input, false) && !remapper_core_has(rig.input, true), "creators: nothing saved: the editor");
    InputCombo other;
    other.core = "another";
    other.id = "c1";
    rig.input->combos.push_back(other);
    check(!remapper_core_has(rig.input, false), "creators: another core's combo doesn't count");
    InputCombo mine = other;
    mine.core = rig.input->core_name;
    rig.input->combos.push_back(mine);
    check(remapper_core_has(rig.input, false) && !remapper_core_has(rig.input, true), "creators: this core's combo: COMBO CREATOR's list");
    rig.input->combos.clear();
    remapper_choose(&rig.remapper, rig.input, RemapperItem::macro_creator, rig.now_ms);
    check(rig.remapper.page == RemapperPage::macro, "menu: MACRO CREATOR");
    remapper_back(&rig.remapper, rig.input);
    remapper_choose(&rig.remapper, rig.input, RemapperItem::remap_all, rig.now_ms);
    check(rig.remapper.page == RemapperPage::wizard && wizard(&rig)->stage == RemapWizardStage::intro,
          "menu: REMAP ALL starts at INTRO");
    run(&rig, FRAME_MS);   // (INTRO's first frame: what is held then counts once let go)
    tap(&rig, rig.device, rig.back);
    check(rig.remapper.page == RemapperPage::menu, "intro: CANCEL tapped: the menu again");
    remapper_restart(&rig.remapper, rig.input, rig.now_ms);
    check(rig.remapper.page == RemapperPage::wizard && wizard(&rig)->stage == RemapWizardStage::step && wizard(&rig)->at == 0,
          "menu: RESTART: REMAP ALL from its first step, no INTRO");
    remapper_back(&rig.remapper, rig.input);
    check(rig.remapper.page == RemapperPage::menu, "menu: BACK from REMAP ALL: the menu");
    remapper_back(&rig.remapper, rig.input);
    check(!remapper_open_now(&rig.remapper), "menu: BACK on the menu closes (PORT MANAGER again)");
    rig_destroy(&rig);
}

static void test_wizard()
{
    Rig rig;
    rig_create(&rig);
    remapper_choose(&rig.remapper, rig.input, RemapperItem::remap_all, rig.now_ms);
    check(remap_wizard_seconds_left(wizard(&rig), rig.input, rig.now_ms) == 1, "intro: it counts down");
    run(&rig, rig.input->settings.press_ms + FRAME_MS);
    check(wizard(&rig)->stage == RemapWizardStage::step, "intro: it starts by itself");
    float cooling = remap_wizard_skip_progress(wizard(&rig), rig.input, rig.now_ms);
    to_listening(&rig);
    check(remap_wizard_listening(wizard(&rig)) &&
              remap_wizard_skip_progress(wizard(&rig), rig.input, rig.now_ms) >= cooling,
          "step: the skip ring goes on when it starts listening (one time base)");
    float skip_before = remap_wizard_skip_progress(wizard(&rig), rig.input, rig.now_ms);
    check(skip_before >= 0.0f && skip_before < 1.0f &&
              remap_wizard_skip_progress(wizard(&rig), rig.input, rig.now_ms + 200) > skip_before,
          "step: the skip ring fills while it waits");
    set(&rig, rig.device, rig.alternate, true);
    run(&rig, 2 * FRAME_MS);
    check(remap_wizard_bind_progress(wizard(&rig), rig.input, rig.now_ms) > 0.0f, "step: the hold ring fills");
    run(&rig, rig.input->settings.hold_ms);
    set(&rig, rig.device, rig.alternate, false);
    run(&rig, FRAME_MS);
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.alternate), "step: B is the button held, alone");
    check(wizard(&rig)->at == 1 && remap_wizard_dot(wizard(&rig), 0) == RemapWizardDot::done &&
              remap_wizard_dot(wizard(&rig), 1) == RemapWizardDot::current && remap_wizard_dot(wizard(&rig), 2) == RemapWizardDot::to_do,
          "step: on to A; the dots");
    to_listening(&rig);
    tap(&rig, rig.device, rig.back);
    check(wizard(&rig)->at == 1, "step: the remapped pad's tap is nothing (its buttons are answers)");
    run(&rig, rig.input->settings.press_ms + 2 * FRAME_MS);
    check(wizard(&rig)->at == 2 && wizard(&rig)->answers[1] == RemapWizardAnswer::skipped &&
              change(profile(&rig, "", SNES_JOYPAD), InputAction::pad_a) == nullptr,
          "step: nothing in time: UNCHANGED, on (never stuck)");
    run(&rig, BIND_CAPTURE_COOL_OFF_MS + rig.input->settings.press_ms + 3 * FRAME_MS);
    check(rig.remapper.page == RemapperPage::menu && wizard(&rig)->finished, "end: the last step moves on: the menu, no summary");
    check(rig.remapper.dirty && profile(&rig, "", SNES_JOYPAD)->decided, "end: input.cfg to save, the remap decided");
    rig_destroy(&rig);
}

static void test_other_controller()
{
    Rig rig;
    rig_create(&rig);
    remapper_choose(&rig.remapper, rig.input, RemapperItem::remap_all, rig.now_ms);
    run(&rig, FRAME_MS);
    tap(&rig, rig.other_device, rig.accept);
    check(wizard(&rig)->stage == RemapWizardStage::step, "other: another pad's ACCEPT starts INTRO");
    to_listening(&rig);
    tap(&rig, rig.other_device, rig.alternate);
    check(wizard(&rig)->at == 1 && wizard(&rig)->answers[0] == RemapWizardAnswer::skipped, "other: ALTERNATE skips");
    to_listening(&rig);
    tap(&rig, rig.other_device, rig.reset);
    check(wizard(&rig)->at == 2 && wizard(&rig)->answers[1] == RemapWizardAnswer::reset, "other: RESET: the default");
    tap(&rig, rig.other_device, rig.back);
    check(wizard(&rig)->at == 1, "other: CANCEL tapped: back a step");
    run(&rig, FRAME_MS);
    set(&rig, rig.other_device, rig.back, true);
    run(&rig, CLOSE_MS / 2);
    check(remap_wizard_close_progress(wizard(&rig), rig.now_ms, CLOSE_MS) > 0.3f, "other: the close hold's ring");
    run(&rig, CLOSE_MS);
    set(&rig, rig.other_device, rig.back, false);
    check(!remapper_open_now(&rig.remapper), "other: CANCEL held closes the widget, across a step that moved on");
    rig_destroy(&rig);
}

static void test_scope_device_reset()
{
    Rig rig;
    rig_create(&rig);
    check(!remapper_game_scope(&rig.remapper, rig.input), "scope: CORE at first");
    remap_edit_bind_only(rig.input, rig.controller, 0, InputAction::pad_b, InputSource{InputSourceType::button,
                         static_cast<uint16_t>(rig.reset), 100, 0});
    remapper_set_scope(&rig.remapper, rig.input, true);
    check(remapper_game_scope(&rig.remapper, rig.input) && bound_alone(profile(&rig, "game", SNES_JOYPAD), InputAction::pad_b, rig.reset),
          "scope: GAME starts as a copy of the core's");
    // CORE DEVICE changed from QUICK MENU > CONTROLLERS (the core's device on the port): the widget follows.
    rig.input->port_devices[0] = SNES_MOUSE;
    check(!remapper_game_scope(&rig.remapper, rig.input), "device: another device: its own remaps (CORE here)");
    const uint32_t ids[3] = {SNES_JOYPAD, SNES_MOUSE, 0x101};
    check(remapper_device_index(ids, 3, rig.input->port_devices[0]) == 1, "device: CORE DEVICE's row follows the core");
    check(remapper_device_index(ids, 3, 77) == 3, "device: one not listed: none");
    rig.input->port_devices[0] = SNES_JOYPAD;
    check(remapper_game_scope(&rig.remapper, rig.input), "device: back to the joypad: its GAME remap again");
    remapper_reset_all(&rig.remapper, rig.input);
    const InputCoreProfile* game = profile(&rig, "game", SNES_JOYPAD);
    check(game != nullptr && !game->custom && game->overrides.empty() && game->decided, "reset all: the RetroPad, at this SCOPE");
    check(bound_alone(profile(&rig, "", SNES_JOYPAD), InputAction::pad_b, rig.reset), "reset all: the core's untouched");
    remapper_set_scope(&rig.remapper, rig.input, false);
    check(!remapper_game_scope(&rig.remapper, rig.input) && profile(&rig, "game", SNES_JOYPAD) == nullptr, "scope: CORE drops the game's");
    rig_destroy(&rig);
}

static void test_turbo()
{
    Rig rig;
    rig_create(&rig);
    InputSource top = {InputSourceType::button, static_cast<uint16_t>(rig.alternate), 100, 0};
    remap_edit_bind_only(rig.input, rig.controller, 0, InputAction::pad_r, InputSource{InputSourceType::button,
                         static_cast<uint16_t>(rig.reset), 100, 0});
    check(remap_edit_turbo_source(rig.input, rig.controller, 0, InputAction::pad_r).type == InputSourceType::none,
          "turbo: none at first");
    remap_edit_set_turbo(rig.input, rig.controller, 0, InputAction::pad_r, top, 0);
    InputSource turbo = remap_edit_turbo_source(rig.input, rig.controller, 0, InputAction::pad_r);
    check(turbo.type == InputSourceType::button && turbo.code == rig.alternate && turbo.turbo == INPUT_TURBO_DEFAULT,
          "turbo: the dedicated input, at the default frequency");
    const InputBindingOverride* r = change(profile(&rig, "", SNES_JOYPAD), InputAction::pad_r);
    check(r != nullptr && input_sources_count(r->sources) == 2 && r->sources[0].code == rig.reset && r->sources[0].turbo == 0,
          "turbo: MAPPING's input stays as it was");
    remap_edit_turbo_frequency(rig.input, rig.controller, 0, InputAction::pad_r, 3);
    check(remap_edit_turbo_source(rig.input, rig.controller, 0, InputAction::pad_r).turbo == 3, "turbo: frequency 3");
    remap_edit_turbo_frequency(rig.input, rig.controller, 0, InputAction::pad_r, 9);
    check(remap_edit_turbo_source(rig.input, rig.controller, 0, InputAction::pad_r).turbo == REMAP_TURBO_FREQUENCIES,
          "turbo: never past 3");
    InputSource accept = {InputSourceType::button, static_cast<uint16_t>(rig.accept), 100, 0};
    remap_edit_set_turbo(rig.input, rig.controller, 0, InputAction::pad_r, accept, 1);
    r = change(profile(&rig, "", SNES_JOYPAD), InputAction::pad_r);
    check(input_sources_count(r->sources) == 2 && remap_edit_turbo_source(rig.input, rig.controller, 0, InputAction::pad_r).code == rig.accept,
          "turbo: SET again replaces the dedicated one");
    remap_edit_clear_turbo(rig.input, rig.controller, 0, InputAction::pad_r);
    r = change(profile(&rig, "", SNES_JOYPAD), InputAction::pad_r);
    check(input_sources_count(r->sources) == 1 && r->sources[0].code == rig.reset &&
              remap_edit_turbo_source(rig.input, rig.controller, 0, InputAction::pad_r).type == InputSourceType::none,
          "turbo: CLEAR leaves MAPPING's input");
    rig_destroy(&rig);
}

static void test_place()
{
    Rig rig;
    rig_create(&rig);
    check(!rig.remapper.restored, "place: the first time, the menu");
    remapper_choose(&rig.remapper, rig.input, RemapperItem::edit_mapping, rig.now_ms);
    rig.remapper.edit_tab = 2;   // COMBOS
    rig.remapper.focused = RemapperItem::edit_mapping;
    remapper_close(&rig.remapper, rig.input);
    check(remapper_open(&rig.remapper, rig.input, rig.controller, 0, SNES_JOYPAD) && rig.remapper.restored &&
              rig.remapper.page == RemapperPage::edit && rig.remapper.edit_tab == 2 && rig.remapper.select_tab &&
              rig.remapper.focused == RemapperItem::edit_mapping,
          "place: reopened where it was (EDIT MAPPING, COMBOS)");
    // A creator with work not saved: its draft comes back.
    remapper_back(&rig.remapper, rig.input);
    remapper_choose(&rig.remapper, rig.input, RemapperItem::macro_creator, rig.now_ms);
    rig.remapper.draft.macro_editing = true;
    rig.remapper.draft.macro_name = "HADOUKEN";
    InputMacroStep down = {};
    down.buttons = 1u << 5;
    rig.remapper.draft.macro_steps.push_back(down);
    remapper_close(&rig.remapper, rig.input);
    remapper_open(&rig.remapper, rig.input, rig.controller, 0, SNES_JOYPAD);
    check(rig.remapper.page == RemapperPage::macro && rig.remapper.draft.macro_editing && rig.remapper.draft.macro_name == "HADOUKEN" &&
              rig.remapper.draft.macro_steps.size() == 1,
          "place: MACRO CREATOR again, its draft kept");
    // REMAP ALL isn't resumed: its place is the menu.
    remapper_back(&rig.remapper, rig.input);
    rig.remapper.draft = RemapperDraft{};
    remapper_choose(&rig.remapper, rig.input, RemapperItem::remap_all, rig.now_ms);
    remapper_close(&rig.remapper, rig.input);
    remapper_open(&rig.remapper, rig.input, rig.controller, 0, SNES_JOYPAD);
    check(rig.remapper.page == RemapperPage::menu && rig.remapper.wizard.stage == RemapWizardStage::closed,
          "place: REMAP ALL closed ends it (the menu again)");
    // Another port or another CORE DEVICE: nothing kept for it.
    remapper_choose(&rig.remapper, rig.input, RemapperItem::edit_mapping, rig.now_ms);
    remapper_close(&rig.remapper, rig.input);
    remapper_open(&rig.remapper, rig.input, rig.controller, 1, SNES_JOYPAD);
    check(!rig.remapper.restored && rig.remapper.page == RemapperPage::menu, "place: per controller and port");
    remapper_close(&rig.remapper, rig.input);
    remapper_open(&rig.remapper, rig.input, rig.controller, 0, SNES_MOUSE);
    check(!rig.remapper.restored, "place: not for another CORE DEVICE");
    remapper_close(&rig.remapper, rig.input);
    remapper_open(&rig.remapper, rig.input, rig.controller, 0, SNES_JOYPAD);
    remapper_choose(&rig.remapper, rig.input, RemapperItem::edit_mapping, rig.now_ms);
    remapper_device_changed(&rig.remapper, SNES_MOUSE);
    remapper_close(&rig.remapper, rig.input);
    remapper_open(&rig.remapper, rig.input, rig.controller, 0, SNES_MOUSE);
    check(rig.remapper.restored && rig.remapper.page == RemapperPage::edit, "place: CORE DEVICE changed while open: kept for the new one");
    remapper_close(&rig.remapper, rig.input);
    remapper_forget_places(&rig.remapper);
    remapper_open(&rig.remapper, rig.input, rig.controller, 0, SNES_MOUSE);
    check(!rig.remapper.restored, "place: the game closed: forgotten");
    rig_destroy(&rig);
}

static void test_controller_events()
{
    Rig rig;
    rig_create(&rig);
    // The remapper open on port 1's pad: another controller's events are ignored, no card.
    RemapperEventRule other = remapper_controller_event(&rig.remapper, true, rig.controller + 1);
    check(!other.card && !other.may_open, "events: remapper open: another controller: no card, nothing opens");
    RemapperEventRule own = remapper_controller_event(&rig.remapper, true, rig.controller);
    check(own.card && !own.may_open, "events: the remapped controller: its card, nothing opens");
    remapper_close(&rig.remapper, rig.input);
    RemapperEventRule playing = remapper_controller_event(&rig.remapper, true, rig.controller + 1);
    check(playing.card && !playing.may_open, "events: during a game only the card (a saved place opens nothing)");
    RemapperEventRule menus = remapper_controller_event(&rig.remapper, false, rig.controller + 1);
    check(menus.card && menus.may_open, "events: no game: as before");
    rig_destroy(&rig);
}

int main()
{
    test_menu_flow();
    test_wizard();
    test_other_controller();
    test_scope_device_reset();
    test_turbo();
    test_place();
    test_controller_events();
    if (g_failures != 0)
    {
        std::printf("remap wizard: %d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("remap wizard: all checks passed\n");
    return 0;
}

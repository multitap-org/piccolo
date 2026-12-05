#include "remap_wizard.h"

#include "input_devices.h"
#include "remap_edit.h"

// The UI actions' bits, as read from a controller.
constexpr uint8_t BIT_ACCEPT = 1;
constexpr uint8_t BIT_BACK = 2;
constexpr uint8_t BIT_ALTERNATE = 4;
constexpr uint8_t BIT_RESET = 8;
static const InputAction UI_BITS[4] = {InputAction::ui_accept, InputAction::ui_back, InputAction::ui_alternate,
                                       InputAction::ui_reset};

static uint8_t read_bits(const InputSystem* input, uint32_t controller)
{
    uint32_t bits = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        bits |= input_controller_action_held(input, controller, UI_BITS[i]) ? (1u << i) : 0u;
    }
    return static_cast<uint8_t>(bits);
}

static void stop_listening(RemapWizard* wizard, InputSystem* input)
{
    if (wizard->capture.active)
    {
        bind_capture_end(&wizard->capture, input);
    }
}

// A page starts (INTRO, a step, DONE): what is held now counts once let go.
// On a step the close hold is another controller's CANCEL (the remapped one's
// hold binds); elsewhere any controller's.
static void enter_page(RemapWizard* wizard, const InputSystem* input, uint64_t now_ms)
{
    wizard->page_ms = now_ms;
    wizard->own_held = read_bits(input, wizard->controller);
    for (uint32_t i = 0; i < 4; i++)
    {
        wizard->own_down_ms[i] = 0;
    }
    wizard->others_held.assign(input->controllers.size(), 0);
    bool back = wizard->stage != RemapWizardStage::step && (wizard->own_held & BIT_BACK) != 0;
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        if (c != wizard->controller)
        {
            wizard->others_held[c] = read_bits(input, static_cast<uint32_t>(c));
            back = back || (wizard->others_held[c] & BIT_BACK) != 0;
        }
    }
    // A close hold under way goes on (a step that skipped itself meanwhile);
    // anything else held over counts once let go (no tap, no close).
    bool holding = back && wizard->cancel.hold.since_ms != 0 && !wizard->cancel.hold.fired;
    if (!holding)
    {
        wizard->cancel = InputTapHold{};
        wizard->cancel.down = back;
        wizard->cancel.hold.fired = back;
    }
}

static void go_step(RemapWizard* wizard, InputSystem* input, uint32_t at, uint64_t now_ms)
{
    stop_listening(wizard, input);
    wizard->stage = RemapWizardStage::step;
    wizard->at = at;
    enter_page(wizard, input, now_ms);
}

static void next_step(RemapWizard* wizard, InputSystem* input, uint64_t now_ms)
{
    stop_listening(wizard, input);
    if (wizard->at + 1 >= wizard->actions.size())
    {
        wizard->stage = RemapWizardStage::done;
        enter_page(wizard, input, now_ms);
        return;
    }
    go_step(wizard, input, wizard->at + 1, now_ms);
}

bool remap_wizard_open(RemapWizard* wizard, InputSystem* input, uint32_t controller, uint32_t port,
                       const std::vector<InputAction>& actions, const std::vector<std::string>& labels, uint64_t now_ms)
{
    if (actions.empty() || controller >= input->controllers.size() || port >= INPUT_PORT_COUNT)
    {
        return false;
    }
    stop_listening(wizard, input);
    wizard->controller = controller;
    wizard->port = port;
    wizard->actions = actions;
    wizard->labels = labels;
    wizard->labels.resize(actions.size());
    wizard->answers.assign(actions.size(), RemapWizardAnswer::none);
    wizard->at = 0;
    wizard->kept = false;
    wizard->backup = *remap_edit_profile(input, controller, port);
    wizard->stage = RemapWizardStage::intro;
    enter_page(wizard, input, now_ms);
    return true;
}

bool remap_wizard_open_now(const RemapWizard* wizard)
{
    return wizard->stage != RemapWizardStage::closed;
}

bool remap_wizard_listening(const RemapWizard* wizard)
{
    return wizard->stage == RemapWizardStage::step && wizard->capture.active;
}

void remap_wizard_close(RemapWizard* wizard, InputSystem* input)
{
    if (wizard->stage == RemapWizardStage::closed)
    {
        return;
    }
    stop_listening(wizard, input);
    if (wizard->controller < input->controllers.size())
    {
        *remap_edit_profile(input, wizard->controller, wizard->port) = wizard->backup;
    }
    wizard->stage = RemapWizardStage::closed;
}

void remap_wizard_press(RemapWizard* wizard, InputSystem* input, RemapWizardPress press, uint64_t now_ms)
{
    bool step = wizard->stage == RemapWizardStage::step;
    switch (press)
    {
        case RemapWizardPress::none:
            break;
        case RemapWizardPress::start:
            if (wizard->stage == RemapWizardStage::intro)
            {
                go_step(wizard, input, 0, now_ms);
            }
            break;
        case RemapWizardPress::back:
            if (wizard->stage == RemapWizardStage::done)
            {
                go_step(wizard, input, static_cast<uint32_t>(wizard->actions.size()) - 1, now_ms);
            }
            else if (step && wizard->at > 0)
            {
                go_step(wizard, input, wizard->at - 1, now_ms);
            }
            else if (step)
            {
                stop_listening(wizard, input);   // the first step: INTRO again (CANCEL held closes there)
                wizard->stage = RemapWizardStage::intro;
                enter_page(wizard, input, now_ms);
            }
            break;
        case RemapWizardPress::skip:
            if (step)
            {
                wizard->answers[wizard->at] = RemapWizardAnswer::skipped;
                next_step(wizard, input, now_ms);
            }
            break;
        case RemapWizardPress::reset:
            if (step)
            {
                stop_listening(wizard, input);
                remap_edit_default(input, wizard->controller, wizard->port, wizard->actions[wizard->at]);
                wizard->answers[wizard->at] = RemapWizardAnswer::reset;
                next_step(wizard, input, now_ms);
            }
            break;
        case RemapWizardPress::keep:
            if (wizard->stage == RemapWizardStage::done)
            {
                stop_listening(wizard, input);
                // Kept as it is now; decided even if nothing changed (HOLD
                // START TO REMAP doesn't ask again).
                remap_edit_profile(input, wizard->controller, wizard->port)->decided = true;
                wizard->stage = RemapWizardStage::closed;
                wizard->kept = true;
            }
            break;
        case RemapWizardPress::close:
            remap_wizard_close(wizard, input);
            break;
    }
}

// The step's listening: a control taken (the next step), nothing in time
// (it skips itself), Escape or the device gone (closes).
static void listen(RemapWizard* wizard, InputSystem* input, uint64_t now_ms)
{
    InputSource source = {};
    BindCaptured captured = bind_capture_update(&wizard->capture, input, now_ms, &source);
    if (captured == BindCaptured::source)
    {
        remap_edit_bind_only(input, wizard->controller, wizard->port, wizard->actions[wizard->at], source);
        wizard->answers[wizard->at] = RemapWizardAnswer::bound;
        next_step(wizard, input, now_ms);
    }
    else if (captured == BindCaptured::ended)
    {
        if (now_ms - wizard->capture.started_ms > input->settings.press_ms)
        {
            wizard->answers[wizard->at] = RemapWizardAnswer::skipped;   // nothing came: as it was
            next_step(wizard, input, now_ms);
        }
        else
        {
            remap_wizard_close(wizard, input);   // Escape (the SET rule), or the controller went away
        }
    }
}

// The controllers' UI actions for this frame, as a press.
static RemapWizardPress ui_press(RemapWizard* wizard, const InputSystem* input, uint64_t now_ms, uint64_t close_ms)
{
    bool step = wizard->stage == RemapWizardStage::step;
    // Every other controller: a press.
    if (wizard->others_held.size() != input->controllers.size())
    {
        wizard->others_held.resize(input->controllers.size(), 0xFF);   // new ones count once let go
    }
    uint32_t others_pressed = 0;
    bool others_back = false;
    for (size_t c = 0; c < input->controllers.size(); c++)
    {
        if (c == wizard->controller)
        {
            continue;
        }
        uint8_t bits = read_bits(input, static_cast<uint32_t>(c));
        others_pressed |= static_cast<uint32_t>(bits & ~wizard->others_held[c]) & 0xFFu;
        others_back = others_back || (bits & BIT_BACK) != 0;
        wizard->others_held[c] = bits;
    }
    // The remapped controller: a press, and on a step a tap (held, its
    // button is the answer).
    uint8_t own = read_bits(input, wizard->controller);
    uint32_t own_pressed = static_cast<uint32_t>(own & ~wizard->own_held) & 0xFFu;
    uint32_t own_taps = 0;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint8_t bit = static_cast<uint8_t>(1u << i);
        if ((own_pressed & bit) != 0)
        {
            wizard->own_down_ms[i] = now_ms;
        }
        if ((wizard->own_held & bit) != 0 && (own & bit) == 0)
        {
            if (wizard->own_down_ms[i] != 0 && now_ms - wizard->own_down_ms[i] < input->settings.hold_ms)
            {
                own_taps |= bit;
            }
            wizard->own_down_ms[i] = 0;
        }
    }
    wizard->own_held = own;
    uint32_t pressed = others_pressed | (step ? 0u : own_pressed);
    uint32_t tapped = step ? own_taps : 0u;
    bool back_held = others_back || (!step && (own & BIT_BACK) != 0);
    InputTapHoldEvent cancel = input_tap_hold_update(&wizard->cancel, back_held, now_ms, close_ms);
    if (cancel == InputTapHoldEvent::hold)
    {
        return RemapWizardPress::close;
    }
    if (cancel == InputTapHoldEvent::tap || (tapped & BIT_BACK) != 0)
    {
        return RemapWizardPress::back;
    }
    uint32_t acted = pressed | tapped;
    if ((acted & BIT_ACCEPT) != 0 && !step)
    {
        return wizard->stage == RemapWizardStage::intro ? RemapWizardPress::start : RemapWizardPress::keep;
    }
    if ((acted & BIT_ALTERNATE) != 0 && step)
    {
        return RemapWizardPress::skip;
    }
    if ((acted & BIT_RESET) != 0 && step)
    {
        return RemapWizardPress::reset;
    }
    return RemapWizardPress::none;
}

void remap_wizard_update(RemapWizard* wizard, InputSystem* input, uint64_t now_ms, uint64_t close_ms)
{
    if (wizard->stage == RemapWizardStage::closed)
    {
        return;
    }
    if (wizard->controller >= input->controllers.size() ||
        input_devices_find_const(&input->devices, input->controllers[wizard->controller].device_id) == nullptr)
    {
        remap_wizard_close(wizard, input);   // the controller went away
        return;
    }
    // (Not while CANCEL is held to close.)
    if (wizard->stage == RemapWizardStage::intro && now_ms - wizard->page_ms >= input->settings.press_ms &&
        wizard->cancel.hold.since_ms == 0)
    {
        go_step(wizard, input, 0, now_ms);   // INTRO starts by itself
        return;
    }
    if (wizard->stage == RemapWizardStage::step)
    {
        if (wizard->capture.active)
        {
            uint32_t at = wizard->at;
            listen(wizard, input, now_ms);
            if (wizard->stage != RemapWizardStage::step || wizard->at != at)
            {
                return;   // a page of its own from the next frame
            }
        }
        else if (now_ms - wizard->page_ms >= BIND_CAPTURE_COOL_OFF_MS)
        {
            bind_capture_start(&wizard->capture, input, input->controllers[wizard->controller].device_id,
                               wizard->actions[wizard->at], 0, now_ms);
        }
    }
    remap_wizard_press(wizard, input, ui_press(wizard, input, now_ms, close_ms), now_ms);
}

uint64_t remap_wizard_seconds_left(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms)
{
    uint64_t elapsed = now_ms - wizard->page_ms;
    uint64_t total = input->settings.press_ms;
    if (wizard->stage == RemapWizardStage::step)
    {
        if (wizard->capture.active)
        {
            return bind_capture_seconds_left(&wizard->capture, input, now_ms);
        }
        total += BIND_CAPTURE_COOL_OFF_MS;   // (the cool-off, then the listening)
    }
    else if (wizard->stage != RemapWizardStage::intro)
    {
        return 0;
    }
    return elapsed < total ? (total - elapsed + 999) / 1000 : 0;
}

float remap_wizard_bind_progress(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms)
{
    return remap_wizard_listening(wizard) ? input_capture_hold_progress(input, now_ms) : 0.0f;
}

InputSource remap_wizard_current_source(const RemapWizard* wizard, const InputSystem* input)
{
    if (wizard->stage != RemapWizardStage::step || wizard->at >= wizard->actions.size())
    {
        return InputSource{};
    }
    InputBindingSet effective = {};
    input_effective_bindings(input, wizard->controller, wizard->port, &effective);
    const InputSource* sources = effective.sources[static_cast<uint32_t>(wizard->actions[wizard->at])];
    for (uint32_t s = 0; s < INPUT_SOURCES_PER_ACTION; s++)
    {
        if (sources[s].type != InputSourceType::none)
        {
            return sources[s];
        }
    }
    return InputSource{};
}

float remap_wizard_close_progress(const RemapWizard* wizard, uint64_t now_ms, uint64_t close_ms)
{
    uint64_t since = wizard->cancel.hold.since_ms;
    if (since == 0 || now_ms < since || close_ms == 0 || wizard->cancel.hold.fired)
    {
        return 0.0f;
    }
    float progress = static_cast<float>(now_ms - since) / static_cast<float>(close_ms);
    return progress > 1.0f ? 1.0f : progress;
}

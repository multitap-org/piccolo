#include "remap_wizard.h"

#include "input_devices.h"
#include "remap_edit.h"

constexpr uint8_t HELD_ACCEPT = 1;
constexpr uint8_t HELD_ALTERNATE = 2;
constexpr uint8_t HELD_RESET = 4;

// Another controller's CANCEL is being held to close (it goes on across a
// step that moves on by itself meanwhile).
static bool closing(const RemapWizard* wizard)
{
    return wizard->cancel.hold.since_ms != 0 && !wizard->cancel.hold.fired;
}

// A step starts: after the cool-off it listens; the button that got here
// counts again only once let go.
static void enter_step(RemapWizard* wizard, uint64_t now_ms)
{
    wizard->step_ms = now_ms;
    wizard->wait_release = true;
    if (!closing(wizard))
    {
        wizard->cancel = InputTapHold{};   // (a CANCEL held over counts again once let go)
    }
}

static void stop_listening(RemapWizard* wizard, InputSystem* input)
{
    if (wizard->capture.active)
    {
        bind_capture_end(&wizard->capture, input);
    }
}

static void next_step(RemapWizard* wizard, InputSystem* input, uint64_t now_ms)
{
    stop_listening(wizard, input);
    wizard->at++;
    if (wizard->at >= wizard->actions.size())
    {
        wizard->at = static_cast<uint32_t>(wizard->actions.size()) - 1;
        wizard->stage = RemapWizardStage::done;
        wizard->wait_release = true;
        if (!closing(wizard))
        {
            wizard->cancel = InputTapHold{};
        }
        return;
    }
    enter_step(wizard, now_ms);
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
    wizard->held = 0;
    wizard->kept = false;
    wizard->backup = *remap_edit_profile(input, controller, port);
    wizard->stage = RemapWizardStage::step;
    enter_step(wizard, now_ms);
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
        case RemapWizardPress::back:
            if (wizard->stage == RemapWizardStage::done)
            {
                wizard->stage = RemapWizardStage::step;
                enter_step(wizard, now_ms);   // (at is the last step)
            }
            else if (step && wizard->at > 0)
            {
                stop_listening(wizard, input);
                wizard->at--;
                enter_step(wizard, now_ms);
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
                // Kept as it is now; written down even if nothing changed (the
                // player decided: HOLD START TO REMAP doesn't ask again).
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

// The listening: a control taken, or the time-out (the step moves on by
// itself), or Escape / the device gone (closes).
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
            wizard->answers[wizard->at] = RemapWizardAnswer::skipped;   // nothing came in time: as it was, on
            next_step(wizard, input, now_ms);
        }
        else
        {
            remap_wizard_close(wizard, input);   // Escape (the SET rule), or the controller went away
        }
    }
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
    if (wizard->stage == RemapWizardStage::step)
    {
        uint32_t at = wizard->at;
        if (wizard->capture.active)
        {
            listen(wizard, input, now_ms);
        }
        else if (now_ms - wizard->step_ms >= BIND_CAPTURE_COOL_OFF_MS)
        {
            // The cool-off (the press that got here is let go), then it listens.
            bind_capture_start(&wizard->capture, input, input->controllers[wizard->controller].device_id,
                               wizard->actions[wizard->at], 0, now_ms);
        }
        if (wizard->stage != RemapWizardStage::step || wizard->at != at)
        {
            return;   // a new page: its buttons from the next frame
        }
    }
    if (wizard->stage == RemapWizardStage::closed)
    {
        return;
    }
    // The UI actions: on a step only the other controllers' (the keyboard,
    // another pad: the remapped one's every button is an answer there); on
    // DONE any controller's.
    bool step = wizard->stage == RemapWizardStage::step;
    bool back = false;
    uint32_t bits = 0;
    for (size_t i = 0; i < input->controllers.size(); i++)
    {
        uint32_t c = static_cast<uint32_t>(i);
        if (step && c == wizard->controller)
        {
            continue;
        }
        back = back || input_controller_action_held(input, c, InputAction::ui_back);
        bits |= input_controller_action_held(input, c, InputAction::ui_accept) ? HELD_ACCEPT : 0u;
        bits |= input_controller_action_held(input, c, InputAction::ui_alternate) ? HELD_ALTERNATE : 0u;
        bits |= input_controller_action_held(input, c, InputAction::ui_reset) ? HELD_RESET : 0u;
    }
    uint8_t held = static_cast<uint8_t>(bits);
    if (wizard->wait_release)
    {
        // A close hold under way goes on; anything else held counts once let go.
        bool was_closing = closing(wizard);
        if (was_closing && input_tap_hold_update(&wizard->cancel, back, now_ms, close_ms) == InputTapHoldEvent::hold)
        {
            remap_wizard_close(wizard, input);
            return;
        }
        wizard->wait_release = held != 0 || (back && !was_closing);
        wizard->held = held;
        return;
    }
    uint8_t pressed = static_cast<uint8_t>(held & ~wizard->held);
    wizard->held = held;
    InputTapHoldEvent cancel = input_tap_hold_update(&wizard->cancel, back, now_ms, close_ms);
    RemapWizardPress press = RemapWizardPress::none;
    if (cancel == InputTapHoldEvent::hold)
    {
        press = RemapWizardPress::close;
    }
    else if (cancel == InputTapHoldEvent::tap)
    {
        press = RemapWizardPress::back;
    }
    else if ((pressed & HELD_ACCEPT) != 0 && !step)
    {
        press = RemapWizardPress::keep;
    }
    else if ((pressed & HELD_ALTERNATE) != 0)
    {
        press = RemapWizardPress::skip;
    }
    else if ((pressed & HELD_RESET) != 0)
    {
        press = RemapWizardPress::reset;
    }
    remap_wizard_press(wizard, input, press, now_ms);
}

float remap_wizard_bind_progress(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms)
{
    return remap_wizard_listening(wizard) ? input_capture_hold_progress(input, now_ms) : 0.0f;
}

uint64_t remap_wizard_seconds_left(const RemapWizard* wizard, const InputSystem* input, uint64_t now_ms)
{
    return remap_wizard_listening(wizard) ? bind_capture_seconds_left(&wizard->capture, input, now_ms) : 0;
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

RemapWizardDot remap_wizard_dot(const RemapWizard* wizard, uint32_t step)
{
    if (wizard->stage == RemapWizardStage::done || step < wizard->at)
    {
        return RemapWizardDot::done;
    }
    return step == wizard->at ? RemapWizardDot::current : RemapWizardDot::to_do;
}

#include "remap_wizard_widget.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "pad_picture.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

constexpr float WINDOW_WIDTH = 320.0f;    // as MAP CONTROLLER's
constexpr float WINDOW_HEIGHT = 236.0f;
constexpr float PAD_TOP = 64.0f;          // the drawing, always in the same place
constexpr float PAD_UNIT = 1.25f;
constexpr float PAGE_PAD_UNIT = 1.75f;    // on a page (phones, consoles): at most
constexpr uint32_t YELLOW = 0xFFFFDC50u;  // like the lit pad
constexpr uint32_t BUTTONS_MAX = 5;

static uint32_t title_color()
{
    return retro_ui_page_mode() ? YELLOW : retro_ui_section_color();
}

static void draw_pad(const RemapWizardWidgetState* state, float block)
{
    if (!state->gamepad)
    {
        return;
    }
    if (!retro_ui_page_mode())
    {
        retro_ui_down_to(PAD_TOP * block);
        pad_picture_draw_view(state->layout, PadView::front, state->lit, state->minus, PAD_UNIT * block);
        return;
    }
    retro_ui_spacing();
    float width = retro_ui_width_left();
    float unit = std::floor(width / block / 100.0f * 4.0f) * 0.25f;   // quarters of a block
    unit = unit < PAGE_PAD_UNIT ? unit : PAGE_PAD_UNIT;
    pad_picture_draw_on_dark(state->layout, PadView::front, state->lit, state->minus, unit * block, width);
    retro_ui_spacing();
}

// The buttons for the mouse and touch, at the bottom.
struct WizardButton
{
    const char*      id = nullptr;
    const char*      label = nullptr;
    RemapWizardPress press = RemapWizardPress::none;
    bool             enabled = true;
};

static void draw_buttons(const WizardButton* buttons, uint32_t count, RemapWizardWidgetAction* action)
{
    if (retro_ui_page_mode())
    {
        RetroUiModalButton shown[BUTTONS_MAX] = {};
        for (uint32_t i = 0; i < count; i++)
        {
            shown[i].id = buttons[i].id;
            shown[i].label = buttons[i].label;
            shown[i].enabled = buttons[i].enabled;
        }
        int32_t pressed = retro_ui_modal_buttons(shown, count);
        if (pressed >= 0)
        {
            action->press = buttons[pressed].press;
        }
        return;
    }
    retro_ui_down_to(retro_ui_bottom_line_y());
    for (uint32_t i = 0; i < count; i++)
    {
        if (i > 0)
        {
            retro_ui_same_line();
        }
        retro_ui_begin_disabled(!buttons[i].enabled);
        if (retro_ui_button(buttons[i].label) && action->press == RemapWizardPress::none)
        {
            action->press = buttons[i].press;
        }
        retro_ui_end_disabled();
    }
}

static WizardButton button(const char* id, const char* label, RemapWizardPress press, bool enabled)
{
    WizardButton made;
    made.id = id;
    made.label = label;
    made.press = press;
    made.enabled = enabled;
    return made;
}

// A bottom button's label with the pad's button that does it: "[Y] SKIP"
// (Andrés: the pad presses them too, by the four UI actions).
struct ButtonLabels
{
    char text[BUTTONS_MAX][80] = {};
    uint32_t count = 0;
};

static const char* with_key(ButtonLabels* labels, const char* key, const char* word)
{
    char* out = labels->text[labels->count < BUTTONS_MAX ? labels->count : BUTTONS_MAX - 1];
    labels->count++;
    if (key[0] != '\0')
    {
        std::snprintf(out, sizeof(labels->text[0]), "[%s] %s", key, word);
    }
    else
    {
        std::snprintf(out, sizeof(labels->text[0]), "%s", word);
    }
    return out;
}

// The close hold's ring (CANCEL held), after a line saying how to close.
static void close_line(const RemapWizardWidgetState* state, const char* text)
{
    if (state->close_progress > 0.0f)
    {
        retro_ui_text_wrapped_before_ring(retro_ui_palette()->highlight, text);
        retro_ui_hold_ring(state->close_progress, YELLOW);
    }
    else
    {
        retro_ui_dim_text_wrapped_at(text, 0.0f);
    }
}

static void draw_intro(const RemapWizard* wizard, const RemapWizardWidgetState* state, RemapWizardWidgetAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_text_wrapped_colored(title_color(), piccolo_text(strings, Str::remap_wizard_intro_title));
    char text[320] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_intro), static_cast<unsigned>(wizard->actions.size()),
                  state->device, static_cast<unsigned>(state->timeout_s));
    retro_ui_text_wrapped(text);
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_intro_keys), state->back, state->alternate,
                  state->reset);
    retro_ui_text_wrapped(text);
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_starts_in), static_cast<unsigned>(state->seconds_left));
    retro_ui_text_wrapped_colored(YELLOW, text);
    ButtonLabels labels;
    char close[96] = {};
    std::snprintf(close, sizeof(close), "%s", piccolo_text(strings, Str::remap_wizard_close_hold));
    close_line(state, with_key(&labels, state->back, close));
    WizardButton buttons[2] = {
        button("close", piccolo_text(strings, Str::remap_wizard_close), RemapWizardPress::close, true),
        button("start", with_key(&labels, state->accept, piccolo_text(strings, Str::remap_wizard_start)), RemapWizardPress::start, true),
    };
    draw_buttons(buttons, 2, action);
}

static void draw_step(const RemapWizard* wizard, const RemapWizardWidgetState* state, float block,
                      RemapWizardWidgetAction* action)
{
    const Localization* strings = state->strings;
    const char* label = wizard->labels[wizard->at].c_str();
    char text[256] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_step), static_cast<unsigned>(wizard->at + 1),
                  static_cast<unsigned>(wizard->actions.size()), label);
    retro_ui_text_wrapped_colored(title_color(), text);
    draw_pad(state, block);
    // HOLD the button you want: the ring fills (as SET's and MAP CONTROLLER's).
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_press), label);
    retro_ui_text_wrapped_before_ring(title_color(), text);
    retro_ui_hold_ring(state->bind_progress, YELLOW);
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_now),
                  state->now[0] != '\0' ? state->now : piccolo_text(strings, Str::remap_wizard_nothing));
    retro_ui_text_wrapped(text);
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_skips_in), static_cast<unsigned>(state->seconds_left));
    retro_ui_text_wrapped_colored(YELLOW, text);
    close_line(state, piccolo_text(strings, Str::remap_wizard_listening_help));
    // The pad's taps do these (held, the button is the answer).
    ButtonLabels labels;
    WizardButton buttons[BUTTONS_MAX] = {};
    uint32_t count = 0;
    buttons[count++] = button("back", with_key(&labels, state->back, piccolo_text(strings, Str::remap_wizard_back)),
                              RemapWizardPress::back, true);
    buttons[count++] = button("skip", with_key(&labels, state->alternate, piccolo_text(strings, Str::remap_wizard_skip)),
                              RemapWizardPress::skip, true);
    buttons[count++] = button("default", with_key(&labels, state->reset, piccolo_text(strings, Str::remap_wizard_default)),
                              RemapWizardPress::reset, true);
    buttons[count++] = button("close", piccolo_text(strings, Str::remap_wizard_close), RemapWizardPress::close, true);
    draw_buttons(buttons, count, action);
}

static void draw_done(const RemapWizard* wizard, const RemapWizardWidgetState* state, RemapWizardWidgetAction* action)
{
    const Localization* strings = state->strings;
    uint32_t bound = 0;
    uint32_t skipped = 0;
    uint32_t reset = 0;
    for (size_t i = 0; i < wizard->answers.size(); i++)
    {
        bound += wizard->answers[i] == RemapWizardAnswer::bound ? 1u : 0u;
        skipped += wizard->answers[i] == RemapWizardAnswer::skipped ? 1u : 0u;
        reset += wizard->answers[i] == RemapWizardAnswer::reset ? 1u : 0u;
    }
    retro_ui_text_wrapped_colored(title_color(), piccolo_text(strings, Str::remap_wizard_done_title));
    char text[256] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_summary), static_cast<unsigned>(bound),
                  static_cast<unsigned>(skipped), static_cast<unsigned>(reset));
    retro_ui_text_wrapped(text);
    std::snprintf(text, sizeof(text), piccolo_text(strings, state->game_scope ? Str::remap_wizard_scope_game : Str::remap_wizard_scope_core),
                  state->device);
    retro_ui_text_wrapped(text);
    ButtonLabels labels;
    close_line(state, with_key(&labels, state->back, piccolo_text(strings, Str::remap_wizard_close_hold)));
    WizardButton buttons[3] = {
        button("back", with_key(&labels, state->back, piccolo_text(strings, Str::remap_wizard_back)), RemapWizardPress::back, true),
        button("close", piccolo_text(strings, Str::remap_wizard_close), RemapWizardPress::close, true),
        button("keep", with_key(&labels, state->accept, piccolo_text(strings, Str::remap_wizard_keep)), RemapWizardPress::keep, true),
    };
    draw_buttons(buttons, 3, action);
}

void remap_wizard_widget_draw(const RemapWizard* wizard, const RemapWizardWidgetState* state, RetroUiFont* pixel_font,
                              int32_t scale, RemapWizardWidgetAction* action)
{
    if (!remap_wizard_open_now(wizard))
    {
        return;
    }
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    retro_ui_push_theme(pixel_font, scale);
    float width = WINDOW_WIDTH * block;
    float height = WINDOW_HEIGHT * block;
    width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    height = height < screen_height - 24.0f * block ? height : screen_height - 24.0f * block;
    RetroUiWindow frame = {};
    frame.id = "remap_wizard";
    frame.title = piccolo_text(state->strings, Str::remap_wizard_title);
    frame.width = width;
    frame.height = height;
    frame.centered = true;
    frame.closable = false;   // CLOSE, CANCEL held, Escape
    frame.scrolls = false;
    frame.modal = true;
    frame.no_help_bar = true;
    if (retro_ui_window_begin(&frame, scale, nullptr))
    {
        char heading[160] = {};
        char port[32] = {};
        std::snprintf(port, sizeof(port), piccolo_text(state->strings, Str::remap_card_port), static_cast<unsigned>(wizard->port + 1));
        // The core's device on that port (SNES JOYPAD), the port, the controller.
        std::snprintf(heading, sizeof(heading), "%s  -  %s  -  %s", state->device, port, state->controller);
        retro_ui_separator_text(heading);
        if (wizard->stage == RemapWizardStage::intro)
        {
            draw_intro(wizard, state, action);
        }
        else if (wizard->stage == RemapWizardStage::done)
        {
            draw_done(wizard, state, action);
        }
        else
        {
            draw_step(wizard, state, block, action);
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

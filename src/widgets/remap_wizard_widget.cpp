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
constexpr float WINDOW_HEIGHT = 252.0f;   // (the answers' list beside the drawing)
constexpr float PAD_TOP = 24.0f;          // the drawing, always in the same place (under the heading's one line)
constexpr float PAD_UNIT = 1.25f;
constexpr float PAGE_PAD_UNIT = 1.75f;    // on a page (phones, consoles): at most
constexpr float PAGE_PAD_SHARE = 0.45f;   // on a page: the drawing's share of the width (the answers take the rest)
constexpr uint32_t YELLOW = 0xFFFFDC50u;  // like the lit pad
constexpr uint32_t BUTTONS_MAX = 5;
constexpr uint32_t ANSWER_ROWS = 12;      // the answers' list shows at most this many (a SNES pad's twelve)

static uint32_t title_color()
{
    return retro_ui_page_mode() ? YELLOW : retro_ui_section_color();
}

// "[name] WORD", one hint of the help line, after the ones before.
static void add_hint(char* line, size_t size, const char* key, const char* word)
{
    if (key[0] == '\0')
    {
        return;
    }
    size_t used = std::strlen(line);
    std::snprintf(line + used, size - used, "%s[%s] %s", used > 0 ? "  " : "", key, word);
}

// A hint line, with the close hold's ring when CANCEL is held.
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

// A small dot per step under the drawing, on its left edge: done (the text's
// color), the current one (lit), to do (greyed). As MAP CONTROLLER's page
// indicator, half the text's size.
static void draw_dots(const RemapWizard* wizard)
{
    uint32_t total = static_cast<uint32_t>(wizard->actions.size());
    if (total == 0)
    {
        return;
    }
    float size = static_cast<float>(static_cast<int>(retro_ui_font_size() * 0.5f));
    float gap = size;
    float width = static_cast<float>(total) * size + static_cast<float>(total - 1) * gap;
    float spacing_below = retro_ui_line_step() - retro_ui_line_height();
    retro_ui_canvas(width, size + spacing_below);
    for (uint32_t s = 0; s < total; s++)
    {
        RemapWizardDot dot = remap_wizard_dot(wizard, s);
        uint32_t color = dot == RemapWizardDot::current ? YELLOW
                         : dot == RemapWizardDot::done  ? retro_ui_palette()->text
                                                        : retro_ui_palette()->text_disabled;
        retro_ui_canvas_rect(static_cast<float>(s) * (size + gap), 0.0f, size, size, color);
    }
}

// The answers so far at the drawing's right, a row per button of the core's
// pad: its name and what it has (the button taken, UNCHANGED, DEFAULT; empty
// while not reached), the current one marked and lit.
static void draw_answers(const RemapWizard* wizard, const RemapWizardWidgetState* state)
{
    float start = retro_ui_cursor_x();
    float label_width = 0.0f;
    for (uint32_t r = 0; r < state->row_count; r++)
    {
        float width = retro_ui_text_width(state->row_label[r]);
        label_width = width > label_width ? width : label_width;
    }
    float column = start + retro_ui_text_width("> ") + label_width + retro_ui_text_width("  ");
    bool steps = wizard->stage == RemapWizardStage::step;
    // At most ANSWER_ROWS (the window doesn't scroll): those around the current one.
    uint32_t first = 0;
    if (state->row_count > ANSWER_ROWS)
    {
        uint32_t at = steps ? wizard->at : state->row_count - 1;
        first = at > ANSWER_ROWS / 2 ? at - ANSWER_ROWS / 2 : 0;
        first = first + ANSWER_ROWS > state->row_count ? state->row_count - ANSWER_ROWS : first;
    }
    uint32_t last = first + ANSWER_ROWS < state->row_count ? first + ANSWER_ROWS : state->row_count;
    for (uint32_t r = first; r < last; r++)
    {
        bool current = steps && r == wizard->at;
        uint32_t color = current ? YELLOW : (state->row_value[r][0] != '\0' ? retro_ui_palette()->text : retro_ui_palette()->text_disabled);
        char label[64] = {};
        std::snprintf(label, sizeof(label), "%s%s", current ? "> " : "  ", state->row_label[r]);
        retro_ui_text_colored(color, label);
        retro_ui_same_line_at(column);
        retro_ui_text_colored(color, state->row_value[r][0] != '\0' ? state->row_value[r] : "-");
    }
}

// The drawing, always in the same place and size on every page (Andrés,
// 2026-12-04: it stays where it was), on the left; the answers at its right.
static void draw_pad(const RemapWizard* wizard, const RemapWizardWidgetState* state, float block)
{
    if (!retro_ui_page_mode())
    {
        retro_ui_down_to(PAD_TOP * block);
        // At the left, on the text's edge.
        pad_picture_draw_view_left(state->layout, PadView::front, state->lit, state->minus, PAD_UNIT * block);
    }
    else
    {
        retro_ui_spacing();
        float width = std::floor(retro_ui_width_left() * PAGE_PAD_SHARE);   // (the window's: the same on every page)
        float unit = std::floor(width / block / 100.0f * 4.0f) * 0.25f;     // quarters of a block
        unit = unit < PAGE_PAD_UNIT ? unit : PAGE_PAD_UNIT;
        pad_picture_draw_on_dark(state->layout, PadView::front, state->lit, state->minus, unit * block, 100.0f * unit * block);
    }
    retro_ui_same_line();
    retro_ui_begin_group();
    draw_answers(wizard, state);
    retro_ui_end_group();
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

static void draw_step(const RemapWizard* wizard, const RemapWizardWidgetState* state, float block,
                      RemapWizardWidgetAction* action)
{
    const Localization* strings = state->strings;
    const char* label = wizard->labels[wizard->at].c_str();
    bool listening = remap_wizard_listening(wizard);
    char text[256] = {};
    // No step counter (Andrés, 2026-12-04: the dots under the drawing say it):
    // the drawing, its dots, then the one prompt naming the core's button.
    draw_pad(wizard, state, block);
    draw_dots(wizard);
    // The control held for it fills a ring (HOLD TO BIND, as SET's); the
    // count is to the step moving on by itself.
    char press[200] = {};
    std::snprintf(press, sizeof(press), piccolo_text(strings, Str::remap_wizard_press), label);
    if (listening)
    {
        std::snprintf(text, sizeof(text), "%s (%u)", press, static_cast<unsigned>(state->seconds_left));
    }
    else
    {
        std::snprintf(text, sizeof(text), "%s", press);   // (the cool-off: it listens in a moment)
    }
    retro_ui_text_wrapped_before_ring(title_color(), text);
    retro_ui_hold_ring(state->bind_progress, YELLOW);
    // Who drives (Andrés, 2026-12-04): the remapped pad can't skip, go back
    // or close (its every press is an answer), so only the rules show; the
    // keyboard or another pad get their keys for those; the mouse and touch
    // the buttons.
    if (state->driver == RemapWizardDriver::remapped)
    {
        retro_ui_dim_text_wrapped_at(piccolo_text(strings, Str::remap_wizard_listening_help), 0.0f);
        return;
    }
    if (state->driver == RemapWizardDriver::keys)
    {
        char help[256] = {};
        add_hint(help, sizeof(help), state->alternate, piccolo_text(strings, Str::remap_wizard_skip));
        add_hint(help, sizeof(help), state->reset, piccolo_text(strings, Str::remap_wizard_default));
        add_hint(help, sizeof(help), state->back, piccolo_text(strings, Str::remap_wizard_back));
        add_hint(help, sizeof(help), state->back, piccolo_text(strings, Str::remap_wizard_close_hold));
        close_line(state, help);
        return;
    }
    // BACK, SKIP, DEFAULT, CLOSE (the mouse, touch).
    WizardButton buttons[BUTTONS_MAX] = {};
    uint32_t count = 0;
    buttons[count++] = button("back", piccolo_text(strings, Str::remap_wizard_back), RemapWizardPress::back, wizard->at > 0);
    buttons[count++] = button("skip", piccolo_text(strings, Str::remap_wizard_skip), RemapWizardPress::skip, true);
    buttons[count++] = button("default", piccolo_text(strings, Str::remap_wizard_default), RemapWizardPress::reset, true);
    buttons[count++] = button("close", piccolo_text(strings, Str::remap_wizard_close), RemapWizardPress::close, true);
    draw_buttons(buttons, count, action);
}

static void draw_done(const RemapWizard* wizard, const RemapWizardWidgetState* state, float block, RemapWizardWidgetAction* action)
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
    draw_pad(wizard, state, block);   // (the drawing stays in its place on DONE too, nothing lit)
    draw_dots(wizard);
    retro_ui_text_wrapped_colored(title_color(), piccolo_text(strings, Str::remap_wizard_done_title));
    char text[256] = {};
    std::snprintf(text, sizeof(text), piccolo_text(strings, Str::remap_wizard_summary), static_cast<unsigned>(bound),
                  static_cast<unsigned>(skipped), static_cast<unsigned>(reset));
    retro_ui_text_wrapped(text);
    retro_ui_text_wrapped(piccolo_text(strings, state->game_scope ? Str::remap_wizard_scope_game : Str::remap_wizard_scope_core));
    if (state->driver != RemapWizardDriver::pointer)
    {
        // A pad (the remapped one too: DONE doesn't listen) or the keyboard: its keys.
        char help[256] = {};
        add_hint(help, sizeof(help), state->accept, piccolo_text(strings, Str::remap_wizard_keep));
        add_hint(help, sizeof(help), state->back, piccolo_text(strings, Str::remap_wizard_back));
        add_hint(help, sizeof(help), state->back, piccolo_text(strings, Str::remap_wizard_close_hold));
        close_line(state, help);
        return;
    }
    WizardButton buttons[3] = {
        button("back", piccolo_text(strings, Str::remap_wizard_back), RemapWizardPress::back, true),
        button("close", piccolo_text(strings, Str::remap_wizard_close), RemapWizardPress::close, true),
        button("keep", piccolo_text(strings, Str::remap_wizard_keep), RemapWizardPress::keep, true),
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
        std::snprintf(heading, sizeof(heading), "%s  -  %s", state->controller, port);
        retro_ui_text(heading);   // one plain line (never wrapped: the drawing under it keeps its place)
        if (wizard->stage == RemapWizardStage::done)
        {
            draw_done(wizard, state, block, action);
        }
        else
        {
            draw_step(wizard, state, block, action);
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

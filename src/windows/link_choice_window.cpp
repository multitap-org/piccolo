#include "link_choice_window.h"

#include <cstdio>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

void link_choice_window_state(LinkChoiceWindowState* state, const Localization* strings, const char* title,
                              const char* device)
{
    state->strings = strings;
    std::snprintf(state->title, sizeof(state->title), "%s", title != nullptr ? title : "");
    std::snprintf(state->device, sizeof(state->device), "%s", device != nullptr ? device : "");
}

// "SN30 PRO PLAYS ON IT. WHICH GAME?" (without a device: only the question).
static void question_text(const LinkChoiceWindowState* state, char* out, size_t out_size)
{
    const char* which = piccolo_text(state->strings, Str::link_choice_question);
    if (state->device[0] == '\0')
    {
        std::snprintf(out, out_size, "%s", which);
        return;
    }
    std::snprintf(out, out_size, "%s %s %s", state->device, piccolo_text(state->strings, Str::link_choice_plays_on), which);
}

// On a page: the question and the three answers as the page's big buttons.
static void draw_page(const LinkChoiceWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                      LinkChoiceWindowAction* action)
{
    const Localization* strings = state->strings;
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow window = {};
    window.id = "link_choice";
    window.title = state->title;
    window.modal = true;
    window.focus = true;
    bool closed = false;
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        char question[256] = {};
        question_text(state, question, sizeof(question));
        retro_ui_spacing();
        retro_ui_text_wrapped(question);
        RetroUiModalButton buttons[3] = {};
        buttons[0].id = "same";
        buttons[0].label = piccolo_text(strings, Str::link_choice_same);
        buttons[0].primary = true;
        buttons[1].id = "different";
        buttons[1].label = piccolo_text(strings, Str::link_choice_different);
        buttons[2].id = "cancel";
        buttons[2].label = piccolo_text(strings, Str::link_choice_cancel);
        int32_t pressed = retro_ui_modal_buttons(buttons, 3);
        if (pressed == 0)
        {
            action->choice = LinkChoice::same;
        }
        else if (pressed == 1)
        {
            action->choice = LinkChoice::different;
        }
        else if (pressed == 2)
        {
            action->choice = LinkChoice::cancel;
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        action->choice = LinkChoice::cancel;
    }
}

void link_choice_window_draw(const LinkChoiceWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                             LinkChoiceWindowAction* action)
{
    *action = {};
    if (retro_ui_page_mode())
    {
        draw_page(state, pixel_font, scale, action);
        return;
    }
    const Localization* strings = state->strings;
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);

    retro_ui_push_theme(pixel_font, scale);
    // 260 retro pixels wide (never wider than the window), as tall as its text.
    float width = 260.0f * block;
    width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    RetroUiWindow window = {};
    window.id = "link_choice";
    window.title = state->title;
    window.width = width;
    window.centered = true;
    window.focus = true;
    bool closed = false;
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        if (closed)
        {
            action->choice = LinkChoice::cancel;
        }
        char question[256] = {};
        question_text(state, question, sizeof(question));
        retro_ui_text_wrapped(question);
        retro_ui_spacing();
        if (retro_ui_button(piccolo_text(strings, Str::link_choice_same)))
        {
            action->choice = LinkChoice::same;
        }
        if (retro_ui_button(piccolo_text(strings, Str::link_choice_different)))
        {
            action->choice = LinkChoice::different;
        }
        if (retro_ui_button(piccolo_text(strings, Str::link_choice_cancel)))
        {
            action->choice = LinkChoice::cancel;
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

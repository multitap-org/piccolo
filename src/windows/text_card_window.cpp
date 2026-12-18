#include "text_card_window.h"

#include <cstring>
#include <string>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

void text_card_window_draw(const TextCardWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                           TextCardWindowAction* action)
{
    *action = {};
    const Localization* strings = state->strings;
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    if (state->qr != nullptr)
    {
        qr_view_set_text(state->qr, state->text);
    }

    retro_ui_push_theme(pixel_font, scale);
    float width = 300.0f * block;
    width = width < screen_width - 8.0f * block ? width : screen_width - 8.0f * block;
    RetroUiWindow window = {};
    window.id = "text_card";
    window.title = state->title;
    window.width = width;
    window.centered = true;
    window.closable = false;   // CLOSE (or back) is the way out
    window.focus = true;
    window.modal = true;
    if (retro_ui_window_begin(&window, scale, nullptr))
    {
        retro_ui_text_wrapped(piccolo_text(strings, Str::text_card_no_clipboard));
        // The whole text, selectable (a keyboard's own copy may still work).
        std::string text = state->text;
        RetroUiEditField field = {};
        field.read_only = true;
        retro_ui_edit_field("text", text.data(), text.size() + 1, &field);
        if (state->qr != nullptr && state->qr->ok)
        {
            retro_ui_spacing();
            qr_view_draw(state->qr);
        }
        retro_ui_spacing();
        bool pressed = false;
        if (retro_ui_page_mode())
        {
            RetroUiModalButton close = {};
            close.id = "close";
            close.label = piccolo_text(strings, Str::text_card_close);
            pressed = retro_ui_modal_buttons(&close, 1) == 0;
        }
        else
        {
            pressed = retro_ui_button(piccolo_text(strings, Str::text_card_close));
        }
        action->close = pressed;
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

bool text_card_window_apply(const TextCardWindowAction* action)
{
    return action->close;
}

#include "second_window.h"

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// The picture at its own size times this many retro pixels (a Game Boy's
// 160 x 144 is 160 x 144 retro pixels: a small window).
constexpr float SECOND_PICTURE_SCALE = 1.0f;
// The preview's fake picture: this many stripes.
constexpr uint32_t SECOND_FAKE_STRIPES = 8;

// ---------------------------------------------------------------------------
// State

void second_window_state(SecondWindowState* state, const Localization* strings, SecondWindowStatus status,
                         uint64_t texture, float u_max, float v_max, uint32_t width, uint32_t height)
{
    state->strings = strings;
    state->status = status;
    state->texture = texture;
    state->u_max = u_max;
    state->v_max = v_max;
    if (width > 0 && height > 0)
    {
        state->width = width;
        state->height = height;
    }
    state->fake_picture = false;
}

// ---------------------------------------------------------------------------
// Drawing

static void draw_picture(const SecondWindowState* state, float width, float height)
{
    retro_ui_canvas(width, height);
    retro_ui_canvas_rect(0.0f, 0.0f, width, height, 0xFF000000u);
    if (state->fake_picture)
    {
        float stripe = height / static_cast<float>(SECOND_FAKE_STRIPES);
        for (uint32_t i = 0; i < SECOND_FAKE_STRIPES; i++)
        {
            uint32_t shade = (i % 2u) == 0u ? 0xFF8BAC0Fu : 0xFF306230u;   // the Game Boy's greens
            retro_ui_canvas_rect(0.0f, stripe * static_cast<float>(i), width, stripe, shade);
        }
        return;
    }
    if (state->texture != 0)
    {
        retro_ui_canvas_image(state->texture, 0.0f, 0.0f, width, height, state->u_max, state->v_max, 0xFFFFFFFFu);
    }
}

void second_window_draw(const SecondWindow* window, const SecondWindowState* state, RetroUiFont* pixel_font,
                        int32_t scale, SecondWindowAction* action)
{
    *action = {};
    if (!window->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    float block = static_cast<float>(scale);
    float screen_width = 0.0f;
    float screen_height = 0.0f;
    ui_toolkit_screen_size(&screen_width, &screen_height);
    float picture_width = static_cast<float>(state->width) * SECOND_PICTURE_SCALE * block;
    float picture_height = static_cast<float>(state->height) * SECOND_PICTURE_SCALE * block;
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow second = {};
    second.id = "second_console";
    second.title = piccolo_text(strings, Str::second_title);
    // Opens at the bottom right corner, out of the way; movable.
    second.x = screen_width - picture_width - 24.0f * block;
    second.y = screen_height - picture_height - 40.0f * block;
    second.x = second.x > 0.0f ? second.x : 0.0f;
    second.y = second.y > 0.0f ? second.y : 0.0f;
    second.scrolls = false;
    second.no_help_bar = true;
    bool closed = false;
    if (retro_ui_window_begin(&second, scale, &closed))
    {
        action->closed = closed;
        if (state->status == SecondWindowStatus::failed)
        {
            retro_ui_text(piccolo_text(strings, Str::second_failed));
        }
        else
        {
            draw_picture(state, picture_width, picture_height);
            if (state->status == SecondWindowStatus::starting)
            {
                retro_ui_dim_text(piccolo_text(strings, Str::second_starting), nullptr);
            }
            else
            {
                retro_ui_dim_text(piccolo_text(strings, Str::second_port), nullptr);
            }
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

// ---------------------------------------------------------------------------
// Apply

void second_window_open(SecondWindow* window)
{
    window->open = true;
}

void second_window_apply(SecondWindow* window, const SecondWindowAction* action)
{
    if (action->closed)
    {
        window->open = false;
    }
}

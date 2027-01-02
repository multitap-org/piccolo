#include "load_core_window.h"

#include <cstdio>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

constexpr uint32_t CORES_SHOWN = 6;   // rows; more of them scroll

static void draw_cores(const LoadCoreWindowState* state, LoadCoreWindowAction* action)
{
    uint32_t count = static_cast<uint32_t>(state->cores->size());
    retro_ui_begin_list("cores", 0.0f, retro_ui_list_height(count < CORES_SHOWN ? count : CORES_SHOWN));
    for (uint32_t i = 0; i < count; i++)
    {
        const LibretroCoreInfo* info = &state->catalog->entries[(*state->cores)[i]].info;
        char label[LIBRETRO_INFO_TEXT_MAX * 2 + 8] = {};
        std::snprintf(label, sizeof(label), "%s %s", info->name, info->version);
        RetroUiClick click = retro_ui_list_item_click(i, label, static_cast<int32_t>(i) == state->selected);
        if (click != RetroUiClick::none)
        {
            action->selected = static_cast<int32_t>(i);
            action->load = click == RetroUiClick::twice;
        }
    }
    retro_ui_end_list();
}

void load_core_window_draw(const LoadCoreWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                           LoadCoreWindowAction* action)
{
    *action = {};
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow window = {};
    window.id = "load_core";
    window.title = piccolo_text(state->strings, Str::picker_core);
    window.width = ui_toolkit_window_width(260.0f, scale);
    window.centered = true;
    window.focus = true;
    window.modal = true;
    bool closed = false;
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        char text[1024] = {};
        std::snprintf(text, sizeof(text), piccolo_text(state->strings, Str::load_core_several), state->file.c_str());
        retro_ui_text_wrapped(text);
        draw_cores(state, action);
        retro_ui_spacing();
        RetroUiModalButton buttons[2] = {};
        buttons[0].id = "load";
        buttons[0].label = piccolo_text(state->strings, Str::picker_load);
        buttons[1].id = "cancel";
        buttons[1].label = piccolo_text(state->strings, Str::share_cancel);
        int32_t pressed = retro_ui_answer_buttons(buttons, 2);
        action->load = action->load || pressed == 0;
        action->cancel = pressed == 1;
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    action->cancel = action->cancel || closed;
}

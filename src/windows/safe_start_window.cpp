#include "safe_start_window.h"

#include <cstdio>
#include <string>
#include <vector>

#include <SDL3/SDL_log.h>

#include "core_options_store.h"
#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// ---------------------------------------------------------------------------
// State

void safe_start_window_state(SafeStartWindowState* state, const Localization* strings, const char* core,
                             bool options_changed)
{
    state->strings = strings;
    state->core = core;
    state->options_changed = options_changed;
}

// ---------------------------------------------------------------------------
// Drawing

void safe_start_window_draw(const SafeStartWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                            SafeStartWindowAction* action)
{
    *action = {};
    const Localization* strings = state->strings;

    retro_ui_push_theme(pixel_font, scale);
    // The theme's red twin, as SETTINGS ERROR's (settings_error_window.cpp).
    RetroUiPalette red;
    retro_ui_danger_palette(retro_ui_palette(), &red);
    retro_ui_push_palette(&red);
    // 300 retro pixels wide (never wider than the window), as tall as its text.
    float width = ui_toolkit_window_width(300.0f, scale);
    RetroUiWindow window = {};
    window.id = "safe_start";
    window.title = piccolo_text(strings, Str::safe_start_title);
    window.width = width;
    window.centered = true;
    window.focus = true;
    window.modal = true;
    bool closed = false;
    if (retro_ui_window_begin(&window, scale, &closed))
    {
        char crashed[512] = {};
        std::snprintf(crashed, sizeof(crashed), "%s %s", state->core, piccolo_text(strings, Str::safe_start_crashed));
        retro_ui_text_wrapped(crashed);
        if (state->options_changed)
        {
            retro_ui_text_wrapped(piccolo_text(strings, Str::safe_start_after_options));
        }
        retro_ui_text_wrapped(piccolo_text(strings, Str::safe_start_question));
        retro_ui_spacing();

        static const SafeStartChoice ANSWERS[4] = {SafeStartChoice::stored, SafeStartChoice::defaults,
                                                   SafeStartChoice::delete_stored, SafeStartChoice::cancel};
        RetroUiModalButton buttons[4] = {};
        buttons[0].id = "stored";
        buttons[0].label = piccolo_text(strings, Str::safe_start_stored);
        buttons[1].id = "defaults";
        buttons[1].label = piccolo_text(strings, Str::safe_start_defaults);
        buttons[1].help = piccolo_text(strings, Str::safe_start_defaults_help);
        buttons[2].id = "delete";
        buttons[2].label = piccolo_text(strings, Str::safe_start_delete);
        buttons[2].help = piccolo_text(strings, Str::safe_start_delete_help);
        buttons[3].id = "cancel";
        buttons[3].label = piccolo_text(strings, Str::safe_start_cancel);
        int32_t pressed = retro_ui_answer_buttons(buttons, 4);
        if (pressed >= 0)
        {
            action->choice = ANSWERS[pressed];
        }
    }
    retro_ui_window_end();
    retro_ui_pop_palette();
    retro_ui_pop_theme();
    if (closed)
    {
        action->choice = SafeStartChoice::cancel;
    }
}

// ---------------------------------------------------------------------------
// Apply

SafeStartResult safe_start_window_apply(const SafeStartWindowAction* action, CoreOptionsStore* store, const char* core)
{
    SafeStartResult result = {};
    SafeStartChoice answer = action->choice;
    if (answer == SafeStartChoice::delete_stored)
    {
        std::vector<std::string> sections;
        core_options_store_sections_of(store, core, &sections);
        for (size_t i = 0; i < sections.size(); i++)
        {
            core_options_store_remove_section(store, sections[i].c_str());
        }
        result.options_deleted = true;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Safe start: deleted the stored options of %s", core);
    }
    result.skip_stored_options_once = answer == SafeStartChoice::defaults;
    result.start = answer == SafeStartChoice::stored || answer == SafeStartChoice::defaults ||
                   answer == SafeStartChoice::delete_stored;
    result.closed = answer != SafeStartChoice::none;
    return result;
}

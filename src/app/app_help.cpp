// HELP in the app (app_help.h).

#include "app_help.h"

#include "app.h"

#include <cstdio>
#include <cstring>

#include "button_names.h"
#include "help_sections.h"
#include "help_window.h"
#include "input_bindings.h"
#include "piccolo_text.h"

#include "app_button_guide.h"
#include "app_menus.h"

// The arrows' names together: "ARROWS" where they are the arrows, "D-PAD"
// on it, else the four.
static void direction_names(const Localization* strings, const char names[4][BUTTON_GUIDE_NAME_MAX], char* out, size_t out_size)
{
    bool arrows = std::strcmp(names[0], "UP") == 0 && std::strcmp(names[1], "DOWN") == 0 && std::strcmp(names[2], "LEFT") == 0 &&
                  std::strcmp(names[3], "RIGHT") == 0;
    if (arrows)
    {
        std::snprintf(out, out_size, "%s", piccolo_text(strings, Str::help_key_arrows));
        return;
    }
    if (std::strncmp(names[0], "D-PAD", 5) == 0)
    {
        std::snprintf(out, out_size, "%s", "D-PAD");
        return;
    }
    size_t used = 0;
    out[0] = '\0';
    for (uint32_t i = 0; i < 4 && used < out_size; i++)
    {
        if (names[i][0] != '\0')
        {
            int written = std::snprintf(out + used, out_size - used, "%s%s", used > 0 ? " " : "", names[i]);
            used += written > 0 ? static_cast<size_t>(written) : 0;
        }
    }
}

// What is bound now, for HELP's tables and texts. The keyboard's hotkeys with
// the modifier they need during a game.
void app_help_keys(const App* app, HelpKeys* keys)
{
    keys->keyboard = !app->phone_ui || app->input_state.keyboard_there;
    for (uint32_t i = 0; i < INPUT_ACTION_COUNT; i++)
    {
        InputAction action = static_cast<InputAction>(i);
        HelpKeyNames* names = &keys->names[i];
        app_input_keyboard_keys(app, action, false, names->keyboard, sizeof(names->keyboard));
        app_input_gamepad_key_name(app, action, names->gamepad, sizeof(names->gamepad));
    }
    // The rows that stand for several keys.
    static const InputAction DIRECTIONS[4] = {InputAction::ui_up, InputAction::ui_down, InputAction::ui_left, InputAction::ui_right};
    char keyboard[4][BUTTON_GUIDE_NAME_MAX] = {};
    char gamepad[4][BUTTON_GUIDE_NAME_MAX] = {};
    for (uint32_t i = 0; i < 4; i++)
    {
        app_input_keyboard_key_name(app, DIRECTIONS[i], keyboard[i], sizeof(keyboard[i]));
        app_input_gamepad_key_name(app, DIRECTIONS[i], gamepad[i], sizeof(gamepad[i]));
    }
    HelpKeyNames* move = &keys->names[input_action_index(InputAction::ui_up)];
    direction_names(&app->strings, keyboard, move->keyboard, sizeof(move->keyboard));
    direction_names(&app->strings, gamepad, move->gamepad, sizeof(move->gamepad));
    char left[BUTTON_GUIDE_NAME_MAX] = {};
    char right[BUTTON_GUIDE_NAME_MAX] = {};
    HelpKeyNames* tabs = &keys->names[input_action_index(InputAction::ui_page_left)];
    app_input_keyboard_key_name(app, InputAction::ui_page_left, left, sizeof(left));
    app_input_keyboard_key_name(app, InputAction::ui_page_right, right, sizeof(right));
    button_names_pair(left, right, tabs->keyboard, sizeof(tabs->keyboard));
    app_input_gamepad_key_name(app, InputAction::ui_page_left, left, sizeof(left));
    app_input_gamepad_key_name(app, InputAction::ui_page_right, right, sizeof(right));
    button_names_pair(left, right, tabs->gamepad, sizeof(tabs->gamepad));
}

// The window's state (nothing while it is closed).
void app_help_view(const App* app, HelpWindowState* state)
{
    if (!app->debug.help_window.open)
    {
        return;
    }
    state->strings = &app->strings;
    app_help_keys(app, &state->keys);
    for (uint32_t i = 0; i <= static_cast<uint32_t>(MenuAction::separator); i++)
    {
        state->usable[i] = menu_action_usable(app, static_cast<MenuAction>(i));
    }
}

void app_help_apply(App* app, const HelpWindowAction* action)
{
    help_window_apply(&app->debug.help_window, action);
    if (action->pressed != MenuAction::none)
    {
        handle_menu_action(app, action->pressed);   // over HELP: closing it comes back here
    }
}

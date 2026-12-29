#include "join_window.h"

#include <cmath>
#include <cstdio>

#include "piccolo_text.h"
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// ---------------------------------------------------------------------------
// Drawing

// The core line's words and help, for the check on this device.
static Str core_line(LinkJoinCore core)
{
    switch (core)
    {
    case LinkJoinCore::same_build:
        return Str::join_core_same;
    case LinkJoinCore::unverified:
        return Str::join_core_unverified;
    case LinkJoinCore::other_version:
        return Str::join_core_other_version;
    case LinkJoinCore::other_build:
        return Str::join_core_other_build;
    case LinkJoinCore::missing:
    case LinkJoinCore::unknown:
        break;
    }
    return Str::join_core_missing;
}

static Str core_help(LinkJoinCore core)
{
    switch (core)
    {
    case LinkJoinCore::same_build:
        return Str::join_core_same_help;
    case LinkJoinCore::unverified:
        return Str::join_core_unverified_help;
    case LinkJoinCore::other_version:
        return Str::join_core_other_version_help;
    case LinkJoinCore::other_build:
        return Str::join_core_other_build_help;
    case LinkJoinCore::missing:
    case LinkJoinCore::unknown:
        break;
    }
    return Str::join_core_missing_help;
}

// ROOM, CORE and GAME: what the room said, the check here, the game picked.
static void draw_room(const JoinWindowState* state, JoinWindowAction* action)
{
    const Localization* strings = state->strings;
    float column = std::floor(retro_ui_font_size() * 8.0f);
    char help[256] = {};
    retro_ui_dim_text(piccolo_text(strings, Str::join_room), nullptr);
    retro_ui_same_line_at(column);
    retro_ui_text_format("%s %s", state->core_name, state->core_version);
    std::snprintf(help, sizeof(help), piccolo_text(strings, state->rollback ? Str::join_room_rollback_help : Str::join_room_help), static_cast<int>(state->seat + 1u));
    retro_ui_item_tooltip(help);

    retro_ui_separator_text(piccolo_text(strings, Str::join_core));
    char line[256] = {};
    std::snprintf(line, sizeof(line), piccolo_text(strings, core_line(state->core)), state->core_name);
    if (link_join_core_usable(state->core))
    {
        retro_ui_text_wrapped(line);
    }
    else
    {
        retro_ui_dim_text_wrapped_at(line, 0.0f);
    }
    std::snprintf(help, sizeof(help), piccolo_text(strings, core_help(state->core)), state->core_version);
    retro_ui_item_tooltip(help);

    retro_ui_separator_text(piccolo_text(strings, Str::join_game));
    const char* game = state->game[0] != '\0' ? state->game : piccolo_text(strings, Str::join_no_game);
    if (state->host_game[0] != '\0')
    {
        std::snprintf(line, sizeof(line), piccolo_text(strings, Str::join_host_game), state->host_game);
        retro_ui_text_wrapped(line);
    }
    Str pick_help = state->rollback ? Str::join_pick_rollback_help : Str::join_pick_help;
    float pick_width = retro_ui_button_width(piccolo_text(strings, Str::join_pick));
    if (state->game[0] != '\0')
    {
        retro_ui_label(game);
    }
    else
    {
        retro_ui_dim_text(game, nullptr);
    }
    retro_ui_same_line_at(retro_ui_right_edge() - pick_width);
    retro_ui_begin_disabled(!state->may_pick);
    if (retro_ui_button(piccolo_text(strings, Str::join_pick)))
    {
        action->press = JoinWindowPress::pick_game;
    }
    retro_ui_disabled_item_tooltip(piccolo_text(strings, state->may_pick ? pick_help : Str::join_pick_blocked));
    retro_ui_end_disabled();
}

void join_window_draw(JoinWindow* window, const JoinWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                      JoinWindowAction* action)
{
    *action = {};
    if (!window->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    retro_ui_push_theme(pixel_font, scale);
    RetroUiWindow frame = {};
    frame.id = "join";
    frame.title = piccolo_text(strings, Str::join_title);
    frame.width = std::floor(ui_toolkit_window_width(300.0f, scale));
    frame.centered_on_open = true;
    frame.focus_on_open = true;
    frame.scrolls = false;
    bool closed = false;
    if (retro_ui_window_begin(&frame, scale, &closed))
    {
        bool connecting = state->step == LinkJoinStep::connecting || state->step == LinkJoinStep::waiting_room;
        if (connecting)
        {
            retro_ui_dim_text(piccolo_text(strings, state->asking ? Str::join_asking : Str::join_connecting), nullptr);
        }
        else
        {
            draw_room(state, action);
        }
        retro_ui_spacing();
        RetroUiRowButton buttons[2];
        buttons[0].id = "join_join";
        buttons[0].label = piccolo_text(strings, Str::join_join);
        buttons[0].enabled = state->may_join;
        if (!connecting)   // (nothing to pick before the room is known)
        {
            Str blocked = state->may_pick ? Str::join_join_blocked : Str::join_pick_blocked;   // the core comes before the game
            buttons[0].help = piccolo_text(strings, state->may_join ? Str::join_join_help : blocked);
        }
        buttons[1].id = "join_cancel";
        buttons[1].label = piccolo_text(strings, Str::join_cancel);
        buttons[1].help = piccolo_text(strings, Str::join_cancel_help);
        int32_t pressed = retro_ui_equal_buttons(buttons, 2, 0.0f);
        if (pressed == 0)
        {
            action->press = JoinWindowPress::join;
        }
        else if (pressed == 1)
        {
            action->press = JoinWindowPress::cancel;
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
    if (closed)
    {
        action->press = JoinWindowPress::cancel;
    }
}

#include "help_window.h"

#include <cstdio>

#include "key_text.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // the hold ring, ◀
#include "retro_ui.h"
#include "retro_ui_controls.h"
#include "ui_toolkit.h"

// Retro pixels (the mockup's).
constexpr float WIDTH = 540.0f;
constexpr float HEIGHT = 310.0f;
constexpr float LIST_WIDTH = 136.0f;
constexpr float TERM_WIDTH = 96.0f;        // THE SCREEN's names
constexpr float KEYBOARD_WIDTH = 128.0f;   // the tables' columns
constexpr float GAMEPAD_WIDTH = 124.0f;
constexpr double RING_SECONDS = 1.4;       // the ring's turn, as if somebody held the button

// ---------------------------------------------------------------------------
// A section's text

// A key's chip in its column, or "--".
static void draw_key(const char* name, float x)
{
    retro_ui_same_line_at(x);
    if (name[0] == '\0')
    {
        retro_ui_key_text(nullptr, "--", retro_ui_palette()->text_disabled, false);
        return;
    }
    char marked[sizeof(HelpKeyNames::keyboard) + 2] = {};
    key_text_mark(marked, sizeof(marked), name);
    retro_ui_key_text(nullptr, marked, retro_ui_palette()->text, false);
}

static void draw_key_table(const HelpWindowState* state, const InputAction* actions, uint32_t count, float block)
{
    const Localization* strings = state->strings;
    float left = retro_ui_cursor_x();
    float right = left + retro_ui_width_left();
    float gamepad_x = right - GAMEPAD_WIDTH * block;
    float keyboard_x = gamepad_x - KEYBOARD_WIDTH * block;
    retro_ui_dim_text(piccolo_text(strings, Str::input_column_action), nullptr);
    if (state->keys.keyboard)
    {
        retro_ui_same_line_at(keyboard_x);
        retro_ui_dim_text(piccolo_text(strings, Str::help_column_keyboard), nullptr);
    }
    retro_ui_same_line_at(gamepad_x);
    retro_ui_dim_text(piccolo_text(strings, Str::input_column_pad), nullptr);
    for (uint32_t i = 0; i < count; i++)
    {
        const HelpKeyNames* names = &state->keys.names[static_cast<uint32_t>(actions[i])];
        if (!state->keys.keyboard && names->gamepad[0] == '\0')
        {
            continue;   // a phone: only what its gamepad does
        }
        char id[32] = {};
        std::snprintf(id, sizeof(id), "##row%u", i);
        retro_ui_key_text(id, help_key_label(strings, actions[i]), retro_ui_palette()->text, true);
        if (state->keys.keyboard)
        {
            draw_key(names->keyboard, keyboard_x);
        }
        draw_key(names->gamepad, gamepad_x);
    }
}

static void draw_part(const HelpWindowState* state, const HelpPart* part, uint32_t index, float block, HelpWindowAction* action)
{
    const Localization* strings = state->strings;
    char id[32] = {};
    std::snprintf(id, sizeof(id), "##part%u", index);
    char text[512] = {};
    uint32_t rows = 0;
    const InputAction* actions = nullptr;
    switch (part->type)
    {
    case HelpPartType::heading:
        if (index > 0)
        {
            retro_ui_spacing();
        }
        retro_ui_text_colored(retro_ui_section_color(), piccolo_text(strings, part->text));
        break;
    case HelpPartType::text:
        help_part_text(strings, &state->keys, part, true, text, sizeof(text));
        retro_ui_key_text(id, text, retro_ui_palette()->text, true);
        break;
    case HelpPartType::ring_text:
    {
        char ring[4] = {};
        double turns = retro_ui_seconds() / RING_SECONDS;
        pixel_font_imgui_hold_ring(static_cast<float>(turns - static_cast<double>(static_cast<int64_t>(turns))), ring);
        std::snprintf(text, sizeof(text), "%s %s", ring, piccolo_text(strings, part->text));
        retro_ui_key_text(id, text, retro_ui_palette()->text, true);
        break;
    }
    case HelpPartType::term:
    {
        float left = retro_ui_cursor_x();
        retro_ui_key_text(nullptr, piccolo_text(strings, part->text), retro_ui_section_color(), false);
        retro_ui_same_line_at(left + TERM_WIDTH * block);
        retro_ui_key_text(id, piccolo_text(strings, part->more), retro_ui_palette()->text, true);
        break;
    }
    case HelpPartType::hotkeys:
        actions = help_hotkeys(&rows);
        draw_key_table(state, actions, rows, block);
        break;
    case HelpPartType::menu_keys:
        actions = help_menu_keys(&rows);
        draw_key_table(state, actions, rows, block);
        break;
    case HelpPartType::action:
        retro_ui_begin_disabled(!state->usable[static_cast<uint32_t>(part->action)]);
        if (retro_ui_id_button(id, piccolo_text(strings, part->text)))
        {
            action->pressed = part->action;
        }
        retro_ui_end_disabled();
        break;
    }
}

static void draw_section(const HelpWindow* window, const HelpWindowState* state, float block, HelpWindowAction* action)
{
    uint32_t count = 0;
    const HelpPart* parts = help_section_parts(window->section, &count);
    for (uint32_t i = 0; i < count; i++)
    {
        draw_part(state, &parts[i], i, block, action);
    }
}

// ---------------------------------------------------------------------------
// The window

// The sections. A pointer or the keys: beside the text, which follows the
// focus; a page: the one pressed takes the list's place.
static void draw_list(HelpWindow* window, const HelpWindowState* state, bool page, HelpWindowAction* action)
{
    for (uint32_t i = 0; i < HELP_SECTION_COUNT; i++)
    {
        HelpSection section = static_cast<HelpSection>(i);
        bool selected = section == window->section;
        if (window->opening && selected)
        {
            retro_ui_focus_next();
            window->opening = false;
        }
        const char* name = piccolo_text(state->strings, help_section_name(section));
        bool pressed = page ? retro_ui_list_item_tall(i, name, false, PIXEL_FONT_UTF8_ARROW_RIGHT, false, retro_ui_line_height())
                            : retro_ui_list_item(i, name, selected, nullptr);
        if (pressed || (!page && !selected && retro_ui_item_focused()))
        {
            action->chosen = true;
            action->section = section;
        }
    }
}

void help_window_draw(HelpWindow* window, const HelpWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                      HelpWindowAction* action)
{
    *action = HelpWindowAction{};
    if (!window->open)
    {
        return;
    }
    const Localization* strings = state->strings;
    retro_ui_push_theme(pixel_font, scale);
    float block = static_cast<float>(scale);
    bool page = retro_ui_page_mode();
    RetroUiWindow help = {};
    help.id = "help";
    help.title = piccolo_text(strings, page && window->reading ? help_section_name(window->section) : Str::help_title);
    help.width = static_cast<float>(static_cast<int>(ui_toolkit_window_width(WIDTH, scale)));
    help.height = static_cast<float>(static_cast<int>(ui_toolkit_window_height(HEIGHT, scale)));
    help.centered_on_open = true;
    help.focus_on_open = true;
    help.scrolls = page;
    help.no_help_bar = true;
    if (retro_ui_window_begin(&help, scale, &action->closed))
    {
        if (page && window->reading)
        {
            char back[128] = {};
            std::snprintf(back, sizeof(back), "%s %s", PIXEL_FONT_UTF8_ARROW_LEFT, piccolo_text(strings, Str::help_sections));
            action->list = retro_ui_id_button("##sections", back);
            draw_section(window, state, block, action);
        }
        else if (page)
        {
            draw_list(window, state, true, action);
        }
        else
        {
            retro_ui_begin_list("sections", LIST_WIDTH * block, retro_ui_height_left());
            draw_list(window, state, false, action);
            retro_ui_end_list();
            retro_ui_same_line();
            retro_ui_push_index(static_cast<uint32_t>(window->section));   // (each section keeps where it was)
            if (retro_ui_begin_scroll_area("text", 0.0f, retro_ui_height_left()))
            {
                draw_section(window, state, block, action);
            }
            retro_ui_end_scroll_area();
            retro_ui_pop_id();
        }
    }
    retro_ui_window_end();
    retro_ui_pop_theme();
}

// ---------------------------------------------------------------------------
// Apply

void help_window_open(HelpWindow* window)
{
    *window = HelpWindow{};
    window->open = true;
    window->opening = true;
}

bool help_window_back(HelpWindow* window)
{
    bool was = window->reading;
    window->reading = false;
    window->opening = was;   // the focus on the section it came from
    return was;
}

void help_window_apply(HelpWindow* window, const HelpWindowAction* action)
{
    if (action->chosen)
    {
        window->section = action->section;
        window->reading = true;   // (beside the list there is nothing to change)
    }
    if (action->list)
    {
        help_window_back(window);
    }
    if (action->closed)
    {
        window->open = false;
    }
}

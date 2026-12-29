#include "help_sections.h"

#include <cstdio>

#include "input_window.h"   // input_window_action_name
#include "key_text.h"

// ---------------------------------------------------------------------------
// What each section says

static constexpr HelpPart heading(Str text)
{
    HelpPart part;
    part.type = HelpPartType::heading;
    part.text = text;
    return part;
}

static constexpr HelpPart text(Str words)
{
    HelpPart part;
    part.text = words;
    return part;
}

static constexpr HelpPart keyed_text(Str words, Str more, InputAction key)
{
    HelpPart part;
    part.text = words;
    part.more = more;
    part.key = key;
    return part;
}

static constexpr HelpPart term(Str name, Str what)
{
    HelpPart part;
    part.type = HelpPartType::term;
    part.text = name;
    part.more = what;
    return part;
}

static constexpr HelpPart button(Str label, MenuAction action)
{
    HelpPart part;
    part.type = HelpPartType::action;
    part.text = label;
    part.action = action;
    return part;
}

static constexpr HelpPart only(HelpPartType type)
{
    HelpPart part;
    part.type = type;
    return part;
}

static constexpr HelpPart ring_text(Str words)
{
    HelpPart part;
    part.type = HelpPartType::ring_text;
    part.text = words;
    return part;
}

static constexpr HelpPart in_the_app(HelpPart part)
{
    part.app_only = true;
    return part;
}

static constexpr HelpPart START[] = {
    heading(Str::help_install_title),
    text(Str::help_install),
    button(Str::help_open_cores, MenuAction::cores),
    heading(Str::help_load_title),
    text(Str::help_load),
    button(Str::help_open_load, MenuAction::load_game),
    heading(Str::help_join_title),
    text(Str::help_join),
    in_the_app(heading(Str::help_tour_title)),
    in_the_app(text(Str::help_tour)),
    in_the_app(button(Str::help_tour_again, MenuAction::tour)),
};

static constexpr HelpPart SCREEN[] = {
    term(Str::help_menu_bar_name, Str::help_menu_bar),
    term(Str::help_tabs_name, Str::help_tabs),
    term(Str::help_guide_name, Str::help_guide),
    term(Str::help_cards_name, Str::help_cards),
    term(Str::help_lines_name, Str::help_lines),
};

static constexpr HelpPart HOTKEYS[] = {
    keyed_text(Str::help_hotkeys, Str::help_hotkeys_pad, InputAction::hotkey_enable),
    only(HelpPartType::hotkeys),
    text(Str::help_fast_forward),
    button(Str::help_change_hotkeys, MenuAction::input_hotkeys),
};

static constexpr HelpPart MENU_KEYS[] = {
    text(Str::help_menu_keys),
    only(HelpPartType::menu_keys),
    heading(Str::help_hold_title),
    ring_text(Str::help_hold),
    button(Str::help_change_menu_keys, MenuAction::input_interface),
};

static constexpr HelpPart PLAYERS[] = {
    text(Str::help_players),
    heading(Str::help_move_title),
    text(Str::help_move),
    button(Str::help_open_ports, MenuAction::port_manager),
    heading(Str::help_buttons_title),
    text(Str::help_buttons),
    heading(Str::help_map_title),
    text(Str::help_map),
};

static constexpr HelpPart SAVING[] = {
    heading(Str::help_states_title),
    text(Str::help_states),
    heading(Str::help_undo_title),
    text(Str::help_undo),
    heading(Str::help_saves_title),
    text(Str::help_saves),
    heading(Str::help_continue_title),
    text(Str::help_continue),
    button(Str::help_open_general, MenuAction::general),
};

static constexpr HelpPart TOUCH[] = {
    text(Str::help_touch),
    heading(Str::help_squares_title),
    text(Str::help_squares),
    heading(Str::help_layout_title),
    text(Str::help_layout),
    button(Str::help_open_overlay, MenuAction::edit_layout),
};

static constexpr HelpPart DEVICES[] = {
    heading(Str::help_pair_title),
    text(Str::help_pair),
    button(Str::help_open_pair, MenuAction::pair),
    heading(Str::help_remote_title),
    text(Str::help_remote),
    button(Str::help_open_remote, MenuAction::guests),
    heading(Str::help_devices_title),
    text(Str::help_devices),
};

static constexpr HelpPart PROBLEMS[] = {
    heading(Str::help_no_core_title),
    text(Str::help_no_core),
    heading(Str::help_no_controls_title),
    text(Str::help_no_controls),
    heading(Str::help_no_hotkeys_title),
    keyed_text(Str::help_no_hotkeys, Str::help_no_hotkeys_key, InputAction::hotkey_game_focus),
    heading(Str::help_mouse_title),
    keyed_text(Str::help_mouse, Str::help_mouse_key, InputAction::hotkey_grab_mouse),
    heading(Str::help_no_sound_title),
    text(Str::help_no_sound),
    button(Str::help_open_sound, MenuAction::sound),
};

struct Section
{
    Str             name;
    const HelpPart* parts;
    uint32_t        count;
};

static const Section SECTIONS[HELP_SECTION_COUNT] = {
    {Str::help_section_start, START, static_cast<uint32_t>(sizeof(START) / sizeof(START[0]))},
    {Str::help_section_screen, SCREEN, static_cast<uint32_t>(sizeof(SCREEN) / sizeof(SCREEN[0]))},
    {Str::help_section_hotkeys, HOTKEYS, static_cast<uint32_t>(sizeof(HOTKEYS) / sizeof(HOTKEYS[0]))},
    {Str::help_section_menu_keys, MENU_KEYS, static_cast<uint32_t>(sizeof(MENU_KEYS) / sizeof(MENU_KEYS[0]))},
    {Str::help_section_players, PLAYERS, static_cast<uint32_t>(sizeof(PLAYERS) / sizeof(PLAYERS[0]))},
    {Str::help_section_saving, SAVING, static_cast<uint32_t>(sizeof(SAVING) / sizeof(SAVING[0]))},
    {Str::help_section_touch, TOUCH, static_cast<uint32_t>(sizeof(TOUCH) / sizeof(TOUCH[0]))},
    {Str::help_section_devices, DEVICES, static_cast<uint32_t>(sizeof(DEVICES) / sizeof(DEVICES[0]))},
    {Str::help_section_problems, PROBLEMS, static_cast<uint32_t>(sizeof(PROBLEMS) / sizeof(PROBLEMS[0]))},
};

Str help_section_name(HelpSection section)
{
    return SECTIONS[static_cast<uint32_t>(section)].name;
}

const HelpPart* help_section_parts(HelpSection section, uint32_t* count)
{
    const Section* whole = &SECTIONS[static_cast<uint32_t>(section)];
    *count = whole->count;
    return whole->parts;
}

// ---------------------------------------------------------------------------
// The keys

static const InputAction HOTKEY_ROWS[] = {
    InputAction::hotkey_menu,           InputAction::hotkey_save_state,    InputAction::hotkey_load_state,
    InputAction::hotkey_slots,          InputAction::hotkey_slot_previous, InputAction::hotkey_slot_next,
    InputAction::hotkey_pause,          InputAction::hotkey_fast_forward,  InputAction::hotkey_rewind,
    InputAction::hotkey_slow_motion,    InputAction::hotkey_ports,         InputAction::hotkey_screen_manager,
    InputAction::hotkey_screenshot,     InputAction::hotkey_dvr,           InputAction::hotkey_statistics,
    InputAction::hotkey_fullscreen,     InputAction::hotkey_help,
};

static const InputAction MENU_KEY_ROWS[] = {
    InputAction::ui_up,        InputAction::ui_accept, InputAction::ui_back, InputAction::ui_page_left,
    InputAction::ui_alternate, InputAction::ui_reset,
};

const InputAction* help_hotkeys(uint32_t* count)
{
    *count = static_cast<uint32_t>(sizeof(HOTKEY_ROWS) / sizeof(HOTKEY_ROWS[0]));
    return HOTKEY_ROWS;
}

const InputAction* help_menu_keys(uint32_t* count)
{
    *count = static_cast<uint32_t>(sizeof(MENU_KEY_ROWS) / sizeof(MENU_KEY_ROWS[0]));
    return MENU_KEY_ROWS;
}

const char* help_key_label(const Localization* strings, InputAction action)
{
    switch (action)
    {
    case InputAction::ui_up:
        return piccolo_text(strings, Str::help_key_move);
    case InputAction::ui_page_left:
        return piccolo_text(strings, Str::help_key_tab);
    case InputAction::ui_reset:
        return piccolo_text(strings, Str::help_key_reset);
    default:
        return input_window_action_name(strings, action);
    }
}

void help_part_text(const Localization* strings, const HelpKeys* keys, const HelpPart* part, bool marks, char* out, size_t out_size)
{
    std::snprintf(out, out_size, "%s", piccolo_text(strings, part->text));
    if (part->key == InputAction::count)
    {
        return;
    }
    const HelpKeyNames* names = &keys->names[static_cast<uint32_t>(part->key)];
    bool pad = part->key == InputAction::hotkey_enable;   // (the keyboard's hotkeys don't need it)
    const char* name = pad ? names->gamepad : names->keyboard;
    if (name[0] == '\0')
    {
        return;
    }
    char key[sizeof(names->keyboard) + 2] = {};
    std::snprintf(key, sizeof(key), "%s", name);
    if (marks)
    {
        key_text_mark(key, sizeof(key), name);
    }
    char more[256] = {};
    std::snprintf(more, sizeof(more), piccolo_text(strings, part->more), key);
    std::snprintf(out, out_size, "%s %s", piccolo_text(strings, part->text), more);
}

#pragma once

// HELP's texts as data (Andrés, 2026-12-28): its sections and what each one
// says, for the window (help_window.h) and the browser's page (web_system.h).
// No GUI here.

#include <cstddef>
#include <cstdint>

#include "button_guide.h"   // BUTTON_GUIDE_NAME_MAX
#include "input_bindings.h"
#include "localization.h"
#include "menus.h"
#include "piccolo_text.h"

enum class HelpSection
{
    start,
    screen,
    hotkeys,
    menu_keys,
    players,
    saving,
    touch,
    devices,
    problems,
    count,
};

constexpr uint32_t HELP_SECTION_COUNT = static_cast<uint32_t>(HelpSection::count);

enum class HelpPartType
{
    heading,
    text,        // and `more`, which names `key`: only while something is bound to it
    ring_text,   // a text about the hold ring, which goes before it
    term,        // a thing on the screen, and `more`: what it is
    hotkeys,     // the table of help_hotkeys
    menu_keys,   // the table of help_menu_keys
    action,      // a button that does `action`
};

struct HelpPart
{
    HelpPartType type = HelpPartType::text;
    Str          text = Str::count;
    Str          more = Str::count;
    InputAction  key = InputAction::count;
    MenuAction   action = MenuAction::none;
    bool         app_only = false;   // not in the browser: there is no tour there
};

// What is bound now, as the keyboard and the gamepad call it ("": nothing).
// ui_up is the four arrows, ui_page_left both page keys.
struct HelpKeyNames
{
    char keyboard[2 * BUTTON_GUIDE_NAME_MAX] = {};
    char gamepad[2 * BUTTON_GUIDE_NAME_MAX] = {};
};

struct HelpKeys
{
    bool         keyboard = true;   // there is one: its column shows
    HelpKeyNames names[INPUT_ACTION_COUNT];
};

Str help_section_name(HelpSection section);
const HelpPart* help_section_parts(HelpSection section, uint32_t* count);

// The tables' rows.
const InputAction* help_hotkeys(uint32_t* count);
const InputAction* help_menu_keys(uint32_t* count);
// A row's name.
const char* help_key_label(const Localization* strings, InputAction action);

// A text whole, with the key it names. `marks`: as a chip (key_text.h).
void help_part_text(const Localization* strings, const HelpKeys* keys, const HelpPart* part, bool marks, char* out, size_t out_size);

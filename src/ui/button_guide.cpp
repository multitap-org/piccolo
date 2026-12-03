// The button guide's items (button_guide.h).

#include "button_guide.h"

#include <cstdio>
#include <cstring>

void button_guide_follow(ButtonGuide* guide, const ButtonGuideUse* use)
{
    if (use->gamepad >= 0)
    {
        guide->driver = ButtonGuideDriver::gamepad;
        guide->gamepad = use->gamepad;
        return;
    }
    if (use->keyboard)
    {
        guide->driver = ButtonGuideDriver::keyboard;
        return;
    }
    if (use->mouse)
    {
        guide->driver = ButtonGuideDriver::mouse;
        return;
    }
    bool gone = guide->driver == ButtonGuideDriver::gamepad && !use->gamepad_ok;
    if (guide->driver == ButtonGuideDriver::none || gone)
    {
        // Nobody used anything yet, or that pad left port 1: another pad
        // there, else the keyboard, which always can.
        guide->gamepad = use->gamepad_there;
        if (use->gamepad_there >= 0)
        {
            guide->driver = ButtonGuideDriver::gamepad;
        }
        else if (gone)
        {
            guide->driver = ButtonGuideDriver::keyboard;
        }
    }
}

bool button_guide_there(bool phone_ui, bool gamepad, bool keyboard)
{
    return !phone_ui || gamepad || keyboard;
}

bool button_guide_play(uint64_t now_ms, uint64_t last_input_ms, bool game_running, bool control_there)
{
    return control_there && !game_running && now_ms >= last_input_ms + BUTTON_GUIDE_PLAY_MS;
}

void button_guide_short_key(char* name, size_t size)
{
    static const char* const LONG_NAMES[4] = {"RETURN", "ESCAPE", "PAGEUP", "PAGEDOWN"};
    static const char* const SHORT_NAMES[4] = {"ENTER", "ESC", "PG UP", "PG DN"};
    for (size_t i = 0; i < 4; i++)
    {
        if (std::strcmp(name, LONG_NAMES[i]) == 0)
        {
            std::snprintf(name, size, "%s", SHORT_NAMES[i]);
            return;
        }
    }
}

static void add_glyph(ButtonGuideItem* items, uint32_t* count, ButtonGuideGlyph glyph, ButtonGuideWord word)
{
    ButtonGuideItem item;
    item.glyph = glyph;
    item.word = word;
    items[*count] = item;
    (*count)++;
}

// Nothing when the control has no button.
static void add_key(ButtonGuideItem* items, uint32_t* count, const char* key, ButtonGuideWord word, bool hold)
{
    if (key[0] == '\0')
    {
        return;
    }
    ButtonGuideItem item;
    item.keys[0] = key;
    item.key_count = 1;
    item.word = word;
    item.hold = hold;
    items[*count] = item;
    (*count)++;
}

static void add_pages(ButtonGuideItem* items, uint32_t* count, const ButtonGuideNames* names)
{
    if (names->page_left[0] == '\0' || names->page_right[0] == '\0')
    {
        return;
    }
    ButtonGuideItem item;
    item.keys[0] = names->page_left;
    item.keys[1] = names->page_right;
    item.key_count = 2;
    item.word = ButtonGuideWord::tabs;
    item.extra = true;
    items[*count] = item;
    (*count)++;
}

uint32_t button_guide_items(ButtonGuideDriver driver, const ButtonGuideNames* names, ButtonGuidePlace place,
                            ButtonGuideItem* items)
{
    uint32_t count = 0;
    if (driver == ButtonGuideDriver::none)
    {
        return 0;
    }
    if (driver == ButtonGuideDriver::mouse)
    {
        add_glyph(items, &count, ButtonGuideGlyph::mouse_left, ButtonGuideWord::select);
        add_glyph(items, &count, ButtonGuideGlyph::mouse_wheel, ButtonGuideWord::scroll);
        return count;
    }
    // The keyboard's back acts at once; a gamepad's closes a window only when held.
    bool held = driver == ButtonGuideDriver::gamepad;
    switch (place)
    {
    case ButtonGuidePlace::list_open:
        add_key(items, &count, names->accept, ButtonGuideWord::pick, false);
        add_key(items, &count, names->back, ButtonGuideWord::close_list, false);
        break;
    case ButtonGuidePlace::window:
        add_key(items, &count, names->accept, ButtonGuideWord::ok, false);
        if (held)
        {
            add_key(items, &count, names->back, ButtonGuideWord::back, false);
        }
        add_key(items, &count, names->back, ButtonGuideWord::close, held);
        add_pages(items, &count, names);
        break;
    case ButtonGuidePlace::quick_menu:
        add_key(items, &count, names->accept, ButtonGuideWord::ok, false);
        add_pages(items, &count, names);
        add_key(items, &count, names->back, ButtonGuideWord::game, held);
        break;
    case ButtonGuidePlace::phone_menu:
        add_key(items, &count, names->accept, ButtonGuideWord::ok, false);
        add_key(items, &count, names->back, ButtonGuideWord::back, held);
        break;
    case ButtonGuidePlace::menu_bar:
        add_key(items, &count, names->accept, ButtonGuideWord::open, false);
        break;
    case ButtonGuidePlace::menu_bar_game:
        add_key(items, &count, names->accept, ButtonGuideWord::open, false);
        add_key(items, &count, names->back, ButtonGuideWord::game, held);
        break;
    }
    return count;
}

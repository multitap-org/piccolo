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
        // Nobody used anything yet, or that pad left GUI: another pad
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

ButtonGuideHint button_guide_hint(uint64_t now_ms, uint64_t last_input_ms, bool game_running, bool menu_bar, bool control_there,
                                  bool nobody_joined, bool pad_waiting)
{
    if (!game_running)
    {
        return pad_waiting ? ButtonGuideHint::play : ButtonGuideHint::none;
    }
    bool waited = nobody_joined || now_ms >= last_input_ms + BUTTON_GUIDE_PLAY_MS;
    if (!control_there || !waited)
    {
        return ButtonGuideHint::none;
    }
    return menu_bar ? ButtonGuideHint::resume : ButtonGuideHint::none;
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

// A line longer than BUTTON_GUIDE_ITEMS_MAX loses its last ones (raise it).
static void add_item(ButtonGuideItem* items, uint32_t* count, const ButtonGuideItem* item)
{
    if (*count < BUTTON_GUIDE_ITEMS_MAX)
    {
        items[*count] = *item;
        (*count)++;
    }
}

static void add_glyph(ButtonGuideItem* items, uint32_t* count, ButtonGuideGlyph glyph, ButtonGuideWord word)
{
    ButtonGuideItem item;
    item.glyph = glyph;
    item.word = word;
    add_item(items, count, &item);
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
    add_item(items, count, &item);
}

static void add_pages(ButtonGuideItem* items, uint32_t* count, const ButtonGuideNames* names, ButtonGuideWord word)
{
    if (names->page_left[0] == '\0' || names->page_right[0] == '\0')
    {
        return;
    }
    ButtonGuideItem item;
    item.keys[0] = names->page_left;
    item.keys[1] = names->page_right;
    item.key_count = 2;
    item.word = word;
    item.extra = true;
    add_item(items, count, &item);
}

uint32_t button_guide_items(ButtonGuideDriver driver, const ButtonGuideNames* names, ButtonGuidePlace place,
                            const ButtonGuideFacts* facts, ButtonGuideItem* items)
{
    uint32_t count = 0;
    if (driver == ButtonGuideDriver::none)
    {
        return 0;
    }
    bool sheet = place == ButtonGuidePlace::ports || place == ButtonGuidePlace::screen_manager || place == ButtonGuidePlace::slots ||
                 place == ButtonGuidePlace::save_file;
    if (driver == ButtonGuideDriver::mouse && sheet)
    {
        return 0;   // a finger or the mouse: the note says where to tap (r2a046)
    }
    if (driver == ButtonGuideDriver::mouse)
    {
        add_glyph(items, &count, ButtonGuideGlyph::mouse_left, ButtonGuideWord::select);
        add_glyph(items, &count, ButtonGuideGlyph::mouse_wheel, ButtonGuideWord::scroll);
        return count;
    }
    // The keyboard's back does one thing at once: up a page, or it closes. A
    // gamepad's tap only goes up a page, held it closes (ui_mode.h).
    bool held = driver == ButtonGuideDriver::gamepad;
    switch (place)
    {
    case ButtonGuidePlace::list_open:
        add_key(items, &count, names->accept, ButtonGuideWord::pick, false);
        add_key(items, &count, names->back, ButtonGuideWord::close_list, false);
        break;
    case ButtonGuidePlace::window:
    case ButtonGuidePlace::quick_menu:
        add_key(items, &count, names->accept, facts->opens ? ButtonGuideWord::open : ButtonGuideWord::ok, false);
        if (facts->page_up)
        {
            add_key(items, &count, names->back, ButtonGuideWord::back, false);
        }
        if (held || !facts->page_up)
        {
            bool game = place == ButtonGuidePlace::quick_menu && !facts->over;
            add_key(items, &count, names->back, game ? ButtonGuideWord::game : ButtonGuideWord::close, held);
        }
        if (facts->tabs)
        {
            add_pages(items, &count, names, ButtonGuideWord::tabs);
        }
        if (facts->no_shader)
        {
            add_key(items, &count, names->reset, ButtonGuideWord::no_shader, false);
        }
        if (facts->alternate)
        {
            add_key(items, &count, names->alternate, facts->alternate_word, false);
        }
        break;
    case ButtonGuidePlace::adjust_panel:
        add_key(items, &count, names->accept, ButtonGuideWord::ok, false);
        if (facts->page_up)
        {
            add_key(items, &count, names->back, ButtonGuideWord::back, false);
        }
        if (facts->preview)
        {
            add_key(items, &count, names->alternate, facts->defaults ? ButtonGuideWord::defaults : ButtonGuideWord::preview, true);
        }
        // RESET on the focused row: a tap off SCOPE; held, RESET ALL: every row off SCOPE (Andrés, 2026-12-17).
        add_key(items, &count, names->reset, ButtonGuideWord::reset, false);
        add_key(items, &count, names->reset, ButtonGuideWord::reset_all, true);
        for (uint32_t i = 1; i < count; i++)
        {
            items[i].extra = items[i].word == ButtonGuideWord::preview || items[i].word == ButtonGuideWord::defaults ||
                             items[i].word == ButtonGuideWord::reset || items[i].word == ButtonGuideWord::reset_all;
        }
        if (held || !facts->page_up)
        {
            add_key(items, &count, names->back, ButtonGuideWord::close, held);
        }
        break;
    case ButtonGuidePlace::menu_bar:
        add_key(items, &count, names->accept,
                facts->row    ? ButtonGuideWord::pick
                : facts->home ? ButtonGuideWord::ok
                              : ButtonGuideWord::open,
                false);
        if (facts->alternate)
        {
            add_key(items, &count, names->alternate, facts->alternate_word, false);   // the menu bar, the phone's ☰
        }
        break;
    case ButtonGuidePlace::menu_bar_game:
        add_key(items, &count, names->accept, ButtonGuideWord::open, false);
        add_key(items, &count, names->back, ButtonGuideWord::game, held);
        break;
    case ButtonGuidePlace::ports:
        // PORT MANAGER: a pad's CANCEL held closes it (Escape at once), and
        // REMAP's button held opens the remapper's wizard for that controller
        // (Andrés, 2026-12-04: the same line on every platform).
        // The grid's cursor (Andrés, 2026-12-16): carrying a chip, only
        // what moves and drops it.
        if (facts->carrying)
        {
            add_key(items, &count, BUTTON_GUIDE_LEFT_RIGHT, ButtonGuideWord::move_port, false);   // (r2a045)
            add_key(items, &count, names->accept, ButtonGuideWord::drop, false);
            break;
        }
        if (facts->grab)
        {
            add_key(items, &count, names->accept, ButtonGuideWord::grab, false);
        }
        // The link cable's console cards (Andrés, 2026-12-16): the cursor
        // on one, ACCEPT presses its chip (STOP held).
        if (facts->console_start)
        {
            add_key(items, &count, names->accept, ButtonGuideWord::start_console, false);
        }
        if (facts->console_stop)
        {
            add_key(items, &count, names->accept, ButtonGuideWord::stop_console, true);
        }
        // MULTIPORT (Andrés, 2026-12-08): Y (ALTERNATE) a tap, the pick's next
        // copy; held, LINK (the keyboard: SPLIT).
        if (facts->linked)
        {
            add_key(items, &count, names->alternate, ButtonGuideWord::cycle_linked_port, false);
        }
        if (facts->link)
        {
            add_key(items, &count, names->alternate, facts->adds ? ButtonGuideWord::split : ButtonGuideWord::link, true);
        }
        // GUI (Andrés, 2026-12-16): UP held on the pick, only for who drives
        // (the app says when it can change).
        if (facts->gui)
        {
            add_key(items, &count, BUTTON_GUIDE_UP, ButtonGuideWord::gui, true);
        }
        add_key(items, &count, names->back, ButtonGuideWord::close, held);
        if (facts->remap)
        {
            add_key(items, &count, names->remap, ButtonGuideWord::remap, true);
        }
        break;
    case ButtonGuidePlace::screen_manager:
        // SCREEN MANAGER's line (Andrés, 2026-12-16): the arrows go through the
        // layouts (each one applied as it's reached), ACCEPT keeps it and closes.
        add_key(items, &count, facts->rows ? BUTTON_GUIDE_UP_DOWN : BUTTON_GUIDE_LEFT_RIGHT, ButtonGuideWord::select, false);
        add_key(items, &count, names->accept, ButtonGuideWord::pick, false);
        add_pages(items, &count, names, ButtonGuideWord::quick_switch);
        add_key(items, &count, names->back, ButtonGuideWord::close, held);
        break;
    case ButtonGuidePlace::save_file:
        add_key(items, &count, facts->rows ? BUTTON_GUIDE_UP_DOWN : BUTTON_GUIDE_LEFT_RIGHT, ButtonGuideWord::select, false);
        add_key(items, &count, names->accept, ButtonGuideWord::pick, false);
        add_key(items, &count, names->back, facts->page_up ? ButtonGuideWord::back : ButtonGuideWord::close, held && !facts->page_up);
        break;
    case ButtonGuidePlace::slots:
        // SAVE SLOTS' line, SCREEN MANAGER's: ACCEPT does what has the focus,
        // a card or one of its buttons (Andrés, 2026-12-25).
        add_key(items, &count, facts->rows ? BUTTON_GUIDE_UP_DOWN : BUTTON_GUIDE_LEFT_RIGHT, ButtonGuideWord::slot, false);
        if (facts->slot_save || facts->slot_save_over)
        {
            add_key(items, &count, names->accept, ButtonGuideWord::save_state, facts->slot_save_over);
        }
        else if (facts->slot_load)
        {
            add_key(items, &count, names->accept, ButtonGuideWord::load_state, false);
        }
        else if (!facts->slot_nothing)
        {
            add_key(items, &count, names->accept, ButtonGuideWord::pick, false);
        }
        add_key(items, &count, names->back, ButtonGuideWord::close, held);
        break;
    case ButtonGuidePlace::help:
        add_key(items, &count, BUTTON_GUIDE_UP_DOWN, ButtonGuideWord::section, false);
        add_key(items, &count, names->accept, ButtonGuideWord::open, false);
        add_key(items, &count, names->back, ButtonGuideWord::close, held);
        break;
    case ButtonGuidePlace::tour:
        add_key(items, &count, names->accept, facts->last ? ButtonGuideWord::close : ButtonGuideWord::next, false);
        if (facts->page_up)
        {
            add_key(items, &count, BUTTON_GUIDE_LEFT, ButtonGuideWord::back, false);
        }
        add_key(items, &count, names->back, ButtonGuideWord::skip, held);
        break;
    case ButtonGuidePlace::remapper_menu:
        // The remapper's menu (mockup v4, Andrés 2026-12-04; nothing to reset there, 2026-12-05).
        add_key(items, &count, names->accept, ButtonGuideWord::ok, false);
        if (held)
        {
            add_key(items, &count, names->back, ButtonGuideWord::back, false);
        }
        add_key(items, &count, names->back, ButtonGuideWord::close, held);
        add_key(items, &count, names->alternate, ButtonGuideWord::restart, false);   // (no RESET ALL: r2a054)
        break;
    case ButtonGuidePlace::remapper_intro:
        add_key(items, &count, names->accept, ButtonGuideWord::start_now, false);
        if (held)
        {
            add_key(items, &count, names->back, ButtonGuideWord::back, false);
        }
        add_key(items, &count, names->back, ButtonGuideWord::close, held);
        break;
    case ButtonGuidePlace::remapper_step:
        // The pad being remapped: every button is an answer, nothing to list
        // (the note counts down). Another pad or the keyboard: its keys.
        if (!facts->remapped)
        {
            add_key(items, &count, names->alternate, ButtonGuideWord::skip, false);
            add_key(items, &count, names->reset, ButtonGuideWord::restore, false);
            if (held)
            {
                add_key(items, &count, names->back, ButtonGuideWord::back, false);
            }
            add_key(items, &count, names->back, ButtonGuideWord::close, held);
        }
        break;
    case ButtonGuidePlace::mapping:
        // MAP CONTROLLER taking inputs: a pad's presses are its answers (the
        // router is suspended), so a pad gets no items, only the line's note
        // (ButtonGuideBarState::note). The keyboard presses the focused
        // button and Escape closes at once.
        if (!held)
        {
            add_key(items, &count, names->accept, ButtonGuideWord::ok, false);
            add_key(items, &count, names->back, ButtonGuideWord::close, false);
        }
        break;
    }
    if (facts->test)
    {
        add_key(items, &count, names->remap, ButtonGuideWord::test, true);
    }
    // Each key's face button, by which name it is.
    for (uint32_t i = 0; i < count; i++)
    {
        for (uint32_t k = 0; k < items[i].key_count; k++)
        {
            const char* key = items[i].keys[k];
            items[i].faces[k] = key == names->accept     ? names->accept_face
                                : key == names->back     ? names->back_face
                                : key == names->alternate ? names->alternate_face
                                : key == names->reset    ? names->reset_face
                                                         : ButtonGuideFace::none;
        }
    }
    return count;
}

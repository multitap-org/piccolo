// The button guide: who drives the menus, and the line's items.

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "button_guide.h"
#include "test_check.h"

static ButtonGuideNames names(const char* accept, const char* back, const char* left, const char* right)
{
    ButtonGuideNames out;
    std::snprintf(out.accept, sizeof(out.accept), "%s", accept);
    std::snprintf(out.back, sizeof(out.back), "%s", back);
    std::snprintf(out.page_left, sizeof(out.page_left), "%s", left);
    std::snprintf(out.page_right, sizeof(out.page_right), "%s", right);
    return out;
}

static void test_driver()
{
    ButtonGuide guide;
    ButtonGuideUse use;
    button_guide_follow(&guide, &use);
    check(guide.driver == ButtonGuideDriver::none, "nothing used, no pad: none");
    use.gamepad_there = 2;
    button_guide_follow(&guide, &use);
    check(guide.driver == ButtonGuideDriver::gamepad && guide.gamepad == 2, "nothing used: port 1's pad");
    use.gamepad_ok = true;
    use.mouse = true;
    button_guide_follow(&guide, &use);
    check(guide.driver == ButtonGuideDriver::mouse, "the mouse moved");
    use.mouse = false;
    use.keyboard = true;
    button_guide_follow(&guide, &use);
    check(guide.driver == ButtonGuideDriver::keyboard, "a key");
    use.keyboard = false;
    use.gamepad = 3;
    button_guide_follow(&guide, &use);
    check(guide.driver == ButtonGuideDriver::gamepad && guide.gamepad == 3, "a pad");
    use.gamepad = -1;
    button_guide_follow(&guide, &use);
    check(guide.gamepad == 3, "nothing pressed: it stays");
    use.gamepad_ok = false;
    button_guide_follow(&guide, &use);
    check(guide.driver == ButtonGuideDriver::gamepad && guide.gamepad == 2, "it left port 1: the pad that is there");
    use.gamepad_there = -1;
    button_guide_follow(&guide, &use);
    check(guide.driver == ButtonGuideDriver::keyboard, "none there: the keyboard");
}

static void test_items()
{
    ButtonGuideItem items[BUTTON_GUIDE_ITEMS_MAX];
    ButtonGuideNames xbox = names("A", "B", "LB", "RB");
    ButtonGuideFacts facts;
    facts.page_up = true;
    facts.tabs = true;
    uint32_t count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::window, &facts, items);
    check(count == 4, "gamepad, window: OK, BACK, HOLD CLOSE, TABS");
    check(items[2].hold && items[2].word == ButtonGuideWord::close && std::strcmp(items[2].keys[0], "B") == 0, "close is held");
    check(items[3].key_count == 2 && items[3].extra, "the tabs' two buttons go first when it doesn't fit");
    ButtonGuideNames nes = names("B", "A", "", "");
    count = button_guide_items(ButtonGuideDriver::gamepad, &nes, ButtonGuidePlace::window, &facts, items);
    check(count == 3, "no page buttons: no TABS");
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::list_open, &facts, items);
    check(count == 2 && items[1].word == ButtonGuideWord::close_list && !items[1].hold, "a list: a tap closes it");
    ButtonGuideFacts plain;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::window, &plain, items);
    check(count == 2 && items[1].word == ButtonGuideWord::close && items[1].hold, "no pages, no tabs: OK and HOLD CLOSE only");
    count = button_guide_items(ButtonGuideDriver::keyboard, &xbox, ButtonGuidePlace::window, &facts, items);
    check(count == 3 && items[1].word == ButtonGuideWord::back, "keyboard, a page to go up: BACK, not CLOSE");
    ButtonGuideFacts on_preset;
    on_preset.no_shader = true;
    ButtonGuideNames with_y = xbox;
    std::snprintf(with_y.alternate, sizeof(with_y.alternate), "X");
    std::snprintf(with_y.reset, sizeof(with_y.reset), "Y");
    count = button_guide_items(ButtonGuideDriver::gamepad, &with_y, ButtonGuidePlace::quick_menu, &on_preset, items);
    check(count > 0 && items[count - 1].word == ButtonGuideWord::no_shader && !items[count - 1].hold &&
              std::strcmp(items[count - 1].keys[0], "Y") == 0,
          "PRESET: RESET's button, a tap, for no shader");
    count = button_guide_items(ButtonGuideDriver::keyboard, &with_y, ButtonGuidePlace::quick_menu, &on_preset, items);
    check(items[count - 1].word == ButtonGuideWord::no_shader, "... the keyboard's RESET too");
    ButtonGuideFacts on_bar;
    on_bar.alternate = true;
    on_bar.alternate_word = ButtonGuideWord::menu;
    count = button_guide_items(ButtonGuideDriver::gamepad, &with_y, ButtonGuidePlace::menu_bar, &on_bar, items);
    check(count == 2 && items[1].word == ButtonGuideWord::menu && std::strcmp(items[1].keys[0], "X") == 0,
          "the menu bar: ALTERNATE named, MENU");
    // PORT MANAGER (Andrés, 2026-12-04): CLOSE held, and REMAP held while a game runs.
    ButtonGuideNames ports_names = xbox;
    std::snprintf(ports_names.remap, sizeof(ports_names.remap), "START");
    ButtonGuideFacts ports_game;
    ports_game.remap = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &ports_names, ButtonGuidePlace::ports, &ports_game, items);
    ports_game.grab = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &ports_names, ButtonGuidePlace::ports, &ports_game, items);
    check(count == 3 && items[0].word == ButtonGuideWord::grab && std::strcmp(items[0].keys[0], "A") == 0,
          "ports: the cursor on a chip: A GRAB first");
    check(items[1].word == ButtonGuideWord::close && items[1].hold && std::strcmp(items[1].keys[0], "B") == 0,
          "ports: CANCEL held closes");
    check(items[2].word == ButtonGuideWord::remap && items[2].hold && std::strcmp(items[2].keys[0], "START") == 0,
          "ports: REMAP's button held: REMAP (HOLD)");
    // The cursor on a console card (Andrés, 2026-12-16): A START, or A held STOP.
    ButtonGuideFacts ports_card;
    ports_card.console_start = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &ports_names, ButtonGuidePlace::ports, &ports_card, items);
    check(count == 2 && items[0].word == ButtonGuideWord::start_console && !items[0].hold &&
              std::strcmp(items[0].keys[0], "A") == 0,
          "ports: on a console card: A START");
    ports_card.console_start = false;
    ports_card.console_stop = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &ports_names, ButtonGuidePlace::ports, &ports_card, items);
    check(count == 2 && items[0].word == ButtonGuideWord::stop_console && items[0].hold, "ports: on a running one: A held STOP");
    // Carrying (Andrés, 2026-12-16): only ◀▶ MOVE and A DROP.
    ButtonGuideFacts ports_carry = ports_game;
    ports_carry.carrying = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &ports_names, ButtonGuidePlace::ports, &ports_carry, items);
    check(count == 2 && items[0].word == ButtonGuideWord::move_port && std::strcmp(items[0].keys[0], BUTTON_GUIDE_LEFT_RIGHT) == 0 &&
              items[1].word == ButtonGuideWord::drop && std::strcmp(items[1].keys[0], "A") == 0,
          "ports: carrying: MOVE, DROP");
    // GUI (Andrés, 2026-12-16): ▲ GUI held, before CLOSE, when the pick can change.
    ButtonGuideFacts ports_gui = ports_game;
    ports_gui.gui = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &ports_names, ButtonGuidePlace::ports, &ports_gui, items);
    check(count == 4 && items[1].word == ButtonGuideWord::gui && items[1].hold && std::strcmp(items[1].keys[0], BUTTON_GUIDE_UP) == 0 &&
              items[2].word == ButtonGuideWord::close,
          "ports: UP held: GUI (HOLD), before CLOSE");
    ButtonGuideFacts ports_menu;
    count = button_guide_items(ButtonGuideDriver::gamepad, &ports_names, ButtonGuidePlace::ports, &ports_menu, items);
    check(count == 1, "ports: no chip under the cursor, no game: only CLOSE");
    ButtonGuideNames esc = names("ENTER", "ESC", "PG UP", "PG DN");
    count = button_guide_items(ButtonGuideDriver::keyboard, &esc, ButtonGuidePlace::ports, &ports_game, items);
    check(count == 2 && !items[1].hold, "ports: the keyboard: GRAB, ESC closes at once, no REMAP key");
    count = button_guide_items(ButtonGuideDriver::mouse, &esc, ButtonGuidePlace::ports, &ports_game, items);
    check(count == 0, "ports: a finger or the mouse: no items (the note says where to tap)");
    // SCREEN MANAGER (Andrés, 2026-12-16): PORT MANAGER's line, its arrows SELECT,
    // ACCEPT PICK, QUICK SWITCH, CLOSE held; UP / DOWN upright.
    ButtonGuideFacts screens;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::screen_manager, &screens, items);
    check(count == 4 && items[0].word == ButtonGuideWord::select && std::strcmp(items[0].keys[0], BUTTON_GUIDE_LEFT_RIGHT) == 0 &&
              items[1].word == ButtonGuideWord::pick && items[2].word == ButtonGuideWord::quick_switch &&
              items[3].word == ButtonGuideWord::close && items[3].hold,
          "screen manager: SELECT, PICK, QUICK SWITCH, CLOSE held");
    screens.rows = true;
    count = button_guide_items(ButtonGuideDriver::keyboard, &esc, ButtonGuidePlace::screen_manager, &screens, items);
    check(count == 4 && std::strcmp(items[0].keys[0], BUTTON_GUIDE_UP_DOWN) == 0 && !items[3].hold,
          "screen manager upright, the keyboard: UP / DOWN, ESC closes at once");
    count = button_guide_items(ButtonGuideDriver::mouse, &esc, ButtonGuidePlace::screen_manager, &screens, items);
    check(count == 0, "screen manager: a finger or the mouse: the note");
    // SAVE SLOTS (Andrés, 2026-12-25): ACCEPT does what has the focus, the card or one of its buttons.
    ButtonGuideFacts slots;
    count = button_guide_items(ButtonGuideDriver::keyboard, &esc, ButtonGuidePlace::slots, &slots, items);
    check(count == 3 && items[0].word == ButtonGuideWord::slot && items[1].word == ButtonGuideWord::pick && !items[2].hold,
          "slots, the keyboard: SLOT, PICK, CLOSE");
    slots.slot_save_over = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::slots, &slots, items);
    check(count == 3 && items[1].word == ButtonGuideWord::save_state && items[1].hold && items[2].hold,
          "slots, a pad on a used slot's SAVE: SAVE held, CLOSE held");
    slots.slot_save_over = false;
    slots.slot_load = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::slots, &slots, items);
    check(count == 3 && items[1].word == ButtonGuideWord::load_state && !items[1].hold, "slots, a pad on LOAD: LOAD");
    slots.slot_load = false;
    slots.slot_nothing = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::slots, &slots, items);
    check(count == 2, "slots, on an empty slot's LOAD: nothing to accept");
    count = button_guide_items(ButtonGuideDriver::mouse, &esc, ButtonGuidePlace::slots, &slots, items);
    check(count == 0, "slots: a finger or the mouse: the note");
    // SAVE FILE (Andrés, 2027-01-02): BACK on COPY's list goes to the four saves at once.
    ButtonGuideFacts saves;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::save_file, &saves, items);
    check(count == 3 && std::strcmp(items[0].keys[0], BUTTON_GUIDE_LEFT_RIGHT) == 0 && items[2].word == ButtonGuideWord::close &&
              items[2].hold, "save file, a pad: SELECT, PICK, CLOSE held");
    saves.rows = true;
    saves.page_up = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::save_file, &saves, items);
    check(count == 3 && std::strcmp(items[0].keys[0], BUTTON_GUIDE_UP_DOWN) == 0 && items[2].word == ButtonGuideWord::back &&
              !items[2].hold, "save file, a page inside it: BACK");
    // MAP CONTROLLER taking inputs: a pad gets no items (the line's note
    // explains), the keyboard OK and CLOSE at once.
    ButtonGuideFacts map_facts;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::mapping, &map_facts, items);
    check(count == 0, "mapping, the pad: no items (its presses are answers)");
    ButtonGuideNames map_keys = names("ENTER", "ESC", "PG UP", "PG DN");
    count = button_guide_items(ButtonGuideDriver::keyboard, &map_keys, ButtonGuidePlace::mapping, &map_facts, items);
    check(count == 2 && items[0].word == ButtonGuideWord::ok && items[1].word == ButtonGuideWord::close && !items[1].hold,
          "mapping, the keyboard: OK, ESC closes at once");
    // The remapper widget (mockup v4): the menu, INTRO, a step.
    ButtonGuideNames rp = names("A", "B", "LB", "RB");
    std::snprintf(rp.alternate, sizeof(rp.alternate), "X");
    std::snprintf(rp.reset, sizeof(rp.reset), "Y");
    ButtonGuideFacts rfacts;
    count = button_guide_items(ButtonGuideDriver::gamepad, &rp, ButtonGuidePlace::remapper_menu, &rfacts, items);
    check(count == 4 && items[0].word == ButtonGuideWord::ok && items[1].word == ButtonGuideWord::back && !items[1].hold &&
              items[2].word == ButtonGuideWord::close && items[2].hold && items[3].word == ButtonGuideWord::restart &&
              !items[3].hold,
          "remapper menu: OK, BACK, CLOSE (HOLD), RESTART (no RESET ALL)");
    count = button_guide_items(ButtonGuideDriver::gamepad, &rp, ButtonGuidePlace::remapper_intro, &rfacts, items);
    check(count == 3 && items[0].word == ButtonGuideWord::start_now, "remapper intro: START NOW, BACK, CLOSE (HOLD)");
    rfacts.remapped = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &rp, ButtonGuidePlace::remapper_step, &rfacts, items);
    check(count == 0, "remapper step, the remapped pad: no items (the note counts down)");
    rfacts.remapped = false;
    count = button_guide_items(ButtonGuideDriver::gamepad, &rp, ButtonGuidePlace::remapper_step, &rfacts, items);
    check(count == 4 && items[0].word == ButtonGuideWord::skip && std::strcmp(items[0].keys[0], "X") == 0 &&
              items[1].word == ButtonGuideWord::restore && items[3].hold,
          "remapper step, another pad: SKIP, DEFAULT, BACK, CLOSE (HOLD)");
    ButtonGuideFacts params;
    params.preview = true;
    params.defaults = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &with_y, ButtonGuidePlace::adjust_panel, &params, items);
    bool defaults = false;
    for (uint32_t i = 0; i < count; i++)
    {
        defaults = defaults || (items[i].word == ButtonGuideWord::defaults && items[i].hold);
    }
    check(defaults, "PARAMETERS: ALTERNATE held, DEFAULTS");
    // FILE MANAGER as one list (a phone, the X1), inside a folder: the whole line fits five items.
    ButtonGuideFacts files;
    files.page_up = true;
    files.tabs = true;
    files.alternate = true;
    files.alternate_word = ButtonGuideWord::actions;
    count = button_guide_items(ButtonGuideDriver::gamepad, &with_y, ButtonGuidePlace::window, &files, items);
    check(count == 5 && items[1].word == ButtonGuideWord::back && items[2].word == ButtonGuideWord::close &&
              items[2].hold && items[3].key_count == 2 && items[4].word == ButtonGuideWord::actions &&
              std::strcmp(items[4].keys[0], "X") == 0,
          "FILE MANAGER: OK, BACK, CLOSE (HOLD), LB RB TABS, X ACTIONS");
    // LOAD GAME: Y FILTER after OK and CLOSE (HOLD).
    ButtonGuideFacts picker;
    picker.alternate = true;
    picker.alternate_word = ButtonGuideWord::filter;
    count = button_guide_items(ButtonGuideDriver::gamepad, &with_y, ButtonGuidePlace::window, &picker, items);
    check(count == 3 && items[1].word == ButtonGuideWord::close && items[2].word == ButtonGuideWord::filter,
          "LOAD GAME: OK, CLOSE (HOLD), ALTERNATE FILTER");
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::quick_menu, &plain, items);
    check(count == 2 && items[1].word == ButtonGuideWord::game && items[1].hold, "QUICK MENU: held, the game");
    plain.opens = true;
    button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::window, &plain, items);
    check(items[0].word == ButtonGuideWord::open, "on a folder of CHOOSE FOLDER: OPEN");
    plain.opens = false;
    plain.over = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::quick_menu, &plain, items);
    check(count == 2 && items[1].word == ButtonGuideWord::close, "QUICK MENU over something: CLOSE");
    plain.over = false;
    plain.page_up = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::quick_menu, &plain, items);
    check(count == 3 && items[1].word == ButtonGuideWord::back && !items[1].hold, "a page inside it: a tap is BACK");
    plain.page_up = false;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::menu_bar, &facts, items);
    check(count == 1, "the bar with no game: only OPEN");
    ButtonGuideFacts tour;
    count = button_guide_items(ButtonGuideDriver::keyboard, &xbox, ButtonGuidePlace::tour, &tour, items);
    check(count == 2 && items[0].word == ButtonGuideWord::next && items[1].word == ButtonGuideWord::skip && !items[1].hold,
          "the tour's first step: NEXT, SKIP");
    tour.page_up = true;
    tour.last = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::tour, &tour, items);
    check(count == 3 && items[0].word == ButtonGuideWord::close && items[1].word == ButtonGuideWord::back &&
              items[2].word == ButtonGuideWord::skip && items[2].hold,
          "... its last: CLOSE, BACK, SKIP (HOLD)");
    count = button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::help, &plain, items);
    check(count == 3 && items[0].word == ButtonGuideWord::section && items[2].hold, "HELP: SECTION, OPEN, CLOSE (HOLD)");
    ButtonGuideFacts home;
    home.home = true;
    button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::menu_bar, &home, items);
    check(items[0].word == ButtonGuideWord::ok, "the phone's HOME: OK");
    home.row = true;
    button_guide_items(ButtonGuideDriver::gamepad, &xbox, ButtonGuidePlace::menu_bar, &home, items);
    check(items[0].word == ButtonGuideWord::pick, "a game of its list: PICK");
    ButtonGuideNames image = names("A", "B", "LB", "RB");
    std::snprintf(image.alternate, sizeof(image.alternate), "X");
    std::snprintf(image.reset, sizeof(image.reset), "Y");
    ButtonGuideFacts image_facts;
    image_facts.preview = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &image, ButtonGuidePlace::adjust_panel, &image_facts, items);
    check(count == 5 && items[0].word == ButtonGuideWord::ok && items[1].word == ButtonGuideWord::preview && items[1].hold &&
              items[2].word == ButtonGuideWord::reset && !items[2].hold && items[3].word == ButtonGuideWord::reset_all &&
              items[3].hold && items[4].word == ButtonGuideWord::close && items[4].hold,
          "PICTURE SETTINGS: OK, HOLD PREVIEW, RESET, HOLD RESET ALL, HOLD CLOSE");
    image_facts.page_up = true;
    count = button_guide_items(ButtonGuideDriver::gamepad, &image, ButtonGuidePlace::adjust_panel, &image_facts, items);
    check(count == 6 && items[0].word == ButtonGuideWord::ok && items[1].word == ButtonGuideWord::back, "... taken: OK or BACK let it go");
    ButtonGuideFacts params_facts;
    count = button_guide_items(ButtonGuideDriver::gamepad, &image, ButtonGuidePlace::adjust_panel, &params_facts, items);
    check(count == 4 && items[1].word == ButtonGuideWord::reset && items[2].word == ButtonGuideWord::reset_all,
          "PARAMETERS: no ORIGINAL");
    ButtonGuideNames keys = names("ENTER", "ESC", "PG UP", "PG DN");
    count = button_guide_items(ButtonGuideDriver::keyboard, &keys, ButtonGuidePlace::window, &facts, items);
    check(count == 3 && !items[1].hold && items[1].word == ButtonGuideWord::back, "keyboard: one back, at once");
    count = button_guide_items(ButtonGuideDriver::mouse, &keys, ButtonGuidePlace::window, &facts, items);
    check(count == 2 && items[0].glyph == ButtonGuideGlyph::mouse_left && items[1].glyph == ButtonGuideGlyph::mouse_wheel,
          "mouse: left SELECT, wheel SCROLL");
    check(button_guide_items(ButtonGuideDriver::none, &keys, ButtonGuidePlace::window, &facts, items) == 0, "nobody: nothing");
    char key[16] = "PAGEDOWN";
    button_guide_short_key(key, sizeof(key));
    check(std::strcmp(key, "PG DN") == 0, "short key names");
}

static void test_there()
{
    check(button_guide_there(false, false, false), "the desktop: always");
    check(!button_guide_there(true, false, false), "a phone with only touch: no line");
    check(button_guide_there(true, true, false), "a phone with a gamepad");
    check(button_guide_there(true, false, true), "a phone with a keyboard");
    // (now, last input, game running, menu bar, control there, nobody joined, a pad waiting)
    check(button_guide_hint(0, 0, false, false, true, true, true) == ButtonGuideHint::play, "a pad not joined yet: PRESS START TO PLAY");
    check(button_guide_hint(0, 0, false, false, true, true, false) == ButtonGuideHint::none, "only a keyboard: no hint");
    check(button_guide_hint(90000, 0, false, false, true, false, false) == ButtonGuideHint::none, "the pad joined: no hint, however long");
    check(button_guide_hint(90000, 0, false, false, true, false, true) == ButtonGuideHint::play, "another pad waiting: the hint");
    check(button_guide_hint(0, 0, true, false, true, true, true) == ButtonGuideHint::none, "a game under a window: no PLAY");
    check(button_guide_hint(0, 0, true, true, true, true, false) == ButtonGuideHint::resume, "a game under the menu bar: PRESS ESC TO RESUME");
    check(button_guide_hint(90000, 0, true, false, true, false, false) == ButtonGuideHint::none, "not over a running game's windows");
    check(button_guide_hint(0, 0, true, true, false, true, false) == ButtonGuideHint::none, "a game, nothing to press");
    check(button_guide_hint(15000, 0, true, true, true, false, false) == ButtonGuideHint::resume, "the menu bar left alone over a game");
    check(button_guide_hint(14999, 0, true, true, true, false, false) == ButtonGuideHint::none, "...not yet");
}

int main()
{
    test_there();
    test_driver();
    test_items();
    return test_result("button guide");
}

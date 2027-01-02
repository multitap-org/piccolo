#pragma once

// The button guide (B6): one line with what the buttons do now, named as on
// the controller that drives the menus (on an Xbox pad "A OK  B BACK  B CLOSE ◌
// LB RB TABS", ◌ the hold ring: the pad's own labels, never the code's words for them). No SDL and no GUI here (tests/button_guide_test.cpp): the app says
// who pressed what and what is up, widgets/button_guide_bar draws the items.
//
// It shows who can drive the menus, not who pressed last: a pad that isn't in
// GUI never gets here (InputFrame::ui_gamepad and the keyboard's actions
// only come from controllers that can). A control with no button bound is not
// shown, nor its word.

#include <cstddef>
#include <cstdint>

enum class ButtonGuideDriver
{
    none,       // nothing used yet
    gamepad,
    keyboard,
    mouse,      // (also a finger: it has no focus either)
};

// What a frame's input said.
struct ButtonGuideUse
{
    int32_t gamepad = -1;       // the gamepad controller that drove the UI this frame (-1: none)
    bool    keyboard = false;   // a key did something in the UI
    bool    mouse = false;      // it moved, clicked or turned its wheel
    int32_t gamepad_there = -1;   // the gamepad to take at the start and when the one shown is gone (-1: none)
    bool    gamepad_ok = false;   // the one shown still can (connected, in GUI)
};

struct ButtonGuide
{
    ButtonGuideDriver driver = ButtonGuideDriver::none;
    int32_t           gamepad = -1;   // driver gamepad: its controller
};

void button_guide_follow(ButtonGuide* guide, const ButtonGuideUse* use);

// The line is there with any control that isn't touch (Andrés): always on the
// desktop; on the phone UI with a gamepad connected or a real keyboard.
bool button_guide_there(bool phone_ui, bool gamepad, bool keyboard);

// The hint in the line's place. With no game: PRESS START TO PLAY, only while
// a connected gamepad is not on a port yet, with that pad's button (a pad
// gives no input until START joins it; the keyboard needs no hint: Andrés,
// 2026-12-16). It goes when the pad joins. Over a game it would be wrong
// (Andrés, 2026-12-15: that one is for when nobody plays yet): on the menu
// bar, after this long without input or from the start until the first
// controller joins, it says how to go back, PRESS ESC TO RESUME (the menu key)
// or HOLD B (the pad's back held, as the line's GAME); elsewhere over a game,
// none.
constexpr uint64_t BUTTON_GUIDE_PLAY_MS = 15000;
enum class ButtonGuideHint
{
    none,
    play,
    resume,
};
ButtonGuideHint button_guide_hint(uint64_t now_ms, uint64_t last_input_ms, bool game_running, bool menu_bar, bool control_there,
                                  bool nobody_joined, bool pad_waiting);

// The driver's controls, by name ("" : none bound).
constexpr size_t BUTTON_GUIDE_NAME_MAX = 32;
// Which RetroPad face button a key is (its color on the line, r2a074): A
// east, B south, X north, Y west; none: a key, a shoulder, START...
enum class ButtonGuideFace
{
    none,
    a,
    b,
    x,
    y,
};

struct ButtonGuideNames
{
    char accept[BUTTON_GUIDE_NAME_MAX] = {};
    char back[BUTTON_GUIDE_NAME_MAX] = {};
    char page_left[BUTTON_GUIDE_NAME_MAX] = {};
    char page_right[BUTTON_GUIDE_NAME_MAX] = {};
    char alternate[BUTTON_GUIDE_NAME_MAX] = {};   // ALTERNATE's (PICTURE SETTINGS' and PARAMETERS' compare, a screen's secondary action)
    char reset[BUTTON_GUIDE_NAME_MAX] = {};      // RESET's
    char remap[BUTTON_GUIDE_NAME_MAX] = {};      // REMAP's (hotkey_remap: START on a pad; none on the keyboard)
    // The face buttons among them (a gamepad's; none on the keyboard).
    ButtonGuideFace accept_face = ButtonGuideFace::none;
    ButtonGuideFace back_face = ButtonGuideFace::none;
    ButtonGuideFace alternate_face = ButtonGuideFace::none;
    ButtonGuideFace reset_face = ButtonGuideFace::none;
};

// The keyboard's names as they're written on its keys, short: ENTER, ESC, PG UP, PG DN.
void button_guide_short_key(char* name, size_t size);

// What is up.
enum class ButtonGuidePlace
{
    window,       // a window
    list_open,    // a list or popup over anything
    menu_bar,     // the menu bar, nothing over it, no game running
    menu_bar_game,   // ...over a game: back goes to it
    quick_menu,
    adjust_panel,   // PICTURE SETTINGS, PARAMETERS
    ports,          // PORT MANAGER (DEVICES): its close, and START held for the remapper's wizard
    screen_manager, // SCREEN MANAGER: the arrows pick a layout, QUICK SWITCH, its close (PORT MANAGER's line)
    slots,          // SAVE SLOTS: the arrows pick a slot, ACCEPT on it or on its buttons, its close
    save_file,      // SAVE FILE, or the question about a newer save: the arrows go through its buttons
    help,           // HELP: the arrows go through its sections
    tour,           // the first start's tour: NEXT, BACK, SKIP
    mapping,        // MAP CONTROLLER taking inputs (the router suspended): a pad drives nothing, the line explains
    remapper_menu,  // the remapper widget's menu: OK, BACK, CLOSE (HOLD), RESTART
    remapper_intro, // REMAP ALL's INTRO: START NOW, BACK, CLOSE (HOLD)
    remapper_step,  // a step: with the remapped pad (or a pointer) only the note (SKIPPING IN 3); else SKIP, DEFAULT, BACK, CLOSE (HOLD)
};

// The word after a key.
enum class ButtonGuideWord
{
    ok,
    pick,
    open,
    back,
    close,
    close_list,
    game,
    tabs,
    select,
    scroll,
    preview,
    no_shader,
    reset,
    defaults,   // PARAMETERS compared
    mark,       // SHARE: the entry with the focus
    actions,    // FILE MANAGER's ACTIONS
    filter,     // LOAD GAME, CHOOSE FOLDER, a preset's picker: FILTER takes the focus
    menu,       // the desktop's menu bar; the phone's ☰
    remap,      // PORT MANAGER: REMAP's button held opens the remapper's wizard
    restart,    // the remapper's menu: REMAP ALL again from its first step
    reset_all,  // ...the remap back to the RetroPad at this SCOPE (held)
    start_now,  // REMAP ALL's INTRO
    skip,       // a step: UNCHANGED, on
    restore,    // a step: the button's default (DEFAULT)
    move_port,  // PORT MANAGER: LEFT / RIGHT carry the grabbed controller to another port (MOVE)
    link,       // ...ALTERNATE held: a copy of it on another port (MULTIPORT)
    cycle_linked_port,   // ...ALTERNATE, a tap: the pick's next copy
    split,               // ...the keyboard's LINK: one more player on it
    gui,                 // ...UP held: the pick in or out of GUI (who drives the menus)
    quick_switch,        // SCREEN MANAGER: the page buttons change the primary view
    grab,                // PORT MANAGER: ACCEPT grabs the chip under the cursor
    drop,                // ...ACCEPT drops the one carried
    start_console,       // ...ACCEPT on a console card: START
    stop_console,        // ...ACCEPT held on a console card: STOP
    slot,                // SAVE SLOTS: the arrows pick a slot
    save_state,          // ...ACCEPT on a card's SAVE (held over a used slot)
    load_state,          // ...on its LOAD
    section,             // HELP: the arrows pick a section
    next,                // the tour
    test,                // the remapper: REMAP held goes to the game to try it (and back)
};

// What back and the page buttons do there (window, quick_menu).
struct ButtonGuideFacts
{
    bool page_up = false;   // a tap of back goes up a page inside it
    bool opens = false;     // accept opens the row with the focus (CHOOSE FOLDER's folders)
    bool tabs = false;      // the page buttons change tabs
    bool preview = false;   // PICTURE SETTINGS, PARAMETERS: ALTERNATE held compares
    bool defaults = false;  // ...PARAMETERS': against the shader's default values
    bool row = false;       // menu_bar: the phone's HOME, the focus on a game of its list
    bool home = false;      // ...: the phone's HOME, no menu bar
    bool no_shader = false; // QUICK MENU, on PRESET: RESET takes the shader off
    bool alternate = false; // the screen's ALTERNATE, a tap: `alternate_word` (the help always names it)
    ButtonGuideWord alternate_word = ButtonGuideWord::ok;
    bool over = false;      // QUICK MENU over something: it closes to that, not to the game
    bool remap = false;     // ports: holding REMAP opens the remapper's wizard (a game runs)
    bool test = false;      // the remapper (not while it listens): REMAP held is TEST (Andrés, 2026-12-17)
    bool link = false;      // ports: ALTERNATE held is LINK (a pick on a port)
    bool adds = false;      // ...SPLIT instead (the keyboard drives, or the pick is the keyboard)
    bool linked = false;    // ...that pick has copies: a tap of ALTERNATE is CYCLE LINKED PORT
    bool gui = false;       // ...UP held puts the pick in or out of GUI (it can change: never the last one out)
    bool grab = false;      // ...the cursor is on a chip: ACCEPT grabs it
    bool carrying = false;  // ...a chip is grabbed: LEFT / RIGHT carry it, ACCEPT drops it (nothing else)
    bool console_start = false;  // ...the cursor on a console card that can start: ACCEPT STARTs it
    bool console_stop = false;   // ...on one that runs: ACCEPT held STOPs it
    bool remapped = false;  // remapper_step: the pad being remapped drives (its buttons are answers)
    bool slot_save = false;       // slots: the focus on a card's SAVE
    bool slot_save_over = false;  // ...which is held (a used slot)
    bool slot_load = false;       // ...on its LOAD
    bool slot_nothing = false;    // ...on one with nothing to load
    bool last = false;      // tour: its last step, ACCEPT closes it
    bool rows = false;      // screen_manager, slots, save_file: the cards one under the other (upright): UP / DOWN move
};

enum class ButtonGuideGlyph
{
    none,
    mouse_left,    // a mouse with its left button lit
    mouse_wheel,   // ...its wheel
    mouse_right,   // ...its right button (nothing uses it yet)
};


struct ButtonGuideItem
{
    ButtonGuideGlyph glyph = ButtonGuideGlyph::none;   // else the names
    const char* keys[2] = {nullptr, nullptr};          // into the ButtonGuideNames
    ButtonGuideFace faces[2] = {ButtonGuideFace::none, ButtonGuideFace::none};   // each key's face button
    uint32_t    key_count = 0;
    ButtonGuideWord word = ButtonGuideWord::ok;
    bool        hold = false;       // the hold ring before its keys: it acts when held
    bool        extra = false;      // goes first when the line doesn't fit
};

constexpr uint32_t BUTTON_GUIDE_ITEMS_MAX = 6;   // (PORT MANAGER: GRAB, CYCLE LINKED PORT, LINK, GUI, CLOSE, REMAP)

// The D-pad's left and right as one key (PORT MANAGER's MOVE TO ANOTHER PORT): the pixel font's triangles.
constexpr const char* BUTTON_GUIDE_LEFT_RIGHT = "\xE2\x97\x80\xE2\x96\xB6";
// The D-pad's up and down as one key (SCREEN MANAGER upright): the pixel font's triangles.
constexpr const char* BUTTON_GUIDE_UP_DOWN = "\xE2\x96\xB2\xE2\x96\xBC";
// The D-pad's left (the tour's BACK): the pixel font's triangle.
constexpr const char* BUTTON_GUIDE_LEFT = "\xE2\x97\x80";
// The D-pad's up (PORT MANAGER's GUI, held): the pixel font's triangle.
constexpr const char* BUTTON_GUIDE_UP = "\xE2\x96\xB2";

// The line's items, in order; how many.
uint32_t button_guide_items(ButtonGuideDriver driver, const ButtonGuideNames* names, ButtonGuidePlace place,
                            const ButtonGuideFacts* facts, ButtonGuideItem* items);

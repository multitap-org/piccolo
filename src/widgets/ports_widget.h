#pragma once

// piccolo's side of the ports view (retroui's ports_view: the tabs over the
// game and the DEVICES board, drawn the same as piccoletto's). Here: who is
// on which port, from the input router, and the pads on DEVICES:
//
//   - The columns are rebuilt only when who is where changes (summaries
//     compared every frame, nothing allocated otherwise); a change makes the
//     tabs rise, the changed ports whole; a controller whose device went away
//     is greyed on the port it left.
//   - DEVICES (hotkey.ports) over the paused game: a controller outside GUI
//     moves itself with LEFT / RIGHT (its own interface bindings, read here:
//     the router lets only GUI drive the UI). The controllers that drive the
//     UI (GUI's, the keyboard) move a cursor over the grid instead (Andrés,
//     2026-12-16; ports_view's cursor): LEFT / RIGHT between the columns
//     (DISABLED too), UP / DOWN between a column's chips and onto its console
//     button; it starts on the opening pad's own chip. A grabs the chip under
//     it (drawn lifted), LEFT / RIGHT carry it port to port, A or B drops
//     it; B with nothing grabbed, held, closes. A mouse picks and moves
//     (ports_view).
//     Remote (game_only) pads move from their own device. Every move, LINK,
//     UNLINK and SPLIT happens at once (Andrés, 2026-12-16: GUI doesn't hang
//     on port 1, so nothing needs to wait until it closes).
//   - GUI (Andrés, 2026-12-15/16): who drives the UI (input_gui_*), a flag
//     on its chips (dimmed on the keyboard, which always does). A tap of UP
//     moves the cursor; UP held toggles GUI for the device under it (never
//     the last one out); touch / the mouse have the bar's GUI button. Moving
//     a pad to DISABLED takes it out of GUI too (unless it's the last). A pad not in
//     GUI pressing UP, DOWN, ACCEPT or BACK gets one line in the theme's lit
//     color saying how to get in.
//   - MULTIPORT (Andrés, 2026-12-08): a controller can be on several ports
//     (the router's ports are N:N), a chip on each, underlined, at the top of
//     the port in alphabetical order. A move moves one copy (onto a port
//     that has it already: skipped); HOLD Y (ALTERNATE) is LINK, a copy on
//     the next empty port (none empty: the next port without it); a tap of Y
//     picks the next copy (CYCLE LINKED PORT); OUT (DISABLED) or UNLINK takes
//     one copy off. The keyboard has no LINK: there it's SPLIT, one more
//     player on it, as INPUT > DEVICES' SPLIT, put on the next empty port
//     (no window opens; REMAP gives it keys). A keyboard's own hold is
//     always SPLIT for itself, whatever is picked (Andrés, 2026-12-16).
//
// Mice aren't shown (one would always sit on port 1).
//
//   - NETPLAY (Andrés, 2026-12-30): whoever plays the same game on another
//     device is a chip too, by name, on the port they play; it can't be
//     picked up. While each device is one player (input_ports_only), its
//     controllers go between that port and DISABLED only.
//
// Split like every window: the updates and ports_widget_state (no GUI) say
// what it shows, ports_widget_draw_tabs / ports_widget_draw_board draw it and
// record what a mouse did on the board, and ports_widget_apply makes that
// move or closes DEVICES (no GUI). The columns and the pick stay the
// widget's own state.

#include <cstdint>
#include <string>
#include <vector>

#include "button_guide.h"   // ButtonGuideFacts
#include "input_bindings.h"
#include "input_hold.h"
#include "input_net.h"
#include "localization.h"
#include "ports_view.h"

#include "retro_ui_font.h"

// Who plays on another device in NETPLAY, on a port.
struct PortsWidgetPlayer
{
    std::string name;           // "": nobody
    bool        ping_known = false;
    uint32_t    ping_ms = 0;
};

struct PortsWidget
{
    PortsView view;
    uint32_t  port_count = 0;      // ports shown (0 = no game)
    bool      known = false;       // the summaries were taken for this game
    uint64_t  summary[INPUT_PORT_COUNT] = {};
    uint64_t  out_summary = 0;
    bool      open = false;        // DEVICES
    std::vector<uint8_t> held;     // per controller: its directions and BACK last frame
    uint64_t  gui_summary = 0;     // who is in GUI (a change redraws the flags; the tabs don't rise)
    uint64_t  board_summary[INPUT_PORT_COUNT] = {};   // the router as the board last drew it
    uint64_t  board_out_summary = 0;
    uint64_t  back_since_ms = 0;   // a GUI pad holds CANCEL since (0: not held): held, DEVICES closes
    bool      back_dropped = false;   // that CANCEL dropped a grabbed chip: it closes nothing until let go
    bool      held_closed = false;    // CANCEL held closed it: back to the game (the app reads and clears it)
    // UP of a controller that drives the UI: a tap picks the one before,
    // held it's GUI in / out for the pick (per controller).
    std::vector<InputTapHold> gui_buttons;
    // A pad not in GUI pressed a menu button: its line (its name, when).
    std::string gui_note_name;
    uint64_t    gui_note_ms = 0;   // 0: none
    char        help[160] = {};    // the line as drawn
    // START held (REMAP's button, INPUT_LONG_PRESS_MS) by a controller opens
    // the remapper's wizard for it (Andrés, 2026-12-02): the app opens it
    // and puts this back to -1.
    std::vector<InputHold> remap_holds;   // per controller
    int32_t   wizard_controller = -1;
    int32_t   wizard_port = -1;           // ...on this port (the picked copy's)
    // Y: a tap picks the next copy, held it's LINK (per controller).
    std::vector<InputTapHold> link_buttons;
    // SPLIT (the keyboard's LINK): the app makes one more player on this
    // keyboard, calls ports_widget_place_split and puts `split` back to false.
    bool      split = false;
    uint32_t  split_device = 0;
    bool      split_picks = false;   // ...the pick goes to the new player
    // The link cable's consoles (app_link_ui.h): each port's console card,
    // set by the app every frame (ports_widget_set_console). ACCEPT by that
    // port's own controller, or with the cursor on the card, presses its
    // chip: START at once (not while dimmed); STOP held (INPUT_LONG_PRESS_MS,
    // its ring on the chip), a tap only says HOLD TO STOP. Touch / the mouse:
    // a tap on START, STOP held under the finger.
    PortsViewConsole console_button[INPUT_PORT_COUNT] = {};
    std::string      console_name[INPUT_PORT_COUNT];
    float            console_held[INPUT_PORT_COUNT] = {};   // STOP's ring (0 .. 1), drawn
    std::vector<InputTapHold> console_accepts;   // per controller: its ACCEPT on its port's button
    InputTapHold     console_touch;              // STOP held by a finger / the mouse
    int32_t          console_touch_port = -1;
    uint64_t         now_ms = 0;                 // the last board update's (apply has no clock)
    PortsWidgetPlayer players[INPUT_PORT_COUNT];   // NETPLAY's, on other devices
    // What the app does next; it puts each back to -1.
    int32_t   console_start_port = -1;        // START pressed: ask which game
    int32_t   console_start_controller = -1;  // ...by this controller (-1: touch / the mouse)
    int32_t   console_stop_port = -1;         // STOP held long enough: stop it
    int32_t   console_hint_port = -1;         // STOP only tapped: HOLD TO STOP
};

// The link cable: port `port`'s console card (none, the game's own, START,
// dimmed START or STOP: the console that port plays) and the console's short
// name (GBA 2). Every frame, before ports_widget_board_update.
void ports_widget_set_console(PortsWidget* widget, uint32_t port, PortsViewConsole button, const char* name);

// Who plays on `port` from another device in NETPLAY ("": nobody), and their
// ping. Every frame, before ports_widget_update.
void ports_widget_set_player(PortsWidget* widget, uint32_t port, const char* name, bool ping_known, uint32_t ping_ms);

// Every frame, after input_update. `port_count` 0 = none shown (piccolo gives
// its PORTS setting without a game, so a join at the menu shows). `net` may be
// nullptr: its pads are the ones with ping bars.
// `quiet`: who is where is followed but the tabs don't rise (the remapper is
// open: another controller's events show no card).
void ports_widget_update(PortsWidget* widget, const InputSystem* input, const InputNet* net, const InputFrame* frame,
                         uint32_t port_count, bool quiet, uint64_t now_ms);

// The tabs or DEVICES show: the frontend keeps the pings fresh then.
bool ports_widget_showing(const PortsWidget* widget);
// Every remote pad's ping: `known[peer]` / `ping_ms[peer]` (NET_MAX_PEERS each).
void ports_widget_set_pings(PortsWidget* widget, const InputSystem* input, const InputNet* net, const bool* known,
                            const uint32_t* ping_ms);

// What it shows from the rest of the program.
struct PortsWidgetState
{
    PortsViewText text;          // the words, in the player's language
    bool          menu_shown = false;   // the tabs peek
    bool          waiting = false;      // a game with nobody on a port: the tabs stay up
    bool          front = false;        // the tabs over every window (the phone's HOME covers the screen)
    bool          rows = false;         // the phone held upright: DEVICES has a row per port
    // Touch or the mouse was used last: REMAP and DONE in the board's title
    // bar (r2a049); what to tap is the button guide's note (r2a046).
    bool          touch = false;
    const char*   not_in_gui = "";   // the line for a pad not in GUI (a %s: its name)
    uint64_t      now_ms = 0;
};

// What a mouse did on DEVICES this frame.
struct PortsWidgetAction
{
    bool     move = false;   // move `key`'s copy on `from` to `port` (-1 = OUT), at once
    bool     link = false;   // LINK `key` (from its copy on `from`); SPLIT on the keyboard
    bool     unlink = false; // UNLINK `key`'s copy on `from`
    bool     gui = false;    // GUI in / out for `key` (touch / the mouse)
    uint32_t key = 0;
    int32_t  port = -1;
    int32_t  from = -1;
    bool     done = false;   // DONE: closes it
    bool     remap = false;  // REMAP (touch): the remapper for controller `key`
    bool     console = false;       // the console card on `port` tapped (touch / the mouse)
    bool     console_down = false;  // ...STOP held there now
};

// `rows`: the phone UI held upright (the board's ports under each other);
// `touch`: touch or the mouse used last (REMAP and DONE on the board).
void ports_widget_state(PortsWidgetState* state, const Localization* strings, bool menu_shown, bool rows, bool touch,
                        uint64_t now_ms);

// The tabs, behind every window (`front`: over them).
void ports_widget_draw_tabs(PortsWidget* widget, const PortsWidgetState* state, RetroUiFont* pixel_font, int32_t scale);

// DEVICES: open (what's held now is ignored until let go), close. `opener`:
// the controller that opened it (its chip gets the cursor), -1: unknown.
void ports_widget_open(PortsWidget* widget, const InputSystem* input, int32_t opener);
void ports_widget_close(PortsWidget* widget, InputSystem* input);

// Every frame while open, after input_update: the pads' moves (and a GUI
// pad's BACK, which closes it).
// A tap of a pad's CANCEL does nothing there; held `close_ms` it closes
// (Andrés, 2026-12-04). The keyboard's Escape closes it at once.
// While something covers the board (the remapper over it): its buttons' state
// kept current, so a key still down when it's on top again (Escape that closed
// the remapper) isn't a new press for it.
void ports_widget_follow_buttons(PortsWidget* widget, const InputSystem* input);
void ports_widget_board_update(PortsWidget* widget, InputSystem* input, uint64_t now_ms, uint64_t close_ms);

// SPLIT's new player (`controller`, just made by the app): on the next empty
// port after its keyboard's, as LINK does; picked if `split_picks`.
void ports_widget_place_split(PortsWidget* widget, InputSystem* input, uint32_t controller);

// The port a controller is on: the picked copy's when it's the pick, else
// its first; -1: OUT.
int32_t ports_widget_port_of(const PortsWidget* widget, const InputSystem* input, uint32_t controller);

// The pick's device can go in or out of GUI now (a gamepad; out only if
// another one stays): the guide's ▲ GUI and touch's GUI button.
bool ports_widget_gui_can_toggle(const PortsWidget* widget, const InputSystem* input);

// What the button guide says over DEVICES, of the pick and the cursor.
void ports_widget_guide_facts(const PortsWidget* widget, const InputSystem* input, ButtonGuideFacts* facts);

// DEVICES, above everything (what a mouse did on it goes to `action`).
void ports_widget_draw_board(PortsWidget* widget, const PortsWidgetState* state, RetroUiFont* pixel_font, int32_t scale,
                             PortsWidgetAction* action);

// The board's move, LINK, UNLINK, GUI (at once) or DONE (closes it).
void ports_widget_apply(PortsWidget* widget, const PortsWidgetAction* action, InputSystem* input);

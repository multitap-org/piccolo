#pragma once

// The remapper widget's flow, with no GUI (mockup v4, approved by Andrés
// 2026-12-04; design-notes "Remapper widget"). Holding START in PORT MANAGER
// opens it over the game for that controller and port; the drawing is
// remapper_widget.h, EDIT MAPPING's and the creators' rows are CONTROLS'
// (core_config_remap.h, core_config_editors.h):
//
//   MENU    SCOPE (CORE or GAME, never GLOBAL; CORE at first) and CORE
//           DEVICE (the core's devices for the port, the same value as
//           QUICK MENU > CONTROLLERS), then REMAP ALL, EDIT MAPPING, COMBO
//           CREATOR, MACRO CREATOR. CANCEL tapped goes back to PORT MANAGER,
//           held it closes; RESET held is RESET ALL (the remap back to the
//           RetroPad at this SCOPE); ALTERNATE is RESTART (REMAP ALL again
//           from its first step).
//   WIZARD  REMAP ALL (remap_wizard.h): INTRO, a step per button; its end
//           and INTRO's BACK go back to the menu.
//   EDIT    EDIT MAPPING: MAPPING / TURBO / COMBOS / MACROS, standard
//           navigation (CONTROLS' rows).
//   COMBO   COMBO CREATOR, MACRO: MACRO CREATOR (they only create; what
//           fires them is bound in EDIT MAPPING). BACK: the menu.
//
// SCOPE and CORE DEVICE are read from the remaps and the core every time,
// never kept here, so a change from QUICK MENU > CONTROLLERS (or CONTROLS)
// shows at once. Escape and Android's BACK close the widget from any page.
// Everything is written as it's done (`dirty`: input.cfg to save).

#include <cstdint>
#include <string>
#include <vector>

#include "input_bindings.h"
#include "remap_wizard.h"

enum class RemapperPage
{
    closed,
    menu,
    wizard,   // REMAP ALL
    edit,     // EDIT MAPPING
    combo,    // COMBO CREATOR
    macro,    // MACRO CREATOR
};

// The menu's four buttons, in order.
enum class RemapperItem
{
    remap_all,
    edit_mapping,
    combo_creator,
    macro_creator,
    count,
};

// A creator's work not saved yet (Andrés, 2026-12-04: it reopens as a draft).
struct RemapperDraft
{
    bool                        combo_editing = false;
    std::string                 combo_id;      // "" = a new one
    std::string                 combo_name;
    uint16_t                    combo_buttons = 0;
    bool                        macro_editing = false;
    std::string                 macro_id;
    std::string                 macro_name;
    std::vector<InputMacroStep> macro_steps;
    bool                        macro_repeat = false;
};

// Where the widget was for a controller on a port (Andrés, 2026-12-04:
// "entrar por todo el menú para llegar a un combo o macro es una pesadilla si
// sólo salí a probar"): reopening goes back there. For the session; gone
// when the game closes, and not used for another CORE DEVICE. REMAP ALL
// isn't resumed: its place is the menu.
struct RemapperPlace
{
    uint32_t      controller = 0;
    uint32_t      port = 0;
    unsigned      device = 0;   // the core's device on the port then
    RemapperPage  page = RemapperPage::menu;
    uint32_t      edit_tab = 0;
    RemapperItem  focused = RemapperItem::remap_all;
    RemapperDraft draft;
};

struct Remapper
{
    RemapperPage page = RemapperPage::closed;
    uint32_t     controller = 0;
    uint32_t     port = 0;
    // The controls of the core's device on the port, by the game's names (BIND ALL's list):
    // the wizard's steps. The app gives them again when CORE DEVICE changes.
    std::vector<InputAction> actions;
    std::vector<std::string> labels;
    RemapWizard  wizard;
    bool         dirty = false;   // the remap changed: save input.cfg (the app clears it)
    // The drawing's own (remapper_widget.h): EDIT MAPPING's tab, the menu button with the focus.
    uint32_t     edit_tab = 0;
    bool         select_tab = false;
    RemapperItem focused = RemapperItem::remap_all;
    // The places kept (one per controller and port), the core's device on the
    // port now, and the creators' draft (the app keeps it in step with its
    // CONTROLS instance).
    std::vector<RemapperPlace> places;
    unsigned      device = 0;
    RemapperDraft draft;
    bool          restored = false;   // opened where it was (the app puts the draft back in its editors)
    bool          creator_list = false;   // a creator opened on the core's saved ones (r2a064): its editor closes to them
};

// Opens where it was for that controller, port and core device (`device`),
// else on the menu (`restored` says which). False: no such controller or port.
// The core has saved combos (`macros`: macros): a creator opens on their list (r2a064).
bool remapper_core_has(const InputSystem* input, bool macros);

bool remapper_open(Remapper* remapper, const InputSystem* input, uint32_t controller, uint32_t port, unsigned device);
// The game closed: every place is forgotten.
void remapper_forget_places(Remapper* remapper);
// CORE DEVICE changed while open: the place kept for the old one goes.
void remapper_device_changed(Remapper* remapper, unsigned device);
bool remapper_open_now(const Remapper* remapper);
// Closes from any page (Escape, BACK, CANCEL held, the controller gone).
void remapper_close(Remapper* remapper, InputSystem* input);

// The core's device on the port changed (or the widget opened): its controls.
void remapper_set_controls(Remapper* remapper, const std::vector<InputAction>& actions, const std::vector<std::string>& labels);

// A menu button pressed (REMAP ALL starts at INTRO).
void remapper_choose(Remapper* remapper, InputSystem* input, RemapperItem item, uint64_t now_ms);
// RESTART (the menu's ALTERNATE): REMAP ALL from its first step, no INTRO.
void remapper_restart(Remapper* remapper, InputSystem* input, uint64_t now_ms);
// RESET ALL (the menu's RESET held): the remap back to the RetroPad at this SCOPE.
void remapper_reset_all(Remapper* remapper, InputSystem* input);
// CANCEL tapped: a page up (any page but the menu: the menu; the menu: closed, PORT MANAGER again).
void remapper_back(Remapper* remapper, InputSystem* input);

// SCOPE, read and set (CORE: false, GAME: true; no game: CORE only).
bool remapper_game_scope(const Remapper* remapper, const InputSystem* input);
void remapper_set_scope(Remapper* remapper, InputSystem* input, bool game);

// CORE DEVICE's row among the core's devices for the port (`ids`, `count`):
// the one the core has now (`current`), else `count`.
uint32_t remapper_device_index(const uint32_t* ids, uint32_t count, uint32_t current);

// A controller connecting, disconnecting or changing (Andrés, 2026-12-04):
// during a game only the small card (the ports' tabs rise), nothing opens
// (not PORT MANAGER, not MAP CONTROLLER's offer, not the remapper); while the
// remapper is open another controller's events are ignored, no card either
// (one controller is being mapped). Without a game, as before.
struct RemapperEventRule
{
    bool card = true;        // the ports' tabs may rise
    bool may_open = true;    // something may open for it (PORT MANAGER, MAP CONTROLLER's offer)
};
RemapperEventRule remapper_controller_event(const Remapper* remapper, bool game_running, uint32_t controller);

// Every frame after input_update: the wizard (its end and INTRO's BACK: the
// menu; CANCEL held: closed), and the controller gone (closed).
void remapper_update(Remapper* remapper, InputSystem* input, uint64_t now_ms, uint64_t close_ms);

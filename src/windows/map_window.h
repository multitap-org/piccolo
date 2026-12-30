#pragma once

// MAP CONTROLLER (milestone 3, step 5c): a modal that maps a controller as
// it is, Steam style: a small wizard, its controller drawing always in the
// same place, a page indicator above its buttons, the buttons at the bottom.
//
//   OFFER    NEW CONTROLLER DETECTED the first time one is used (or when SDL
//            doesn't know it): MAP (or any button on it) / NOT NOW (15 s).
//   STEP 1   CONTROLLER TYPE: LABELS and LAYOUT (layouts/<Labels>/<layout>.cfg,
//            preselected from its profile or SDL's type) and its HOTKEY MODE.
//            START (10 s untouched) / SKIP (keep its type: only for a pad that
//            is already mapped) / CANCEL.
//   STEP 2   CONTROLLER BUTTONS: where each button is (the SDL mapping).
//            BACK / START (10 s) / SKIP (keep SDL's mapping) / CANCEL; then
//            each button lit on the drawing, held HOLD TO BIND (a ring closes).
//   STEP 3   USER INTERFACE: the button for each of its controls (navigate,
//            pages, accept, back, main menu, HOTKEY ENABLE, quick menu),
//            wherever it is, but one STEP 2 mapped. BACK / START / SKIP /
//            CANCEL, then held like STEP 2's. MAIN MENU also becomes HOTKEY
//            ENABLE + that button.
//   STEP 4   EXTRA BUTTONS (only from SETTINGS > INPUT > DEVICES > MAP...),
//            in parts, each entered like a step: its question (BACK / YES /
//            NO (15 s) / CANCEL), then on YES its inputs held like STEP 2's:
//            GUIDE / HOME; the paddles (left, right, left, right, the pad
//            drawn from behind); L4 / R4; other buttons (until none comes,
//            small squares under the drawing: 6, or 4 when L4 / R4 use SDL's
//            misc5 / misc6).
//   SUMMARY  what changes; RESTART / CANCEL / FINISH.
//
// While a step takes its inputs: BACK (the previous input), RESET (the
// step's first input again), SKIP (this input; by itself after TIME TO
// PRESS for an optional one). A wizard BACK goes back a whole step.
//
// Nothing is kept until FINISH: the SDL mapping is given to SDL as it is
// made (the later steps need the controller to work), and CANCEL (or any way
// out) puts SDL's mapping back as it was. FINISH writes the controller's
// profile (input.cfg): its mapping, type, hotkey mode and interface
// buttons. While inputs are taken the input router is suspended.
//
// A controller SDL doesn't know can't drive the interface: any button on it
// is the main button on OFFER, STEP 1 and the steps' first pages.
//
// Split like every window: map_window_update follows the mapper (a step's
// inputs done, the controller gone) and polls the controller's own buttons,
// map_window_state fills what the window shows (no GUI), map_window_draw
// draws the page and records the button pressed, and map_window_apply acts
// on it, on the countdowns and on the controller's press (no GUI): SDL's
// mapping, the mapper, the profile on FINISH.

#include <cstdint>
#include <string>

#include "input_bindings.h"
#include "input_layouts.h"
#include "input_sdl.h"
#include "input_sdl_mapping.h"
#include "localization.h"
#include "map_result.h"

#include "retro_ui_font.h"

enum class MapStage
{
    closed,
    offer,
    type,              // STEP 1
    intro_buttons,     // STEP 2's first page
    mapping,           // STEP 2's inputs, then STEP 3's
    intro_interface,   // STEP 3's first page (the mapper waits meanwhile)
    extras_guide,      // STEP 4's questions (from SETTINGS only), MAP_EXTRAS_PARTS of them
    extras_paddles,
    extras_shoulders,
    extras_others,
    extras_mapping,    // STEP 4's inputs
    summary,
};

constexpr uint32_t MAP_EXTRAS_PARTS = 4;

struct MapWindow
{
    MapStage       stage = MapStage::closed;
    uint32_t       joystick_id = 0;
    std::string    name;
    std::string    guid;
    bool           needed = false;           // SDL doesn't know it: unusable until mapped
    bool           offered = false;          // came as NEW CONTROLLER DETECTED (else MAP CONTROLLER, from DEVICES)
    std::string    layout = "Generic/generic";   // STEP 1's pick (an InputLayout id)
    InputHotkeyMode hotkey_mode = InputHotkeyMode::hold;
    std::string    initial_layout;           // what it opened with (RESTART)
    InputHotkeyMode initial_hotkey_mode = InputHotkeyMode::hold;
    uint64_t       offer_started_ms = 0;
    uint64_t       page_started_ms = 0;      // the current page's countdown
    uint64_t       press_ms = 5000;          // INPUT TIMEOUT: how long an input waits for a press (the app sets it each frame)
    MapStage       drawn_stage = MapStage::closed;   // the page drawn last (to notice entering one)

    // What FINISH keeps.
    bool           skip_type = false;        // STEP 1 skipped: its type and hotkey mode stay
    bool           skip_buttons = false;     // STEP 2 skipped: SDL's mapping stays (STEP 3 finds its buttons there)
    bool           roles_done = false;       // STEP 3 done (not skipped)
    InputSource    role_sources[MAP_RESULT_ROLES_MAX] = {};
    std::string    pending_mapping;          // the SDL mapping made ("" = SDL's stays)
    std::string    original_mapping;         // SDL's when it opened ("" = none): CANCEL puts it back
    bool           mapping_changed = false;  // SDL has pending_mapping now
    bool           interface_intro_done = false;   // STEP 3's first page was shown
    MapStage       extras_part = MapStage::closed;   // STEP 4: the part being mapped (its question's stage)
    uint32_t       extras_mapped[MAP_EXTRAS_PARTS] = {};   // STEP 4: how many extras each part took (asked again: only the last time)
    bool           shoulders_mapped = false; // L4 / R4 mapped as the extra shoulders (FINISH names them)
    uint32_t       others_total = 0;         // other buttons this part can take (4, or 6 when misc5 / misc6 are free)

    InputSdlMapper mapper;
    InputSdlPress  press;                    // any button on it: the page's main button (it can't drive the interface)
    MapStage       press_stage = MapStage::closed;   // the page `press` last looked from (a new page waits for a release)
    bool           profiles_dirty = false;   // FINISH (or NOT NOW) changed a profile: save input.cfg
    std::string    result;                   // "<name>: MAPPED" for the status line, once
    bool           take_focus = false;       // just opened: come to the front once (every frame would close its lists)
    bool           pressed = false;          // this frame, any button on it (map_window_update, on pages it answers)
};

struct MapWindowState
{
    const Localization* strings = nullptr;
    const InputLayouts* layouts = nullptr;   // LABELS and LAYOUT's lists, the drawing's layout
    uint64_t            now_ms = 0;          // the countdowns
    bool                is_gamepad = false;  // SDL knows it: SKIP allowed (STEP 1, STEP 2)
};

enum class MapWindowPress
{
    none,
    map,          // OFFER: MAP
    not_now,      // OFFER: NOT NOW
    start,        // a first page's START
    skip,         // a first page's SKIP
    back,         // a page's BACK (the previous step)
    yes,          // a STEP 4 question: YES
    no,           // a STEP 4 question: NO
    step_back,    // while a step takes its inputs: BACK (the previous input)
    step_reset,   // RESET (the step's first input)
    step_skip,    // SKIP (this input)
    restart,      // SUMMARY: RESTART
    finish,       // SUMMARY: FINISH
    cancel,       // CANCEL (any page): nothing kept
};

struct MapWindowAction
{
    MapWindowPress press = MapWindowPress::none;
    bool           drawn = false;   // the page showed (its countdowns and the controller's press count only then)
};

// The OFFER for a controller (by its SDL joystick id). `needed`: SDL doesn't
// know it, so it can't be used unmapped.
void map_window_offer(MapWindow* window, uint32_t joystick_id, bool needed, const InputLayouts* layouts,
                      const InputSystem* input, uint64_t now_ms);

// Straight to STEP 1 (DEVICES > MAP...). The type and hotkey mode start as
// the controller's profile has them (or SDL's guess).
void map_window_open(MapWindow* window, uint32_t joystick_id, const InputLayouts* layouts, const InputSystem* input);

// Gives up (CANCEL, Escape, the controller went away): SDL's mapping as it
// was, nothing kept; the router comes back.
void map_window_close(MapWindow* window, InputSystem* input);

bool map_window_open_now(const MapWindow* window);

// Before the state, every frame: the mapper followed, the controller's own
// press polled.
void map_window_update(MapWindow* window, InputSystem* input, uint64_t now_ms);
void map_window_state(MapWindowState* state, const MapWindow* window, const Localization* strings,
                      const InputLayouts* layouts, uint64_t now_ms);
void map_window_draw(MapWindow* window, const MapWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                     MapWindowAction* action);
// The press, the countdowns and the controller's press, on the page shown.
void map_window_apply(MapWindow* window, const MapWindowAction* action, InputSystem* input,
                      const Localization* strings, const InputLayouts* layouts, uint64_t now_ms);

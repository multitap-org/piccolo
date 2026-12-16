#pragma once

// HOLD START TO REMAP's decision with no GUI (Andrés, 2026-11-21; piccolo-agents
// design-notes "HOLD START TO REMAP as a widget", mockups
// docs/mockups/widgets/remap-*.png). The widget (remap_widget.h) shows a card
// for each controller this asks about; everything decided is here:
//
//   - Asked for each local controller on a port that plays a core's device
//     with no decided InputCoreProfile (the game's, else the core's): the
//     same rule as the old prompt. Network pads remap on their own device
//     (not designed yet); headless: no cards (nobody sees them).
//   - No pause, input untouched (a HUD): the game sees the button too.
//   - REMAP (a hotkey binding the router never fires, START by default)
//     held 1 s by that controller (or a finger, the mouse, on its card) opens the remapper's wizard for that port
//     and controller (remap_wizard.h; Andrés, 2026-12-02).
//   - 5 s without it: the RetroPad is kept and remembered as decided.
//     The countdown runs only in GAME (elsewhere the button is the UI's) and
//     stops while the button is held.
//   - Each controller on each port is asked once per game.
//
// The router's profile lookups allocate, so the ports are scanned again only
// when who plays where (or a port's device) changes, when a game starts and
// when the player is back in GAME; a summary compared every frame tells.

#include <cstdint>
#include <vector>

#include "input_bindings.h"
#include "input_hold.h"

constexpr uint64_t REMAP_PROMPT_ASK_MS = 5000;    // untouched this long: the RetroPad is kept
constexpr uint64_t REMAP_PROMPT_HOLD_MS = INPUT_LONG_PRESS_MS;   // REMAP held this long opens the remap (also the pairing card's accept hold)

struct RemapCard
{
    char      label[64] = {};   // the controller's name, taken when the card appeared (a long one wraps on the card)
    uint32_t  controller = 0;
    uint32_t  port = 0;
    uint64_t  since_ms = 0;     // when it appeared
    uint64_t  counted_ms = 0;   // of REMAP_PROMPT_ASK_MS, counted in GAME while not held
    InputHold hold;
    bool      debug = false;    // from the debug window: kept by scans, never remembers a RetroPad
};

struct RemapPrompt
{
    std::vector<RemapCard> cards;      // reserved at create: never grown past INPUT_PORT_COUNT * 4
    std::vector<uint64_t>  answered;   // controller * INPUT_PORT_COUNT + port already asked this game
    uint64_t summary = 0;              // who plays where, as last scanned
    bool     scan = true;              // scan again on the next update
    uint64_t last_ms = 0;
    int32_t  finger_card = -1;         // the card a finger or the mouse holds (the frontend's, each frame); -1: none
};

// What the update decided for the frontend to do.
struct RemapPromptResult
{
    bool     open_remap = false;   // REMAP held: open the remapper's wizard on this remap
    uint32_t port = 0;
    uint32_t controller = 0;
    bool     save = false;         // a RetroPad was remembered: save input.cfg
};

void remap_prompt_create(RemapPrompt* prompt);

// A game started (or stopped): nothing asked yet, scan again.
void remap_prompt_game_started(RemapPrompt* prompt);

// The player is back in GAME (a remap may have been decided meanwhile).
void remap_prompt_rescan(RemapPrompt* prompt);

// Every frame after input_update. `in_game`: GAME mode (the countdown and the
// hold run); `headless`: no cards at all.
RemapPromptResult remap_prompt_update(RemapPrompt* prompt, InputSystem* input, bool game_running, bool in_game,
                                      bool headless, uint64_t now_ms);

// The debug window's WIDGETS: a card for port 1's first controller whatever
// its remap (holding REMAP opens it; the countdown remembers nothing), named
// `label` when not null (a long name: the card's title wraps). False when no
// controller is on port 1.
bool remap_prompt_debug_card(RemapPrompt* prompt, const InputSystem* input, const char* label, uint64_t now_ms);

#pragma once

// HOLD START TO REMAP's HUD cards (Andrés, 2026-11-21; piccolo-agents
// design-notes "HOLD START TO REMAP as a widget", mockups
// docs/mockups/widgets/remap-*.png):
//
//   +-[PORT 1] NEW: SN30 PRO --- 4-+     a notification card, bottom right,
//   | [START]o REMAP                |     one per controller whose remap for
//   +=========-------------------- -+     the running core isn't decided
//
// Which controllers are asked, the countdown and the hold are the prompt's
// (remap_prompt.h); this only draws its cards: the controller's name, the
// seconds left, REMAP's button as INPUT names it, the hold filling its ring
// (hud_action.h; `touch`: the finger's words instead, a finger on the card
// holding it as REMAP's button does).

#include <cstdint>

#include "remap_prompt.h"

struct HudStack;
struct InputLayouts;
struct InputSdl;
struct Localization;

// The prompt's cards, into the frame's HUD stack.
void remap_widget_add_hud(const RemapPrompt* prompt, const InputSystem* input, const InputSdl* sdl,
                          const InputLayouts* layouts, const Localization* strings, bool touch, HudStack* stack, uint64_t now_ms);

#pragma once

// A HUD card's action, the same on every card that has one (Andrés,
// 2026-12-16): the title line says what happened, the second line is what a
// hold does there.
//
//   +-[GBA 1] REQUESTING LINK CABLE ----- 8-+
//   | o [START] ACCEPT                      |    buttons: its hold ring, the key, the verb
//   +=================----------------------+
//   | o TAP AND HOLD HERE TO ACCEPT         |    touch: the ring, the words
//
// The ring is retroui's hold ring (before the key or the words, in the
// accent color; solid at rest, filling while held), as on every held action;
// no "HOLD" words. A finger or the mouse held on
// the card holds it too, on every device (hud_view_finger_hold): the press
// ids below say which card it is.

#include <cstdint>

struct HudCard;
struct Localization;

constexpr uint32_t HUD_PRESS_LINK = 1;    // the link cable's request card (app_link_ui)
constexpr uint32_t HUD_PRESS_PAIR = 2;    // a pairing request's card (pair_window)
constexpr uint32_t HUD_PRESS_JOIN = 3;    // a LAN ask to join's card (guest_window)
constexpr uint32_t HUD_PRESS_REMAP = 16;  // + the card's index: HOLD START TO REMAP's cards (remap_widget)

enum class HudAction
{
    accept,
    remap,
};

// The card's second line: `key` (the button, as INPUT names it) and the
// verb, or with `touch` (a touch screen, no pad or keyboard driving) the
// finger's words; the ring filled by `fill` (0..1); held by a finger as
// `press_id`.
void hud_action_line(HudCard* card, const Localization* strings, HudAction action, const char* key, bool touch, float fill,
                     uint32_t press_id);

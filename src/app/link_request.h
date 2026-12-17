#pragma once

// The link request card (EXPERIMENTAL, MENU > DEBUG > EXPERIMENTAL FEATURES;
// Andrés, 2026-12-16; mockup piccolo-agents docs/mockups/link-request):
//
//   +-[GBA 1] REQUESTING LINK CABLE ------ 8-+    a HUD card, bottom right,
//   | [START]o ACCEPT                        |    as HOLD START TO REMAP's
//   +=================-----------------------+
//
// The game tried the link cable and nobody is on it (the core says so:
// RETRO_ENVIRONMENT_EXT_LINK_WANTED, host-libretro's
// libretro_link_session_wanted counts it). Decided here, no GUI:
//
//   - The game's first try shows the card: a game may try only once and
//     then wait for the other end (Super Mario Bros. Deluxe's VS GAME clocks
//     one byte), so there is no span of tries to wait for.
//   - P1 (port 1's controllers) holding START LINK_REQUEST_HOLD_MS accepts:
//     the LINK CABLE widget opens. Other ports' START does nothing here.
//   - Left alone, the card goes when its LINK_REQUEST_CARD_MS end (counted
//     in GAME, not while START is held) and the game plays on.
//   - Once a card has gone (its time ran out, or ACCEPT and the consoles
//     later stopped), the next time the game asks shows it again (Andrés,
//     2026-12-17: Four Swords' PLEASE WAIT entered again). Only a new ask:
//     the game quiet for LINK_REQUEST_QUIET_MS since the card went, then a
//     try. A try sooner starts the quiet over, so a game that keeps polling
//     the cable gets one card, not one every few seconds.
//   - CANCEL in the widget it opened: never again until the game changes.
//   - Only while the cable takes more consoles and none runs besides the
//     game (`may_ask`), in GAME, and not over a HOLD START TO REMAP card
//     (the same START would answer both).

#include <cstdint>

#include "input_hold.h"

constexpr uint64_t LINK_REQUEST_CARD_MS = 10000;     // the card's countdown
constexpr uint64_t LINK_REQUEST_QUIET_MS = 3000;     // no try this long after a card: the next try asks again
constexpr uint64_t LINK_REQUEST_HOLD_MS = INPUT_LONG_PRESS_MS;   // START held this long accepts

struct LinkRequest
{
    uint64_t  seen = 0;            // the session's count as last read
    bool      seen_any = false;    // `seen` was read once (the first read is a baseline)
    bool      card = false;        // the card is up
    uint64_t  card_since_ms = 0;
    uint64_t  counted_ms = 0;      // of LINK_REQUEST_CARD_MS
    uint64_t  card_gone_ms = 0;    // when the last card went, or the last try since (0: none yet)
    bool      silenced = false;    // CANCEL: not again this game
    InputHold hold;
    bool      debug = false;       // MENU > DEBUG's card: no game needed, accepting opens the preview
    uint64_t  last_ms = 0;
};

struct LinkRequestInput
{
    uint64_t wanted = 0;       // libretro_link_session_wanted
    bool     may_ask = false;  // a game runs, the cable takes more consoles, none runs besides it
    bool     in_game = false;  // GAME: no menu or widget up
    bool     blocked = false;  // a HOLD START TO REMAP card is up
    bool     start_held = false;   // P1's START
    uint64_t now_ms = 0;
};

// What the update decided.
struct LinkRequestResult
{
    bool accepted = false;   // START held: open the LINK CABLE widget (the card is gone)
};

// A game started or stopped: nothing asked yet, not silenced; the session's
// count as it stands is the baseline.
void link_request_game_changed(LinkRequest* request);

// Every frame, after input_update.
LinkRequestResult link_request_update(LinkRequest* request, const LinkRequestInput* input);

// CANCEL in the widget the card opened: never again this game.
void link_request_silence(LinkRequest* request);

// MENU > DEBUG: the card now, whatever the game does.
void link_request_debug_card(LinkRequest* request, uint64_t now_ms);

// The card's seconds left (rounded up), its countdown bar (1..0) and START's
// fill (0..1) for drawing.
uint32_t link_request_seconds_left(const LinkRequest* request);
float    link_request_bar(const LinkRequest* request);
float    link_request_hold_fill(const LinkRequest* request, uint64_t now_ms);

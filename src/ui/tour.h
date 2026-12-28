#pragma once

// The first start's tour (Andrés, 2026-12-28; mockup docs/mockups/help): an
// arrow over the whole screen that goes from one thing to the next and says
// what each one is. One tour with no game, another with the first game, and
// the phone's of both. Here what they say and where the card goes, no GUI:
// tour_widget.h draws it, app_tour.h runs it.

#include <cstddef>
#include <cstdint>

#include "input_bindings.h"
#include "localization.h"
#include "menus.h"
#include "piccolo_text.h"

enum class TourName
{
    open,         // no game: the menus
    play,         // the first game
    phone_open,
    phone_play,
};

// What the arrow points at.
enum class TourTarget
{
    none,          // nothing: the card is in the middle
    menu_bar,
    menu_item,     // `item`, in its open menu
    guide,         // the button guide
    tabs,          // the ports' tabs
    phone_menu,    // HOME's ☰
    phone_rotate,
    phone_load,    // HOME's LOAD GAME
    phone_item,    // `item`, in the ☰ panel
    pad,           // the touch controls
    squares,       // the overlay's four buttons
};

constexpr uint32_t TOUR_KEYS_MAX = 3;
constexpr uint32_t TOUR_STEPS_MAX = 6;

// A text and the keys its %s name, in order (count: none).
struct TourText
{
    Str         text = Str::count;
    InputAction keys[TOUR_KEYS_MAX] = {InputAction::count, InputAction::count, InputAction::count};
};

struct TourStep
{
    Str        title = Str::count;
    TourText   words;
    TourText   pad;                 // while a gamepad drives; no text: `words`
    Str        plain = Str::count;  // when one of the keys isn't bound to anything
    bool       ring = false;        // and what the hold ring means
    TourTarget target = TourTarget::none;
    MenuAction item = MenuAction::none;
};

const TourStep* tour_steps(TourName name, uint32_t* count);
bool tour_over_game(TourName name);

const TourText* tour_step_words(const TourStep* step, bool pad);
// The text whole. `names`: its keys', as they go in it ("": not bound);
// `ring`: the hold ring's glyph.
void tour_step_text(const Localization* strings, const TourStep* step, bool pad, const char* const names[TOUR_KEYS_MAX],
                    const char* ring, char* out, size_t out_size);

// --- Where things go (retro pixels) -----------------------------------------

struct TourBox
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

enum class TourArrow
{
    none,
    up,     // the card is under the target
    down,   // ...over it
    left,   // ...at its right
};

struct TourPlace
{
    TourBox   card;
    TourArrow arrow = TourArrow::none;
    TourBox   arrow_box;
};

constexpr float TOUR_CARD_WIDTH = 236.0f;
constexpr float TOUR_ARROW_WIDTH = 16.0f;   // across it...
constexpr float TOUR_ARROW_LENGTH = 24.0f;

// How wide the card is on a screen this wide.
float tour_card_width(float screen_width);
// The card (as tall as `card_height`) and its arrow for `target` (nullptr:
// none). `beside`: at the target's right, so an open menu can still be read.
TourPlace tour_place(float screen_width, float screen_height, const TourBox* target, bool beside, float card_height);

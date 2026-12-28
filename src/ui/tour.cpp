#include "tour.h"

#include <cmath>
#include <cstdio>

// ---------------------------------------------------------------------------
// What each tour says

static const TourStep OPEN_STEPS[] = {
    {.title = Str::tour_welcome_title, .words = {.text = Str::tour_welcome}},
    {.title = Str::help_menu_bar_name,
     .words = {.text = Str::tour_bar, .keys = {InputAction::ui_accept, InputAction::count, InputAction::count}},
     .pad = {.text = Str::tour_bar_pad, .keys = {InputAction::ui_accept, InputAction::count, InputAction::count}},
     .plain = Str::tour_bar_plain,
     .target = TourTarget::menu_bar},
    {.title = Str::tour_cores_title, .words = {.text = Str::tour_cores}, .target = TourTarget::menu_item, .item = MenuAction::cores},
    {.title = Str::tour_load_title, .words = {.text = Str::tour_load}, .target = TourTarget::menu_item, .item = MenuAction::load_game},
    {.title = Str::tour_guide_title,
     .words = {.text = Str::tour_guide},
     .pad = {.text = Str::tour_guide_pad},
     .ring = true,
     .target = TourTarget::guide},
    {.title = Str::help_title,
     .words = {.text = Str::tour_help, .keys = {InputAction::hotkey_help, InputAction::count, InputAction::count}},
     .pad = {.text = Str::tour_help_plain},
     .plain = Str::tour_help_plain,
     .target = TourTarget::menu_item,
     .item = MenuAction::help},
};

static const TourStep PLAY_STEPS[] = {
    {.title = Str::tour_players_title,
     .words = {.text = Str::tour_players, .keys = {InputAction::pad_start, InputAction::count, InputAction::count}},
     .plain = Str::tour_players_plain,
     .target = TourTarget::tabs},
    {.title = Str::tour_back_title,
     .words = {.text = Str::tour_back, .keys = {InputAction::hotkey_menu, InputAction::count, InputAction::count}},
     .plain = Str::tour_back_plain,
     .target = TourTarget::menu_item,
     .item = MenuAction::resume},
    {.title = Str::tour_save_title,
     .words = {.text = Str::tour_save,
               .keys = {InputAction::hotkey_save_state, InputAction::hotkey_load_state, InputAction::hotkey_slots}},
     .pad = {.text = Str::tour_save_pad,
             .keys = {InputAction::hotkey_enable, InputAction::hotkey_save_state, InputAction::hotkey_load_state}},
     .plain = Str::tour_save_plain,
     .target = TourTarget::menu_item,
     .item = MenuAction::save_slots},
    {.title = Str::tour_controls_title,
     .words = {.text = Str::tour_controls},
     .target = TourTarget::menu_item,
     .item = MenuAction::game_controls},
};

static const TourStep PHONE_OPEN_STEPS[] = {
    {.title = Str::tour_welcome_title, .words = {.text = Str::tour_welcome}},
    {.title = Str::tour_phone_menu_title, .words = {.text = Str::tour_phone_menu}, .target = TourTarget::phone_menu},
    {.title = Str::tour_cores_title, .words = {.text = Str::tour_cores}, .target = TourTarget::phone_item, .item = MenuAction::cores},
    {.title = Str::tour_load_title, .words = {.text = Str::tour_phone_load}, .target = TourTarget::phone_load},
    {.title = Str::quick_menu_rotate, .words = {.text = Str::tour_phone_rotate}, .target = TourTarget::phone_rotate},
    {.title = Str::help_title, .words = {.text = Str::tour_help_plain}, .target = TourTarget::phone_item, .item = MenuAction::help},
};

static const TourStep PHONE_PLAY_STEPS[] = {
    {.title = Str::tour_pad_title, .words = {.text = Str::tour_pad}, .target = TourTarget::pad},
    {.title = Str::help_squares_title, .words = {.text = Str::help_squares}, .target = TourTarget::squares},
};

const TourStep* tour_steps(TourName name, uint32_t* count)
{
    switch (name)
    {
    case TourName::open:
        *count = static_cast<uint32_t>(sizeof(OPEN_STEPS) / sizeof(OPEN_STEPS[0]));
        return OPEN_STEPS;
    case TourName::play:
        *count = static_cast<uint32_t>(sizeof(PLAY_STEPS) / sizeof(PLAY_STEPS[0]));
        return PLAY_STEPS;
    case TourName::phone_open:
        *count = static_cast<uint32_t>(sizeof(PHONE_OPEN_STEPS) / sizeof(PHONE_OPEN_STEPS[0]));
        return PHONE_OPEN_STEPS;
    case TourName::phone_play:
        break;
    }
    *count = static_cast<uint32_t>(sizeof(PHONE_PLAY_STEPS) / sizeof(PHONE_PLAY_STEPS[0]));
    return PHONE_PLAY_STEPS;
}

bool tour_over_game(TourName name)
{
    return name == TourName::play || name == TourName::phone_play;
}

const TourText* tour_step_words(const TourStep* step, bool pad)
{
    return pad && step->pad.text != Str::count ? &step->pad : &step->words;
}

void tour_step_text(const Localization* strings, const TourStep* step, bool pad, const char* const names[TOUR_KEYS_MAX],
                    const char* ring, char* out, size_t out_size)
{
    const TourText* words = tour_step_words(step, pad);
    Str text = words->text;
    for (uint32_t k = 0; k < TOUR_KEYS_MAX; k++)
    {
        if (words->keys[k] != InputAction::count && names[k][0] == '\0')
        {
            text = step->plain;
        }
    }
    char said[384] = {};
    std::snprintf(said, sizeof(said), piccolo_text(strings, text), names[0], names[1], names[2]);
    if (!step->ring)
    {
        std::snprintf(out, out_size, "%s", said);
        return;
    }
    std::snprintf(out, out_size, "%s\n%s %s", said, ring, piccolo_text(strings, Str::tour_ring));
}

// ---------------------------------------------------------------------------
// Where things go: the mockup's distances

constexpr float EDGE = 7.0f;           // the card from the screen's sides
constexpr float BAR_ROOM = 22.0f;      // beside a menu: under the bar...
constexpr float GUIDE_ROOM = 20.0f;    // ...and over the button guide
constexpr float ARROW_GAP = 5.0f;      // from the target to the arrow
constexpr float CARD_GAP = 34.0f;      // ...to the card, the arrow and its nod between them
constexpr float BESIDE_ARROW_GAP = 7.0f;
constexpr float BESIDE_CARD_GAP = 38.0f;
constexpr float SCREEN_GAP = 4.0f;     // the least over and under the card
constexpr float WIDE_TARGET = 300.0f;  // wider than this, the arrow is near its left end
constexpr float WIDE_ARROW_X = 70.0f;

static float clamp(float value, float least, float most)
{
    return std::fmax(least, std::fmin(most, value));
}

float tour_card_width(float screen_width)
{
    return std::fmin(TOUR_CARD_WIDTH, screen_width - 2.0f * EDGE);
}

TourPlace tour_place(float screen_width, float screen_height, const TourBox* target, bool beside, float card_height)
{
    TourPlace place;
    TourBox* card = &place.card;
    card->width = tour_card_width(screen_width);
    card->height = card_height;
    card->x = std::floor((screen_width - card->width) * 0.5f);
    card->y = std::floor((screen_height - card_height) * 0.5f);
    if (target == nullptr)
    {
        return place;
    }
    float right = target->x + target->width;
    float bottom = target->y + target->height;
    if (beside && right + BESIDE_CARD_GAP + card->width <= screen_width - EDGE)
    {
        float middle = target->y + target->height * 0.5f;
        place.arrow = TourArrow::left;
        place.arrow_box = {right + BESIDE_ARROW_GAP, std::floor(middle - TOUR_ARROW_WIDTH * 0.5f), TOUR_ARROW_LENGTH, TOUR_ARROW_WIDTH};
        card->x = right + BESIDE_CARD_GAP;
        card->y = std::floor(clamp(middle - card_height * 0.5f, BAR_ROOM, screen_height - card_height - GUIDE_ROOM));
        return place;
    }
    bool under = bottom + CARD_GAP + card_height < screen_height - SCREEN_GAP;
    bool over = target->y - CARD_GAP - card_height >= SCREEN_GAP;
    if (!under && !over)
    {
        return place;   // a target as big as the screen: outlined, the card in the middle
    }
    float arrow_x = target->width > WIDE_TARGET ? target->x + WIDE_ARROW_X : target->x + target->width * 0.5f;
    arrow_x = clamp(arrow_x, 12.0f, screen_width - 12.0f);
    place.arrow = under ? TourArrow::up : TourArrow::down;
    place.arrow_box = {std::floor(arrow_x - TOUR_ARROW_WIDTH * 0.5f),
                       under ? bottom + ARROW_GAP : target->y - ARROW_GAP - TOUR_ARROW_LENGTH, TOUR_ARROW_WIDTH, TOUR_ARROW_LENGTH};
    card->x = std::floor(clamp(arrow_x - card->width * 0.5f, EDGE, screen_width - card->width - EDGE));
    card->y = under ? bottom + CARD_GAP : target->y - CARD_GAP - card_height;
    return place;
}

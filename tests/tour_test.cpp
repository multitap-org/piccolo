// The first start's tour (tour.h), no GUI: every step's text with its keys in
// it, in English and Spanish, and the card whole on the screen and clear of
// what it explains.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "localization.h"
#include "piccolo_text.h"
#include "test_check.h"
#include "tour.h"

static const TourName TOURS[] = {TourName::open, TourName::play, TourName::phone_open, TourName::phone_play};

static bool has(const char* text, const char* part)
{
    return std::strstr(text, part) != nullptr;
}

// Every step says something, with the keys or without them.
static void check_texts(const Localization* strings, const char* language)
{
    const char* const keys[TOUR_KEYS_MAX] = {"K1", "K2", "K3"};
    const char* const none[TOUR_KEYS_MAX] = {"", "", ""};
    for (uint32_t t = 0; t < sizeof(TOURS) / sizeof(TOURS[0]); t++)
    {
        TourName name = TOURS[t];
        uint32_t count = 0;
        const TourStep* steps = tour_steps(name, &count);
        check(count > 0 && count <= TOUR_STEPS_MAX, "a tour's steps fit the widget");
        for (uint32_t s = 0; s < count; s++)
        {
            for (uint32_t pad = 0; pad < 2; pad++)
            {
                const TourText* words = tour_step_words(&steps[s], pad == 1);
                char text[512] = {};
                tour_step_text(strings, &steps[s], pad == 1, keys, "o", text, sizeof(text));
                bool named = true;
                for (uint32_t k = 0; k < TOUR_KEYS_MAX; k++)
                {
                    named = named && (words->keys[k] == InputAction::count || has(text, keys[k]));
                }
                char what[96] = {};
                std::snprintf(what, sizeof(what), "%s: tour %u step %u says its keys", language, static_cast<uint32_t>(name), s);
                check(text[0] != '\0' && named && !has(text, "%"), what);
                tour_step_text(strings, &steps[s], pad == 1, none, "o", text, sizeof(text));
                std::snprintf(what, sizeof(what), "%s: tour %u step %u with nothing bound", language, static_cast<uint32_t>(name), s);
                check(text[0] != '\0' && !has(text, "%") && !has(text, "  "), what);
                check(has(text, "\no ") == steps[s].ring, "the ring's sentence, where there is one");
            }
        }
    }
}

static bool inside(const TourBox* box, float width, float height)
{
    return box->x >= 0.0f && box->y >= 0.0f && box->x + box->width <= width && box->y + box->height <= height;
}

static bool apart(const TourBox* a, const TourBox* b)
{
    return a->x + a->width <= b->x || b->x + b->width <= a->x || a->y + a->height <= b->y || b->y + b->height <= a->y;
}

struct Case
{
    const char* name;
    float       width;
    float       height;
    TourBox     target;
    bool        beside;
    TourArrow   arrow;
};

static const Case CASES[] = {
    {"the menu bar", 640.0f, 360.0f, {0.0f, 0.0f, 640.0f, 15.0f}, false, TourArrow::up},
    {"a menu's item", 640.0f, 360.0f, {40.0f, 60.0f, 140.0f, 13.0f}, true, TourArrow::left},
    {"a menu's last item", 640.0f, 360.0f, {40.0f, 300.0f, 140.0f, 13.0f}, true, TourArrow::left},
    {"a menu's item in a narrow window", 320.0f, 240.0f, {40.0f, 60.0f, 140.0f, 13.0f}, true, TourArrow::up},
    {"the button guide", 640.0f, 360.0f, {470.0f, 346.0f, 170.0f, 14.0f}, false, TourArrow::down},
    {"the ports' tabs", 640.0f, 360.0f, {0.0f, 330.0f, 150.0f, 30.0f}, false, TourArrow::down},
    {"a phone's button at the corner", 195.0f, 422.0f, {170.0f, 0.0f, 24.0f, 24.0f}, false, TourArrow::up},
    {"a phone's LOAD GAME", 195.0f, 422.0f, {8.0f, 380.0f, 180.0f, 30.0f}, false, TourArrow::down},
    {"touch controls all over a phone on its side", 422.0f, 195.0f, {0.0f, 20.0f, 422.0f, 175.0f}, false, TourArrow::none},
};

static void check_places()
{
    for (uint32_t c = 0; c < sizeof(CASES) / sizeof(CASES[0]); c++)
    {
        const Case* now = &CASES[c];
        TourPlace place = tour_place(now->width, now->height, &now->target, now->beside, 90.0f);
        check(place.arrow == now->arrow, now->name);
        check(inside(&place.card, now->width, now->height), "the card is whole on the screen");
        if (place.arrow != TourArrow::none)
        {
            check(inside(&place.arrow_box, now->width, now->height), "... its arrow too");
            check(apart(&place.card, &now->target) && apart(&place.arrow_box, &now->target) && apart(&place.card, &place.arrow_box),
                  "... and neither covers what it explains");
        }
    }
    TourPlace middle = tour_place(640.0f, 360.0f, nullptr, false, 90.0f);
    check(middle.arrow == TourArrow::none && middle.card.x == 202.0f && middle.card.y == 135.0f, "nothing to point at: the card in the middle");
}

int main(int argc, char** argv)
{
    Localization strings;
    check(localization_init(&strings, piccolo_strings_table(), text_id(Str::count)), "the texts load");
    check_texts(&strings, "English");
    std::string spanish = std::string(argc > 1 ? argv[1] : ".") + "/lang/es.po";
    check(localization_load_po(&strings, spanish.c_str(), "es"), "Spanish loads");
    check_texts(&strings, "Spanish");
    check_places();
    return test_result("tour");
}

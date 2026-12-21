// STATISTICS' numbers and its card (fps_meter.h): what a second counts, what
// each level says, when a line turns amber or red. No window.

#include "fps_meter.h"

#include <cstdio>
#include <cstring>

static int failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAILED: %s\n", what);
        failures++;
    }
}

constexpr uint64_t FRAME_NS = 16666667;

// A second and a bit at 60 Hz, 6 ms of work each; `late`: one frame of 50 ms in it.
static void play(FpsMeter* meter, bool late)
{
    FpsMeterLoop loop = {};
    loop.now_ns = 1000000000;
    loop.work_ns = 6000000;
    loop.core_frames = 1;
    loop.caught_up = 100;   // from before: not this second's
    for (uint32_t i = 0; i < 62; i++)
    {
        fps_meter_loop(meter, &loop);
        bool slow = late && i == 30;
        loop.now_ns += slow ? 3 * FRAME_NS : FRAME_NS;
        loop.caught_up += slow ? 2 : 0;
        loop.missed += slow ? 2 : 0;
    }
}

static const FpsMeterLine* line_of(const FpsMeterCard* card, const char* label)
{
    for (uint32_t i = 0; i < card->line_count; i++)
    {
        if (std::strcmp(card->lines[i].label, label) == 0)
        {
            return &card->lines[i];
        }
    }
    return nullptr;
}

static bool says(const FpsMeterCard* card, const char* label, const char* text)
{
    const FpsMeterLine* line = line_of(card, label);
    return line != nullptr && std::strcmp(line->text, text) == 0;
}

static void test_levels()
{
    FpsMeterFacts facts = {};
    facts.target_fps = 60.0;
    facts.period_ms = 1000.0 / 60.0;
    facts.audio_queued_ms = 62;
    facts.audio_target_ms = 64;
    facts.audio_automatic = true;
    facts.frame_delay_ms = 4;
    FpsMeterWords words = {};
    FpsMeterCard card;
    FpsMeter meter;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(std::strcmp(card.title, "... FPS") == 0 && card.line_count == 0 && card.columns == 0, "nothing counted yet");

    play(&meter, false);
    fps_meter_card(&meter, FpsMeterLevel::fps, &facts, &words, &card);
    check(std::strcmp(card.title, "60.0 FPS") == 0 && card.line_count == 0, "FPS is one number");
    fps_meter_card(&meter, FpsMeterLevel::detailed, &facts, &words, &card);
    check(card.line_count == 3 && card.columns == 0 && says(&card, "CORE", "60.0 / 60.0") && says(&card, "SCREEN", "60 HZ") &&
              says(&card, "WORK", "6.0 MS"), "DETAILED adds three");
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(card.graph_after == 3 && card.columns == FPS_METER_COLUMNS && says(&card, "AUDIO", "62 MS \xC2\xB7 AUTO 64") &&
              says(&card, "FRAME DELAY", "4 MS"), "TIMING adds the graph, the sound and the delay");
    check(card.line_count == 5 && !card.trouble, "nothing went wrong: no more lines");
    char room[32] = {};
    std::snprintf(room, sizeof(room), "%s", line_of(&card, "AUDIO")->room);
    facts.audio_queued_ms = 169;
    facts.audio_target_ms = 200;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(std::strcmp(room, line_of(&card, "AUDIO")->room) == 0 && std::strlen(room) == std::strlen(line_of(&card, "AUDIO")->text),
          "AUDIO keeps the same room under and over 100 ms");
    facts.frame_delay_automatic = true;
    facts.frame_delay_searching = true;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(says(&card, "FRAME DELAY", "4 MS \xC2\xB7 SEARCHING"), "AUTO looking for the delay");
    std::snprintf(room, sizeof(room), "%s", line_of(&card, "FRAME DELAY")->room);
    facts.frame_delay_searching = false;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(says(&card, "FRAME DELAY", "4 MS \xC2\xB7 AUTO") && std::strcmp(room, line_of(&card, "FRAME DELAY")->room) == 0,
          "AUTO once found, in the same room");
    check(line_of(&card, "LATENCY") == nullptr && card.button == nullptr, "no preset known, nothing to search: neither shows");
    facts.latency_preset = "LOWER";
    facts.frame_delay_can_search = true;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(says(&card, "LATENCY", "LOWER") && card.button != nullptr, "the preset, and OPTIMIZE");
    fps_meter_card(&meter, FpsMeterLevel::detailed, &facts, &words, &card);
    check(line_of(&card, "LATENCY") == nullptr && card.button == nullptr, "only in TIMING");
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    bool flat = true;
    for (uint32_t i = 0; i < card.columns; i++)
    {
        flat = flat && fps_meter_frame_tone(card.column_ms[i], facts.period_ms) == FpsMeterTone::normal && card.column_ms[i] > 16.0f;
    }
    check(flat, "the graph is flat");
}

static void test_trouble()
{
    FpsMeterFacts facts = {};
    facts.target_fps = 60.0;
    facts.period_ms = 1000.0 / 60.0;
    FpsMeterWords words = {};
    FpsMeterCard card;
    FpsMeter meter;
    play(&meter, true);
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(card.trouble && says(&card, "CAUGHT UP", "2") && says(&card, "MISSED", "2"), "the last second's, not the totals");
    check(line_of(&card, "UNDERRUNS") == nullptr, "and only what happened");
    check(line_of(&card, "RENDERER") == nullptr && card.graph_after == 3, "no renderer known: no line");
    facts.renderer = "VULKAN";
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(says(&card, "RENDERER", "VULKAN") && card.graph_after == 4, "the renderer, over the graph");
    uint32_t red = 0;
    for (uint32_t i = 0; i < card.columns; i++)
    {
        red += fps_meter_frame_tone(card.column_ms[i], facts.period_ms) == FpsMeterTone::bad ? 1u : 0u;
    }
    check(red >= 2 && red <= 4, "the late frame is red for as long as it lasted");
    facts.target_fps = 70.0;
    fps_meter_card(&meter, FpsMeterLevel::detailed, &facts, &words, &card);
    check(line_of(&card, "CORE")->tone == FpsMeterTone::warning, "a slow core is amber");
    facts.period_ms = 0.0;
    check(fps_meter_frame_tone(100.0f, facts.period_ms) == FpsMeterTone::normal, "no period known: no judgement");
}

static void test_period()
{
    check(fps_meter_period_ms(true, 59.7, 60.0) > 16.6 && fps_meter_period_ms(true, 59.7, 60.0) < 16.7, "with the display: its refresh");
    double phone = fps_meter_period_ms(false, 60.0, 120.0);
    check(phone > 16.6 && phone < 16.7, "a faster display than the core: the core's frame");
    check(fps_meter_period_ms(false, 60.0, 50.0) > 19.9, "a slower one: its refresh");
    check(fps_meter_period_ms(true, 60.0, 0.0) <= 0.0, "nothing known: nothing judged");

    FpsMeterFacts facts = {};
    facts.target_fps = 60.0;
    facts.period_ms = phone;
    FpsMeterWords words = {};
    FpsMeterCard card;
    FpsMeter meter;
    play(&meter, false);
    meter.work_ms = 9.6;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(!card.trouble && line_of(&card, "WORK")->tone == FpsMeterTone::normal, "120 Hz, 60 FPS, 9.6 ms: not amber");
    meter.work_ms = 14.9;
    fps_meter_card(&meter, FpsMeterLevel::timing, &facts, &words, &card);
    check(card.trouble && line_of(&card, "WORK")->tone == FpsMeterTone::warning, "14.9 ms is");
}

static void test_level_button()
{
    FpsMeterLevel level = FpsMeterLevel::fps;
    level = fps_meter_next_level(level);
    check(level == FpsMeterLevel::detailed, "FPS, then DETAILED");
    level = fps_meter_next_level(level);
    check(level == FpsMeterLevel::timing, "then TIMING");
    check(fps_meter_next_level(level) == FpsMeterLevel::fps, "then FPS again");
}

static void test_card_top()
{
    FpsMeterRect room = {10.0f, 20.0f, 300.0f, 400.0f};
    check(fps_meter_card_top(&room, 0.5f, 50.0f) == 220.0f, "a taller card keeps its top");
    check(fps_meter_card_top(&room, 0.5f, 120.0f) == 220.0f, "... and grows down");
    check(fps_meter_card_top(&room, 0.5f, 250.0f) == 170.0f, "up only as far as the bottom needs");
    check(fps_meter_card_top(&room, 1.0f, 50.0f) == 370.0f, "at the bottom it grows up");
    check(fps_meter_card_top(&room, 0.0f, 900.0f) == 20.0f, "never above the room");
}

static void test_spot()
{
    FpsMeterRect room = {10.0f, 20.0f, 200.0f, 100.0f};
    FpsMeterSpot spot = fps_meter_spot_at(&room, 110.0f, 45.0f);
    check(spot.x > 0.499f && spot.x < 0.501f && spot.y > 0.249f && spot.y < 0.251f, "a share of the room");
    spot = fps_meter_spot_at(&room, -50.0f, 900.0f);
    check(spot.x <= 0.0f && spot.y >= 1.0f, "never out of it");
    room.width = 0.0f;
    spot = fps_meter_spot_at(&room, 110.0f, 45.0f);
    check(spot.x <= 0.0f, "no room to move in");
}

int main()
{
    test_spot();
    test_card_top();
    test_period();
    test_level_button();
    test_levels();
    test_trouble();
    if (failures > 0)
    {
        return 1;
    }
    std::printf("fps meter: all checks passed\n");
    return 0;
}

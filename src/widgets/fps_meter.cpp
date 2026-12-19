#include "fps_meter.h"

#include <cmath>
#include <cstdio>

#include "retro_ui.h"
#include "stats_hud.h"

// In the retro UI's blocks.
constexpr float MARGIN       = 4.0f;    // from the screen's edges
constexpr float LINE         = 7.0f;    // a line's letters (they start one under its y)
constexpr float LABEL_GAP    = 8.0f;    // between the labels and their values
constexpr float BUTTON       = 13.0f;   // its height
constexpr float GRAPH_WIDTH  = 90.0f;
constexpr float GRAPH_HEIGHT = 18.0f;   // three periods
constexpr float GRAPH_PERIODS = 3.0f;
constexpr float DASH         = 3.0f;

constexpr uint32_t GRAPH_BAR  = 0xFF7F96C8u;
constexpr uint32_t GRAPH_WARN = 0xFFF0B840u;
constexpr uint32_t GRAPH_BAD  = 0xFFF06060u;
constexpr uint32_t GRAPH_LINE = 0x99C8D4ECu;
constexpr uint32_t BUTTON_FACE = 0xFF344A72u;
constexpr uint32_t BUTTON_HELD = STATS_HUD_CARD_EDGE;
constexpr uint32_t GRAPH_BASE = 0xFF3A4868u;

constexpr uint64_t NS_PER_SECOND = 1000000000u;

constexpr float  LATE       = 1.3f;   // periods
constexpr float  VERY_LATE  = 2.5f;
constexpr double SLOW_CORE  = 0.97;   // CORE under this share of its rate is said in amber (the web page's four bars)
constexpr double LONG_WORK  = 0.85;   // WORK over this share of a period too

void fps_meter_reset(FpsMeter* meter)
{
    *meter = FpsMeter{};
}

// Totals start again with a game: what came since, never a huge number.
static uint32_t since(uint64_t total, uint64_t from)
{
    return total > from ? static_cast<uint32_t>(total - from) : 0;
}

static void keep_time(FpsMeter* meter, uint64_t start_ns)
{
    if (meter->loop_start_ns != 0 && start_ns > meter->loop_start_ns)
    {
        meter->times_ms[meter->times_next] = static_cast<float>(start_ns - meter->loop_start_ns) / 1.0e6f;
        meter->times_next = (meter->times_next + 1) % FPS_METER_TIMES;
        meter->times_count += meter->times_count < FPS_METER_TIMES ? 1 : 0;
    }
    meter->loop_start_ns = start_ns;
}

static void start_second(FpsMeter* meter, const FpsMeterLoop* loop)
{
    meter->second_start_ns = loop->now_ns;
    meter->loops = 0;
    meter->core_frames = 0;
    meter->work_ns = 0;
    meter->caught_up_from = loop->caught_up;
    meter->missed_from = loop->missed;
    meter->underruns_from = loop->underruns;
}

void fps_meter_loop(FpsMeter* meter, const FpsMeterLoop* loop)
{
    keep_time(meter, loop->now_ns - loop->work_ns);
    if (meter->second_start_ns == 0 || loop->now_ns < meter->second_start_ns)
    {
        start_second(meter, loop);
        return;
    }
    meter->loops++;
    meter->core_frames += loop->core_frames;
    meter->work_ns += loop->work_ns > loop->wait_ns ? loop->work_ns - loop->wait_ns : 0;
    uint64_t elapsed = loop->now_ns - meter->second_start_ns;
    if (elapsed < NS_PER_SECOND)
    {
        return;
    }
    double seconds = static_cast<double>(elapsed) / static_cast<double>(NS_PER_SECOND);
    meter->core_fps = static_cast<double>(meter->core_frames) / seconds;
    meter->screen_hz = static_cast<double>(meter->loops) / seconds;
    meter->work_ms = meter->loops > 0 ? static_cast<double>(meter->work_ns) / static_cast<double>(meter->loops) / 1.0e6 : 0.0;
    meter->caught_up = since(loop->caught_up, meter->caught_up_from);
    meter->missed = since(loop->missed, meter->missed_from);
    meter->underruns = since(loop->underruns, meter->underruns_from);
    meter->has_numbers = true;
    start_second(meter, loop);
}

FpsMeterTone fps_meter_frame_tone(float ms, double period_ms)
{
    float period = static_cast<float>(period_ms);
    if (period <= 0.0f || ms <= LATE * period)
    {
        return FpsMeterTone::normal;
    }
    return ms > VERY_LATE * period ? FpsMeterTone::bad : FpsMeterTone::warning;
}

// The next line, its text still to be written.
static FpsMeterLine* add_line(FpsMeterCard* card, const char* label, FpsMeterTone tone)
{
    FpsMeterLine* line = &card->lines[card->line_count < FPS_METER_LINES ? card->line_count++ : FPS_METER_LINES - 1];
    line->label = label;
    line->text[0] = '\0';
    line->room[0] = '\0';
    line->tone = tone;
    card->trouble = card->trouble || tone != FpsMeterTone::normal;
    return line;
}

static void add_count(FpsMeterCard* card, const char* label, uint32_t count, FpsMeterTone tone)
{
    if (count > 0)
    {
        FpsMeterLine* line = add_line(card, label, tone);
        std::snprintf(line->text, sizeof(line->text), "%u", static_cast<unsigned>(count));
    }
}

// The last second's frame times in the graph's columns, the newest at the right.
static void fill_graph(const FpsMeter* meter, FpsMeterCard* card)
{
    card->columns = FPS_METER_COLUMNS;
    float ago_ms = 0.0f;
    for (uint32_t i = 0; i < meter->times_count && ago_ms < 1000.0f; i++)
    {
        float ms = meter->times_ms[(meter->times_next + FPS_METER_TIMES - 1 - i) % FPS_METER_TIMES];
        uint32_t from = static_cast<uint32_t>(ago_ms * static_cast<float>(FPS_METER_COLUMNS) / 1000.0f);
        ago_ms += ms;
        // A long frame fills every column it lasted.
        uint32_t to = static_cast<uint32_t>(std::fmin(ago_ms, 999.0f) * static_cast<float>(FPS_METER_COLUMNS) / 1000.0f);
        for (uint32_t column = from; column <= to && column < FPS_METER_COLUMNS; column++)
        {
            float* shown = &card->column_ms[FPS_METER_COLUMNS - 1 - column];
            *shown = ms > *shown ? ms : *shown;
        }
    }
}

void fps_meter_card(const FpsMeter* meter, FpsMeterLevel level, const FpsMeterFacts* facts, const FpsMeterWords* words,
                    FpsMeterCard* card)
{
    *card = FpsMeterCard{};
    if (!meter->has_numbers)
    {
        std::snprintf(card->title, sizeof(card->title), "... FPS");
        return;
    }
    std::snprintf(card->title, sizeof(card->title), "%.1f FPS", facts->target_fps > 0.0 ? meter->core_fps : meter->screen_hz);
    if (level == FpsMeterLevel::fps)
    {
        return;
    }
    FpsMeterLine* line = nullptr;
    if (facts->target_fps > 0.0)
    {
        bool slow = meter->core_fps > 0.0 && meter->core_fps < SLOW_CORE * facts->target_fps;   // (0: paused)
        line = add_line(card, words->core, slow ? FpsMeterTone::warning : FpsMeterTone::normal);
        std::snprintf(line->text, sizeof(line->text), "%.1f / %.1f", meter->core_fps, facts->target_fps);
    }
    line = add_line(card, words->screen, FpsMeterTone::normal);
    std::snprintf(line->text, sizeof(line->text), "%.0f HZ", meter->screen_hz);
    bool long_work = facts->period_ms > 0.0 && meter->work_ms > LONG_WORK * facts->period_ms;
    line = add_line(card, words->work, long_work ? FpsMeterTone::warning : FpsMeterTone::normal);
    std::snprintf(line->text, sizeof(line->text), "%.1f MS", meter->work_ms);
    if (facts->renderer != nullptr)
    {
        line = add_line(card, words->renderer, FpsMeterTone::normal);
        std::snprintf(line->text, sizeof(line->text), "%s", facts->renderer);
    }
    if (level != FpsMeterLevel::timing)
    {
        return;
    }
    card->graph_after = card->line_count;
    card->graph_label = words->last_second;
    card->period_ms = facts->period_ms;
    fill_graph(meter, card);
    line = add_line(card, words->audio, FpsMeterTone::normal);
    std::snprintf(line->text, sizeof(line->text), "%u MS \xC2\xB7 %s%s%u", static_cast<unsigned>(facts->audio_queued_ms),
                  facts->audio_automatic ? words->automatic : "", facts->audio_automatic ? " " : "",
                  static_cast<unsigned>(facts->audio_target_ms));
    // The queue goes over and under 100 ms all the time: the card grew and
    // shrank with it (Andrés, 2026-12-19).
    std::snprintf(line->room, sizeof(line->room), "000 MS \xC2\xB7 %s%s000", facts->audio_automatic ? words->automatic : "",
                  facts->audio_automatic ? " " : "");
    if (facts->latency_preset != nullptr)
    {
        line = add_line(card, words->latency, FpsMeterTone::normal);
        std::snprintf(line->text, sizeof(line->text), "%s", facts->latency_preset);
    }
    card->button = facts->frame_delay_can_search ? words->search_again : nullptr;
    line = add_line(card, words->frame_delay, FpsMeterTone::normal);
    std::snprintf(line->text, sizeof(line->text), "%u MS%s%s", static_cast<unsigned>(facts->frame_delay_ms),
                  facts->frame_delay_automatic ? " \xC2\xB7 " : "",
                  facts->frame_delay_automatic ? (facts->frame_delay_searching ? words->searching : words->automatic) : "");
    if (facts->frame_delay_automatic)
    {
        std::snprintf(line->room, sizeof(line->room), "00 MS \xC2\xB7 %s", words->searching);   // as wide once found
    }
    // Only what happened in the last second.
    add_count(card, words->caught_up, meter->caught_up, FpsMeterTone::warning);
    add_count(card, words->missed, meter->missed, FpsMeterTone::bad);
    add_count(card, words->underruns, meter->underruns, FpsMeterTone::bad);
}

static uint32_t tone_color(FpsMeterTone tone, uint32_t normal, uint32_t warning, uint32_t bad)
{
    switch (tone)
    {
    case FpsMeterTone::normal:
        return normal;
    case FpsMeterTone::warning:
        return warning;
    case FpsMeterTone::bad:
        return bad;
    }
    return normal;
}

static float wider(float width, const char* text)
{
    return std::fmax(width, std::ceil(retro_ui_layer_text_width(text)));
}

// The graph and the line under it: what it covers, and the dashed line's time.
static void draw_graph(const FpsMeterCard* card, float x, float y, float width, float block)
{
    float height = GRAPH_HEIGHT * block;
    float top_ms = GRAPH_PERIODS * static_cast<float>(card->period_ms > 0.0 ? card->period_ms : 1000.0 / 60.0);
    for (uint32_t i = 0; i < card->columns; i++)
    {
        float left = std::floor(width * static_cast<float>(i) / static_cast<float>(card->columns));
        float right = std::floor(width * static_cast<float>(i + 1) / static_cast<float>(card->columns));
        float bar = std::floor(height * std::fmin(card->column_ms[i] / top_ms, 1.0f));
        uint32_t color = tone_color(fps_meter_frame_tone(card->column_ms[i], card->period_ms), GRAPH_BAR, GRAPH_WARN, GRAPH_BAD);
        retro_ui_layer_rect(x + left, y + height - bar, std::fmax(right - left - 1.0f, 1.0f), bar, color);
    }
    retro_ui_layer_rect(x, y + height, width, block, GRAPH_BASE);
    char period[24] = {};
    if (card->period_ms > 0.0)
    {
        float line_y = y + height - std::floor(height / GRAPH_PERIODS);
        for (float dash = 0.0f; dash < width; dash += 2.0f * DASH * block)
        {
            retro_ui_layer_rect(x + dash, line_y, std::fmin(DASH * block, width - dash), block, GRAPH_LINE);
        }
        std::snprintf(period, sizeof(period), "- - %.1f MS", card->period_ms);
    }
    float text_y = y + height + 2.0f * block;
    retro_ui_layer_text(x, text_y, card->graph_label, STATS_HUD_CARD_EXTRA);
    retro_ui_layer_text(x + width - std::ceil(retro_ui_layer_text_width(period)), text_y, period, STATS_HUD_CARD_EXTRA);
}

void fps_meter_draw(const FpsMeterCard* card, FpsMeterCorner corner, RetroUiFont* pixel_font, int32_t scale,
                    float display_width, float display_height, float top, bool front, FpsMeterButton* button)
{
    *button = FpsMeterButton{};
    float block = static_cast<float>(scale > 0 ? scale : 1);
    retro_ui_begin_layer("##fps_meter", pixel_font, scale, front);
    // As wide as the usual numbers at least, so it doesn't change size all the time.
    float labels = 0.0f;
    float values = card->line_count > 0 ? wider(0.0f, "00.0 / 00.0") : 0.0f;
    for (uint32_t i = 0; i < card->line_count; i++)
    {
        labels = wider(labels, card->lines[i].label);
        values = wider(values, card->lines[i].text);
        values = wider(values, card->lines[i].room);
    }
    float width = std::fmax(wider(wider(0.0f, "00.0 FPS"), card->title), card->line_count > 0 ? labels + LABEL_GAP * block + values : 0.0f);
    if (card->columns > 0)
    {
        float under = std::ceil(retro_ui_layer_text_width(card->graph_label)) + LABEL_GAP * block +
                      std::ceil(retro_ui_layer_text_width("- - 00.0 MS"));
        width = std::fmax(width, std::fmax(GRAPH_WIDTH * block, under));
    }
    if (card->button != nullptr)
    {
        width = std::fmax(width, std::ceil(retro_ui_layer_text_width(card->button)) + 2.0f * LABEL_GAP * block);
    }
    float step = (LINE + STATS_HUD_CARD_LINE_GAP) * block;
    float graph = card->columns > 0 ? (GRAPH_HEIGHT + 2.0f) * block + step : 0.0f;
    float pad = STATS_HUD_CARD_PAD * block;
    float card_width = width + 2.0f * pad;
    float card_height = LINE * block + static_cast<float>(card->line_count) * step + graph + 2.0f * pad +
                        (card->button != nullptr ? (STATS_HUD_CARD_LINE_GAP + BUTTON) * block : 0.0f);

    bool left = corner == FpsMeterCorner::top_left || corner == FpsMeterCorner::bottom_left;
    bool bottom = corner == FpsMeterCorner::bottom_left || corner == FpsMeterCorner::bottom_right;
    float x = left ? MARGIN * block : display_width - MARGIN * block - card_width;
    // (Bottom corners: above the button guide's line. Top corners: under the
    // menu bar when it shows.)
    float y = bottom ? display_height - retro_ui_bottom_reserved() - MARGIN * block - card_height : top + MARGIN * block;
    x = std::floor(x);
    y = std::floor(y);
    retro_ui_layer_rect(x, y, card_width, card_height, STATS_HUD_CARD_FACE);
    retro_ui_layer_outline(x, y, card_width, card_height, block, card->trouble ? GRAPH_WARN : STATS_HUD_CARD_EDGE);

    float text_x = x + pad;
    float text_y = y + pad - block;   // (the letters start one under it)
    retro_ui_layer_text(text_x, text_y, card->title, retro_ui_color_set_alpha(retro_ui_palette()->section, 0xFF000000u));
    text_y += step;
    for (uint32_t i = 0; i <= card->line_count; i++)
    {
        if (card->columns > 0 && i == card->graph_after)
        {
            draw_graph(card, text_x, text_y + block, width, block);
            text_y += graph;
        }
        if (i < card->line_count)
        {
            const FpsMeterLine* line = &card->lines[i];
            retro_ui_layer_text(text_x, text_y, line->label, STATS_HUD_CARD_EXTRA);
            retro_ui_layer_text(text_x + labels + LABEL_GAP * block, text_y, line->text,
                                tone_color(line->tone, STATS_HUD_CARD_TEXT, STATS_HUD_CARD_WARN, STATS_HUD_CARD_BAD));
            text_y += step;
        }
    }
    if (card->button != nullptr)
    {
        button->x = text_x;
        button->y = y + card_height - pad - BUTTON * block;
        button->width = width;
        button->height = BUTTON * block;
        retro_ui_layer_rect(button->x, button->y, button->width, button->height, card->button_held ? BUTTON_HELD : BUTTON_FACE);
        float label_x = std::floor(button->x + (width - retro_ui_layer_text_width(card->button)) / 2.0f);
        retro_ui_layer_text(label_x, button->y + (BUTTON - LINE) / 2.0f * block - block, card->button, STATS_HUD_CARD_TEXT);
    }
    retro_ui_end_layer();
}

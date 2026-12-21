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

constexpr float BUTTON_GAP   = 3.0f;    // between the level's button and what is beside it
// The level's button draws the card's lines, not bars: those looked like a phone's signal (Andrés, 2026-12-20).
constexpr uint32_t LEVEL_LINES = 5;
constexpr float LEVEL_LINE_WIDTHS[LEVEL_LINES] = {9.0f, 5.0f, 7.0f, 9.0f, 9.0f};

constexpr uint32_t FACE_ALPHA = 0xE6000000u;
constexpr uint32_t LINE_ALPHA = 0x99000000u;
constexpr uint32_t GRAPH_WARN = 0xFFF0B840u;
constexpr uint32_t GRAPH_BAD  = 0xFFF06060u;

// The card's colors: the theme's (Andrés, 2026-12-20: it was blue in every theme).
struct CardColors
{
    uint32_t face;
    uint32_t edge;
    uint32_t text;       // the numbers
    uint32_t extra;      // the labels
    uint32_t bar;        // the graph's
    uint32_t base;
    uint32_t button;
    uint32_t button_held;
};

static CardColors card_colors()
{
    const RetroUiPalette* palette = retro_ui_palette();
    CardColors colors = {};
    colors.face = retro_ui_color_set_alpha(palette->panel_dark, FACE_ALPHA);
    colors.edge = palette->panel_light;
    colors.text = retro_ui_text_on(palette->panel_dark);   // (a white theme's own text is dark)
    colors.extra = retro_ui_color_between(colors.text, retro_ui_color_between(colors.text, palette->panel_dark));
    colors.bar = retro_ui_color_between(colors.text, palette->panel_dark);
    colors.base = retro_ui_color_between(colors.bar, palette->panel_dark);
    colors.button = colors.base;
    colors.button_held = colors.bar;
    return colors;
}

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

static float share_of(float at, float from, float length)
{
    return length > 0.0f ? std::fmin(std::fmax((at - from) / length, 0.0f), 1.0f) : 0.0f;
}

float fps_meter_card_top(const FpsMeterRect* room, float spot_y, float card_height)
{
    float y = std::floor(room->y + spot_y * room->height);
    float lowest = room->y + room->height - card_height;
    y = y < lowest ? y : std::floor(lowest);
    return y > room->y ? y : room->y;
}

FpsMeterSpot fps_meter_spot_at(const FpsMeterRect* room, float x, float y)
{
    return FpsMeterSpot{share_of(x, room->x, room->width), share_of(y, room->y, room->height)};
}

FpsMeterLevel fps_meter_next_level(FpsMeterLevel level)
{
    switch (level)
    {
    case FpsMeterLevel::fps:
        return FpsMeterLevel::detailed;
    case FpsMeterLevel::detailed:
        return FpsMeterLevel::timing;
    case FpsMeterLevel::timing:
        return FpsMeterLevel::fps;
    }
    return FpsMeterLevel::fps;
}

double fps_meter_period_ms(bool vsync, double core_fps, double display_hz)
{
    double display = display_hz > 1.0 ? 1000.0 / display_hz : 0.0;
    if (vsync || core_fps <= 1.0)
    {
        return display;
    }
    return std::fmax(1000.0 / core_fps, display);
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
    card->level = level;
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
    card->button = facts->frame_delay_can_search ? words->optimize : nullptr;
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
static void draw_graph(const FpsMeterCard* card, const CardColors* colors, float x, float y, float width, float block)
{
    float height = GRAPH_HEIGHT * block;
    float top_ms = GRAPH_PERIODS * static_cast<float>(card->period_ms > 0.0 ? card->period_ms : 1000.0 / 60.0);
    for (uint32_t i = 0; i < card->columns; i++)
    {
        float left = std::floor(width * static_cast<float>(i) / static_cast<float>(card->columns));
        float right = std::floor(width * static_cast<float>(i + 1) / static_cast<float>(card->columns));
        float bar = std::floor(height * std::fmin(card->column_ms[i] / top_ms, 1.0f));
        uint32_t color = tone_color(fps_meter_frame_tone(card->column_ms[i], card->period_ms), colors->bar, GRAPH_WARN, GRAPH_BAD);
        retro_ui_layer_rect(x + left, y + height - bar, std::fmax(right - left - 1.0f, 1.0f), bar, color);
    }
    retro_ui_layer_rect(x, y + height, width, block, colors->base);
    char period[24] = {};
    if (card->period_ms > 0.0)
    {
        float line_y = y + height - std::floor(height / GRAPH_PERIODS);
        for (float dash = 0.0f; dash < width; dash += 2.0f * DASH * block)
        {
            retro_ui_layer_rect(x + dash, line_y, std::fmin(DASH * block, width - dash), block,
                                retro_ui_color_set_alpha(colors->text, LINE_ALPHA));
        }
        std::snprintf(period, sizeof(period), "- - %.1f MS", card->period_ms);
    }
    float text_y = y + height + 2.0f * block;
    retro_ui_layer_text(x, text_y, card->graph_label, colors->extra);
    retro_ui_layer_text(x + width - std::ceil(retro_ui_layer_text_width(period)), text_y, period, colors->extra);
}

// The level's button, its top left at (x, y): the card in small, with more lines at each level.
static void draw_level_button(const FpsMeterCard* card, const CardColors* colors, float x, float y, float block)
{
    float size = BUTTON * block;
    retro_ui_layer_rect(x, y, size, size, card->level_held ? colors->button_held : colors->button);
    uint32_t lines = card->level == FpsMeterLevel::fps ? 1u : card->level == FpsMeterLevel::timing ? LEVEL_LINES : 3u;
    float left = (BUTTON - LEVEL_LINE_WIDTHS[0]) / 2.0f;
    float top = (BUTTON - (2.0f * static_cast<float>(lines) - 1.0f)) / 2.0f;   // one block each, one between them
    for (uint32_t i = 0; i < lines; i++)
    {
        retro_ui_layer_rect(x + left * block, y + (top + 2.0f * static_cast<float>(i)) * block,
                            LEVEL_LINE_WIDTHS[i] * block, block, colors->text);
    }
}

void fps_meter_draw(const FpsMeterCard* card, const FpsMeterSpot* spot, RetroUiFont* pixel_font, int32_t scale,
                    float display_width, float display_height, float top, bool front, FpsMeterPlaces* places)
{
    *places = FpsMeterPlaces{};
    CardColors colors = card_colors();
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
        width = std::fmax(width, std::ceil(retro_ui_layer_text_width(card->button)) + (2.0f * LABEL_GAP + BUTTON + BUTTON_GAP) * block);
    }
    // FPS is one line: the level's button goes left of it. Else the buttons have a row of their own, the last.
    bool one_line = card->line_count == 0;
    float beside = one_line ? (BUTTON + BUTTON_GAP) * block : 0.0f;
    float step = (LINE + STATS_HUD_CARD_LINE_GAP) * block;
    float graph = card->columns > 0 ? (GRAPH_HEIGHT + 2.0f) * block + step : 0.0f;
    float pad = STATS_HUD_CARD_PAD * block;
    float card_width = beside + width + 2.0f * pad;
    float lines = LINE * block + static_cast<float>(card->line_count) * step + graph + (STATS_HUD_CARD_LINE_GAP + BUTTON) * block;
    float card_height = (one_line ? BUTTON * block : lines) + 2.0f * pad;

    // (At the bottom: above the button guide's line. At the top: under the menu bar when it shows.)
    float margin = MARGIN * block;
    FpsMeterRect* room = &places->room;
    room->x = margin;
    room->y = top + margin;
    room->width = std::fmax(display_width - margin - card_width - room->x, 0.0f);
    // Up and down the spot is the card's top, in the whole height: a card
    // that grows keeps its top and grows down, and up only as far as the
    // bottom needs (Andrés, 2026-12-21: "debe crecer siempre desde arriba
    // hacia abajo a menos que no alcance abajo").
    room->height = std::fmax(display_height - retro_ui_bottom_reserved() - margin - room->y, 0.0f);
    float x = std::floor(room->x + spot->x * room->width);
    float y = fps_meter_card_top(room, spot->y, card_height);
    places->card = FpsMeterRect{x, y, card_width, card_height};
    retro_ui_layer_rect(x, y, card_width, card_height, colors.face);
    retro_ui_layer_outline(x, y, card_width, card_height, block, card->trouble ? GRAPH_WARN : colors.edge);

    float text_x = x + pad + beside;
    float text_y = y + pad - block + (one_line ? std::floor((BUTTON - LINE) / 2.0f) * block : 0.0f);   // (the letters start one under it)
    // (Not the theme's accent: on 8-BIT GRAY it's a red that looked like a warning. Andrés, 2026-12-20.)
    retro_ui_layer_text(text_x, text_y, card->title, colors.text);
    text_y += step;
    for (uint32_t i = 0; i <= card->line_count; i++)
    {
        if (card->columns > 0 && i == card->graph_after)
        {
            draw_graph(card, &colors, text_x, text_y + block, width, block);
            text_y += graph;
        }
        if (i < card->line_count)
        {
            const FpsMeterLine* line = &card->lines[i];
            retro_ui_layer_text(text_x, text_y, line->label, colors.extra);
            retro_ui_layer_text(text_x + labels + LABEL_GAP * block, text_y, line->text,
                                tone_color(line->tone, colors.text, STATS_HUD_CARD_WARN, STATS_HUD_CARD_BAD));
            text_y += step;
        }
    }
    float row_y = y + card_height - pad - BUTTON * block;
    draw_level_button(card, &colors, x + pad, row_y, block);
    // Its area is the card's whole corner: the button alone is small for a finger.
    float gap = std::floor(BUTTON_GAP / 2.0f) * block;
    places->level = FpsMeterRect{x, row_y - gap, pad + BUTTON * block + gap, BUTTON * block + gap + pad};
    if (card->button != nullptr)
    {
        FpsMeterRect* search = &places->search;
        search->x = x + pad + (BUTTON + BUTTON_GAP) * block;
        search->y = row_y;
        search->width = x + card_width - pad - search->x;
        search->height = BUTTON * block;
        retro_ui_layer_rect(search->x, search->y, search->width, search->height, card->button_held ? colors.button_held : colors.button);
        float label_x = std::floor(search->x + (search->width - retro_ui_layer_text_width(card->button)) / 2.0f);
        retro_ui_layer_text(label_x, search->y + (BUTTON - LINE) / 2.0f * block - block, card->button, colors.text);
    }
    retro_ui_end_layer();
}

#include "state_widget.h"

#include <cstdio>

#include "hud_view.h"
#include "piccolo_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_HOLD_RING

void state_widget_add_hud(const StateFacts* facts, HudStack* stack, uint64_t now_ms)
{
    if (facts->paused)
    {
        hud_view_add_icon(stack, HudIcon::pause, "");
    }
    if (facts->rewinding)
    {
        hud_view_add_icon(stack, HudIcon::rewind, "");
    }
    bool playing_on = facts->played_from_ms != 0 && now_ms >= facts->played_from_ms &&
                      now_ms - facts->played_from_ms < STATE_WIDGET_PLAY_MS;
    playing_on = playing_on || (facts->resumed_ms != 0 && now_ms >= facts->resumed_ms &&
                                now_ms - facts->resumed_ms < STATE_WIDGET_RESUMED_MS);
    if (playing_on)
    {
        hud_view_add_icon(stack, HudIcon::play, "");
    }
    if (facts->fast_forwarding)
    {
        hud_view_add_icon(stack, HudIcon::fast_forward, "");
    }
    if (facts->slow_motion)
    {
        hud_view_add_icon(stack, HudIcon::slow_motion, "");
    }
    if (facts->test_key != nullptr)
    {
        char label[16] = {};
        std::snprintf(label, sizeof(label), "%s%s", PIXEL_FONT_UTF8_HOLD_RING, facts->test_key);
        hud_view_add_icon(stack, HudIcon::gamepad, label);
    }
    if (facts->no_input_ms > 0)
    {
        char seconds[12] = {};
        std::snprintf(seconds, sizeof(seconds), "%u", static_cast<unsigned>((facts->no_input_ms + 999) / 1000));
        hud_view_add_icon(stack, HudIcon::no_input, seconds);
    }
    else if (facts->refused_ms != 0 && now_ms >= facts->refused_ms && now_ms - facts->refused_ms < STATE_WIDGET_REFUSED_MS)
    {
        hud_view_add_icon(stack, HudIcon::no_input, "");
    }
}

void state_widget_add_measure_card(const Localization* strings, uint64_t left_ms, uint64_t all_ms, HudStack* stack)
{
    if (left_ms == 0)
    {
        return;
    }
    HudCard card = {};
    std::snprintf(card.title, sizeof(card.title), "%s", piccolo_text(strings, Str::measure_card_title));
    std::snprintf(card.before, sizeof(card.before), "%s", piccolo_text(strings, Str::measure_card_text));
    std::snprintf(card.corner, sizeof(card.corner), "%u", static_cast<unsigned>((left_ms + 999) / 1000));
    card.bar = static_cast<float>(left_ms) / static_cast<float>(all_ms);
    hud_view_add_card(stack, &card);
}

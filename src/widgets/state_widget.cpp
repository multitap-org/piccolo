#include "state_widget.h"

#include <cstdio>

#include "hud_view.h"
#include "piccolo_text.h"

static bool shown(const StateWidget* widget, StateIcon icon, bool fact)
{
    return fact || widget->debug_show[static_cast<uint32_t>(icon)];
}

void state_widget_add_hud(const StateWidget* widget, const StateFacts* facts, HudStack* stack, uint64_t now_ms)
{
    if (shown(widget, StateIcon::pause, facts->paused))
    {
        hud_view_add_icon(stack, HudIcon::pause, "");
    }
    if (shown(widget, StateIcon::rewind, facts->rewinding))
    {
        hud_view_add_icon(stack, HudIcon::rewind, "");
    }
    bool playing_on = facts->played_from_ms != 0 && now_ms >= facts->played_from_ms &&
                      now_ms - facts->played_from_ms < STATE_WIDGET_PLAY_MS;
    playing_on = playing_on || (facts->resumed_ms != 0 && now_ms >= facts->resumed_ms &&
                                now_ms - facts->resumed_ms < STATE_WIDGET_RESUMED_MS);
    if (shown(widget, StateIcon::play, playing_on))
    {
        hud_view_add_icon(stack, HudIcon::play, "");
    }
    if (shown(widget, StateIcon::fast_forward, facts->fast_forwarding))
    {
        hud_view_add_icon(stack, HudIcon::fast_forward, "");
    }
    if (shown(widget, StateIcon::test, facts->test_key != nullptr))
    {
        char label[16] = {};
        std::snprintf(label, sizeof(label), "\xEE\x80\x8C%s", facts->test_key != nullptr ? facts->test_key : "START");   // the hold ring first
        hud_view_add_icon(stack, HudIcon::gamepad, label);
    }
    if (shown(widget, StateIcon::no_input, facts->no_input_ms > 0))
    {
        uint64_t left = facts->no_input_ms > 0 ? facts->no_input_ms : 10000;   // (the debug window's: any number)
        char seconds[12] = {};
        std::snprintf(seconds, sizeof(seconds), "%u", static_cast<unsigned>((left + 999) / 1000));
        hud_view_add_icon(stack, HudIcon::no_input, seconds);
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

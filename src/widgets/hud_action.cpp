#include "hud_action.h"

#include <cstdio>

#include "hud_view.h"
#include "piccolo_text.h"

void hud_action_line(HudCard* card, const Localization* strings, HudAction action, const char* key, bool touch, float fill,
                     uint32_t press_id)
{
    card->before[0] = '\0';
    card->key[0] = '\0';
    card->after[0] = '\0';
    if (touch)
    {
        Str words = action == HudAction::remap ? Str::hud_touch_remap : Str::hud_touch_accept;
        std::snprintf(card->before, sizeof(card->before), "%s", piccolo_text(strings, words));
    }
    else
    {
        Str verb = action == HudAction::remap ? Str::hud_action_remap : Str::hud_action_accept;
        std::snprintf(card->key, sizeof(card->key), "%s", key != nullptr ? key : "");
        std::snprintf(card->after, sizeof(card->after), "%s", piccolo_text(strings, verb));
    }
    card->hold = true;
    card->key_fill = fill < 0.0f ? 0.0f : (fill > 1.0f ? 1.0f : fill);
    card->press_id = press_id;
}

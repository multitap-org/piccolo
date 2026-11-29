#include "remap_widget.h"

#include <cstdio>

#include "hud_view.h"
#include "input_window.h"
#include "piccolo_text.h"

void remap_widget_add_hud(const RemapPrompt* prompt, const InputSystem* input, const InputSdl* sdl,
                          const InputLayouts* layouts, const Localization* strings, HudStack* stack, uint64_t now_ms)
{
    for (size_t i = 0; i < prompt->cards.size(); i++)
    {
        const RemapCard* card = &prompt->cards[i];
        HudCard hud = {};
        std::snprintf(hud.chip, sizeof(hud.chip), piccolo_text(strings, Str::remap_card_port), card->port + 1);
        std::snprintf(hud.title, sizeof(hud.title), "%s", card->label);
        uint64_t left_ms = REMAP_PROMPT_ASK_MS - (card->counted_ms < REMAP_PROMPT_ASK_MS ? card->counted_ms : REMAP_PROMPT_ASK_MS);
        std::snprintf(hud.corner, sizeof(hud.corner), "%u", static_cast<unsigned>((left_ms + 999) / 1000));
        std::snprintf(hud.before, sizeof(hud.before), "%s", piccolo_text(strings, Str::remap_card_hold));
        input_window_action_label(input, sdl, layouts, card->controller, InputAction::hotkey_remap, hud.key, sizeof(hud.key));
        if (hud.key[0] == '\0')
        {
            std::snprintf(hud.key, sizeof(hud.key), "%s", "START");   // the debug card's, on a keyboard (it has no REMAP key)
        }
        std::snprintf(hud.after, sizeof(hud.after), "%s", piccolo_text(strings, Str::remap_card_to_remap));
        if (card->hold.since_ms != 0 && now_ms >= card->hold.since_ms)
        {
            hud.key_fill = static_cast<float>(now_ms - card->hold.since_ms) / static_cast<float>(REMAP_PROMPT_HOLD_MS);
        }
        hud.bar = static_cast<float>(left_ms) / static_cast<float>(REMAP_PROMPT_ASK_MS);
        hud.since_ms = card->since_ms;
        hud_view_add_card(stack, &hud);
    }
}

#include "remap_widget.h"

#include <cstdio>

#include "hud_action.h"
#include "hud_view.h"
#include "input_window.h"
#include "piccolo_text.h"

void remap_widget_add_hud(const RemapPrompt* prompt, const InputSystem* input, const InputSdl* sdl,
                          const InputLayouts* layouts, const Localization* strings, bool touch, HudStack* stack, uint64_t now_ms)
{
    for (size_t i = 0; i < prompt->cards.size(); i++)
    {
        const RemapCard* card = &prompt->cards[i];
        HudCard hud = {};
        std::snprintf(hud.chip, sizeof(hud.chip), piccolo_text(strings, Str::remap_card_port), card->port + 1);
        // NEW: SN30 PRO / o [START] REMAP (Andrés, 2026-12-16: what happened, then the action).
        std::snprintf(hud.title, sizeof(hud.title), piccolo_text(strings, Str::remap_card_title), card->label);
        uint64_t left_ms = REMAP_PROMPT_ASK_MS - (card->counted_ms < REMAP_PROMPT_ASK_MS ? card->counted_ms : REMAP_PROMPT_ASK_MS);
        std::snprintf(hud.corner, sizeof(hud.corner), "%u", static_cast<unsigned>((left_ms + 999) / 1000));
        char key[sizeof(HudCard::key)] = {};
        input_window_action_label(input, sdl, layouts, card->controller, InputAction::hotkey_remap, key, sizeof(key));
        if (key[0] == '\0')
        {
            std::snprintf(key, sizeof(key), "%s", "START");   // the debug card's, on a keyboard (it has no REMAP key)
        }
        float fill = 0.0f;
        if (card->hold.since_ms != 0 && now_ms >= card->hold.since_ms)
        {
            fill = static_cast<float>(now_ms - card->hold.since_ms) / static_cast<float>(REMAP_PROMPT_HOLD_MS);
        }
        hud_action_line(&hud, strings, HudAction::remap, key, touch, fill, HUD_PRESS_REMAP + static_cast<uint32_t>(i));
        hud.bar = static_cast<float>(left_ms) / static_cast<float>(REMAP_PROMPT_ASK_MS);
        hud.since_ms = card->since_ms;
        hud_view_add_card(stack, &hud);
    }
}

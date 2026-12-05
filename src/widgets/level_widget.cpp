#include "level_widget.h"

#include <cstdio>

#include "hud_view.h"
#include "piccolo_text.h"
#include "ui_size_labels.h"

// ZOOM's steps, left to right, as UI SIZE's offsets.
static const int32_t ZOOM_STEPS[] = {-5, -4, -3, -2, -1, 0, 1, 2};
constexpr uint32_t ZOOM_STEP_COUNT = sizeof(ZOOM_STEPS) / sizeof(ZOOM_STEPS[0]);

void level_widget_show(LevelWidget* widget, LevelKind kind, uint64_t now_ms)
{
    uint32_t k = static_cast<uint32_t>(kind);
    bool up = widget->since_ms[k] != 0 && now_ms < widget->changed_ms[k] + LEVEL_WIDGET_SHOW_MS + LEVEL_WIDGET_FADE_MS;
    if (!up)
    {
        widget->since_ms[k] = now_ms;   // it slides in; up already, it stays where it is
    }
    widget->changed_ms[k] = now_ms;
}

void level_widget_watch(LevelWidget* widget, const LevelValues* values, uint64_t now_ms)
{
    if (widget->watching)
    {
        if (values->volume != widget->last.volume || values->muted != widget->last.muted)
        {
            level_widget_show(widget, LevelKind::volume, now_ms);
        }
        if (values->zoom != widget->last.zoom)
        {
            level_widget_show(widget, LevelKind::zoom, now_ms);
        }
    }
    widget->last = *values;
    widget->watching = true;
}

void level_widget_rebase(LevelWidget* widget)
{
    widget->watching = false;
}

// The card's alpha: 1 while it's up, then down to 0 over the fade; < 0: gone.
static float card_alpha(const LevelWidget* widget, uint32_t k, uint64_t now_ms)
{
    if (widget->since_ms[k] == 0)
    {
        return -1.0f;
    }
    uint64_t age = now_ms > widget->changed_ms[k] ? now_ms - widget->changed_ms[k] : 0;
    if (age < LEVEL_WIDGET_SHOW_MS)
    {
        return 1.0f;
    }
    if (age >= LEVEL_WIDGET_SHOW_MS + LEVEL_WIDGET_FADE_MS)
    {
        return -1.0f;
    }
    return 1.0f - static_cast<float>(age - LEVEL_WIDGET_SHOW_MS) / static_cast<float>(LEVEL_WIDGET_FADE_MS);
}

static void volume_card(const LevelValues* values, const Localization* strings, HudCard* card)
{
    int32_t volume = values->volume < 0 ? 0 : (values->volume > 100 ? 100 : values->volume);
    bool silent = values->muted || volume == 0;
    std::snprintf(card->title, sizeof(card->title), "%s", piccolo_text(strings, Str::level_volume));
    if (silent)
    {
        std::snprintf(card->corner, sizeof(card->corner), "%s", piccolo_text(strings, Str::level_mute));
    }
    else
    {
        std::snprintf(card->corner, sizeof(card->corner), "%d", static_cast<int>(volume));
    }
    card->steps = LEVEL_WIDGET_VOLUME_STEPS;
    // Lit to the nearest step; any sound at all lights the first.
    uint32_t lit = static_cast<uint32_t>((volume * static_cast<int32_t>(LEVEL_WIDGET_VOLUME_STEPS) + 50) / 100);
    card->steps_lit = silent ? 0 : (lit == 0 ? 1 : lit);
}

static void zoom_card(const LevelValues* values, const Localization* strings, HudCard* card)
{
    std::snprintf(card->title, sizeof(card->title), "%s", piccolo_text(strings, Str::level_zoom));
    const UiSizeLabels* labels = values->zoom_labels;
    if (labels != nullptr)
    {
        // A box per size listed (the clamp's repeats once), each its number;
        // the corner says it all ("AUTO (11X)").
        uint32_t current = labels->as[ui_size_index(values->zoom)];
        card->steps = 0;
        for (uint32_t i = 0; i < UI_SIZE_STEPS && card->steps < HUD_VIEW_MAX_STEP_LABELS; i++)
        {
            if (!ui_size_listed(labels, i))
            {
                continue;
            }
            std::snprintf(card->step_labels[card->steps], sizeof(card->step_labels[card->steps]), "%s", labels->box[i]);
            if (i == current)
            {
                card->step_marked = static_cast<int32_t>(card->steps);
                std::snprintf(card->corner, sizeof(card->corner), "%s", labels->text[i]);
            }
            card->steps++;
        }
        return;
    }
    card->steps = ZOOM_STEP_COUNT;
    for (uint32_t i = 0; i < ZOOM_STEP_COUNT && i < HUD_VIEW_MAX_STEP_LABELS; i++)
    {
        if (ZOOM_STEPS[i] == 0)
        {
            std::snprintf(card->step_labels[i], sizeof(card->step_labels[i]), "%s",
                          piccolo_text(strings, Str::value_ui_size_auto));
        }
        else
        {
            std::snprintf(card->step_labels[i], sizeof(card->step_labels[i]), "%+d", static_cast<int>(ZOOM_STEPS[i]));
        }
        if (ZOOM_STEPS[i] == values->zoom)
        {
            card->step_marked = static_cast<int32_t>(i);
            std::snprintf(card->corner, sizeof(card->corner), "%s", card->step_labels[i]);
        }
    }
}

void level_widget_add_hud(LevelWidget* widget, const LevelValues* values, const Localization* strings, HudStack* stack,
                          uint64_t now_ms)
{
    for (uint32_t k = 0; k < LEVEL_KIND_COUNT; k++)
    {
        float alpha = card_alpha(widget, k, now_ms);
        if (alpha < 0.0f)
        {
            widget->since_ms[k] = 0;
            continue;
        }
        HudCard card = {};
        if (static_cast<LevelKind>(k) == LevelKind::volume)
        {
            volume_card(values, strings, &card);
        }
        else
        {
            zoom_card(values, strings, &card);
        }
        card.since_ms = widget->since_ms[k];
        card.alpha = alpha;
        hud_view_add_card(stack, &card);
    }
}

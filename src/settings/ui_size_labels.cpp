#include "ui_size_labels.h"

#include <cstdio>

uint32_t ui_size_index(int32_t offset)
{
    int32_t index = offset - UI_SIZE_FIRST_OFFSET;
    index = index < 0 ? 0 : index;
    return static_cast<uint32_t>(index) < UI_SIZE_STEPS ? static_cast<uint32_t>(index) : UI_SIZE_STEPS - 1;
}

void ui_size_labels_make(const int32_t* scales, const char* auto_format, const char* scale_format, UiSizeLabels* out)
{
    *out = UiSizeLabels{};
    uint32_t automatic = ui_size_index(0);
    for (uint32_t i = 0; i < UI_SIZE_STEPS; i++)
    {
        int32_t scale = scales[i] < 1 ? 1 : scales[i];
        scale = scale > 999 ? 999 : scale;   // (no screen is that big: the boxes stay short)
        out->scales[i] = scale;
        std::snprintf(out->text[i], sizeof(out->text[i]), i == automatic ? auto_format : scale_format, static_cast<int>(scale));
        // The ZOOM card's eight boxes: the number alone (the corner says AUTO).
        char number[16] = {};
        std::snprintf(number, sizeof(number), "%d", static_cast<int>(scale));
        std::snprintf(out->box[i], sizeof(out->box[i]), "%.7s", number);
    }
    // The repeats: each step toward AUTO's side takes the size of its neighbour nearer AUTO.
    for (uint32_t i = 0; i < UI_SIZE_STEPS; i++)
    {
        out->as[i] = i;
    }
    for (uint32_t i = automatic; i > 0; i--)
    {
        uint32_t step = i - 1;
        out->as[step] = out->scales[step] == out->scales[i] ? out->as[i] : step;
    }
    for (uint32_t i = automatic + 1; i < UI_SIZE_STEPS; i++)
    {
        out->as[i] = out->scales[i] == out->scales[i - 1] ? out->as[i - 1] : i;
    }
}

bool ui_size_listed(const UiSizeLabels* labels, uint32_t index)
{
    return index < UI_SIZE_STEPS && labels->as[index] == index;
}

int32_t ui_size_step(const UiSizeLabels* labels, int32_t offset, int32_t direction)
{
    int32_t at = static_cast<int32_t>(labels->as[ui_size_index(offset)]);   // where it shows
    for (int32_t i = at + direction; i >= 0 && i < static_cast<int32_t>(UI_SIZE_STEPS); i += direction)
    {
        if (ui_size_listed(labels, static_cast<uint32_t>(i)))
        {
            return UI_SIZE_FIRST_OFFSET + i;
        }
    }
    return UI_SIZE_FIRST_OFFSET + at;
}

// Below UI SIZE's own, a step that gives the next one's size again is that one.
static void size_steps_list(SizeStepLabels* labels)
{
    for (uint32_t i = 0; i < SIZE_STEPS; i++)
    {
        labels->as[i] = i;
    }
    for (uint32_t i = static_cast<uint32_t>(-SIZE_FIRST_OFFSET); i > 0; i--)
    {
        uint32_t step = i - 1;
        labels->as[step] = labels->scales[step] == labels->scales[i] ? labels->as[i] : step;
    }
}

void size_step_labels_make(int32_t ui_scale, const char* scale_format, SizeStepLabels* out)
{
    *out = SizeStepLabels{};
    for (uint32_t i = 0; i < SIZE_STEPS; i++)
    {
        int32_t scale = ui_scale + SIZE_FIRST_OFFSET + static_cast<int32_t>(i);
        scale = scale < 1 ? 1 : (scale > 999 ? 999 : scale);
        out->scales[i] = scale;
        std::snprintf(out->text[i], sizeof(out->text[i]), scale_format, static_cast<int>(scale));
    }
    size_steps_list(out);
}

void size_step_labels_set(SizeStepLabels* labels, uint32_t index, int32_t scale, const char* scale_format)
{
    if (index >= SIZE_STEPS)
    {
        return;
    }
    labels->scales[index] = scale;
    std::snprintf(labels->text[index], sizeof(labels->text[index]), scale_format, static_cast<int>(scale));
    size_steps_list(labels);
}

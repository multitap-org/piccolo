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
        // The ZOOM card's six boxes: the number alone (the corner says AUTO).
        char number[16] = {};
        std::snprintf(number, sizeof(number), "%d", static_cast<int>(scale));
        std::snprintf(out->box[i], sizeof(out->box[i]), "%.7s", number);
    }
}

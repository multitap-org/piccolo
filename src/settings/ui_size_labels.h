#pragma once

// UI SIZE's choices named by the scale each gives on this screen now
// (Andrés, 2026-12-04): "8X", "9X", "10X", "AUTO (11X)", "12X", "13X", in
// the setting's order (-3, -2, -1, AUTO, +1, +2; -3 and -2 for a 4K screen
// at AUTO 11X, Andrés 2026-12-05). The app takes the scales every frame (the
// desktop's from the window, the touch UI's with its clamp, where a bigger
// step may stop at the size before it); SETTINGS and the ZOOM widget show
// these. No GUI.

#include <cstdint>

constexpr uint32_t UI_SIZE_STEPS = 6;          // UI SIZE's values
constexpr int32_t  UI_SIZE_FIRST_OFFSET = -3;  // the first one's steps from AUTO
constexpr uint32_t UI_SIZE_LABEL_MAX = 16;   // (HudCard's corner)
constexpr uint32_t UI_SIZE_BOX_MAX = 8;        // HudCard's step labels

struct UiSizeLabels
{
    int32_t scales[UI_SIZE_STEPS] = {};
    char    text[UI_SIZE_STEPS][UI_SIZE_LABEL_MAX] = {};   // "2X", "AUTO (3X)"
    char    box[UI_SIZE_STEPS][UI_SIZE_BOX_MAX] = {};      // the ZOOM card's six narrow boxes: the scale alone ("8", "11")
};

// The value's index for an offset (-3..2; others clamped).
uint32_t ui_size_index(int32_t offset);

// `scales`: what each value gives now, in order. `auto_format` ("AUTO (%dX)")
// and `scale_format` ("%dX") in the player's language.
void ui_size_labels_make(const int32_t* scales, const char* auto_format, const char* scale_format, UiSizeLabels* out);

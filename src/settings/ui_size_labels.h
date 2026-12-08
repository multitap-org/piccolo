#pragma once

// UI SIZE's choices named by the scale each gives on this screen now
// (Andrés, 2026-12-04): "6X" .. "10X", "AUTO (11X)", "12X", "13X", in the
// setting's order (-5 .. -1, AUTO, +1, +2; the smaller ones for a 4K screen
// at AUTO 11X, Andrés 2026-12-05). The app takes the scales every frame (the
// desktop's from the window, the touch UI's with its clamp, where a bigger
// step may stop at the size before it); SETTINGS and the ZOOM widget show
// these. No GUI.

#include <cstdint>

constexpr uint32_t UI_SIZE_STEPS = 8;          // UI SIZE's values
constexpr int32_t  UI_SIZE_FIRST_OFFSET = -5;  // the first one's steps from AUTO
constexpr uint32_t UI_SIZE_LABEL_MAX = 16;   // (HudCard's corner)
constexpr uint32_t UI_SIZE_BOX_MAX = 8;        // HudCard's step labels

struct UiSizeLabels
{
    int32_t scales[UI_SIZE_STEPS] = {};
    char    text[UI_SIZE_STEPS][UI_SIZE_LABEL_MAX] = {};   // "2X", "AUTO (3X)"
    char    box[UI_SIZE_STEPS][UI_SIZE_BOX_MAX] = {};      // the ZOOM card's eight narrow boxes: the scale alone ("8", "11")
    // A size given by several steps is listed once (Andrés, 2026-12-05: -5,
    // -4 and -3 all 1X on a small screen): below AUTO the one nearest AUTO
    // stays, above it the one nearest AUTO too (the touch clamp's repeats).
    // as[i]: the step listed for step i's size (itself when it's listed).
    uint32_t as[UI_SIZE_STEPS] = {};
};

// The value's index for an offset (-5..2; others clamped).
uint32_t ui_size_index(int32_t offset);

// Step i is listed (not a repeat of the size of one nearer AUTO).
bool ui_size_listed(const UiSizeLabels* labels, uint32_t index);

// ZOOM IN / OUT (`direction` +1 / -1) from `offset`: the offset of the next
// listed step that way, the repeats skipped (at an end: where it is, as
// listed).
int32_t ui_size_step(const UiSizeLabels* labels, int32_t offset, int32_t direction);

// `scales`: what each value gives now, in order. `auto_format` ("AUTO (%dX)")
// and `scale_format` ("%dX") in the player's language.
void ui_size_labels_make(const int32_t* scales, const char* auto_format, const char* scale_format, UiSizeLabels* out);

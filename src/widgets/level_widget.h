#pragma once

// The level widgets, HUD widgets (Andrés, 2026-12-04): VOLUME and ZOOM. Each
// is a card in the HUD's bottom right stack with its name, its value in the
// corner and a row of steps (retroui's hud_view):
//
//   +-------------------------+   +-------------------------+
//   | VOLUME               80 |   | ZOOM                 +1 |
//   | ## ## ## ## ## ## ## .. |   | -1  AUTO [+1]  +2       |
//   +-------------------------+   +-------------------------+
//
// VOLUME is piccolo's own volume (SOUND > VOLUME, MUTE): ten steps lit up to
// the level; MUTE in the corner when muted or at 0. ZOOM is INTERFACE > UI
// SIZE: its four values, the current one lit. A card shows when its value
// changes (a hotkey, SETTINGS, a remote device), changes in
// place while it is up, and fades after LEVEL_WIDGET_SHOW_MS. Like every HUD
// widget it takes no focus and no input.

#include <cstdint>

struct HudStack;
struct UiSizeLabels;
struct Localization;

constexpr uint64_t LEVEL_WIDGET_SHOW_MS = 1500;   // up this long after the last change...
constexpr uint64_t LEVEL_WIDGET_FADE_MS = 300;    // ...then it fades out
constexpr uint32_t LEVEL_WIDGET_VOLUME_STEPS = 10;

enum class LevelKind
{
    volume,
    zoom,
    count,
};

constexpr uint32_t LEVEL_KIND_COUNT = static_cast<uint32_t>(LevelKind::count);

// The values the cards show (the app reads them from the settings every frame).
struct LevelValues
{
    int32_t volume = 100;    // 0..100
    bool    muted = false;
    int32_t zoom = 0;        // UI SIZE's steps from AUTO: -1, 0 (AUTO), +1, +2
    const UiSizeLabels* zoom_labels = nullptr;   // the scales they give now ("AUTO (3X)"); nullptr: -1, AUTO, +1, +2
};

struct LevelWidget
{
    uint64_t    since_ms[LEVEL_KIND_COUNT] = {};     // when the card appeared (0: not up)
    uint64_t    changed_ms[LEVEL_KIND_COUNT] = {};   // its last change
    LevelValues last = {};                           // what level_widget_watch saw last
    bool        watching = false;                    // false: the next watch only takes the values in
};

// A card shows (or stays up longer, in place, when it's up already).
void level_widget_show(LevelWidget* widget, LevelKind kind, uint64_t now_ms);

// Every frame: a value that changed since the last frame shows its card.
void level_widget_watch(LevelWidget* widget, const LevelValues* values, uint64_t now_ms);

// The values may change without the player (another game's settings): the
// next watch takes them in without showing anything.
void level_widget_rebase(LevelWidget* widget);

// The cards that are up, into the frame's HUD stack.
void level_widget_add_hud(LevelWidget* widget, const LevelValues* values, const Localization* strings, HudStack* stack,
                          uint64_t now_ms);

#pragma once

// The tour drawn (tour.h): the screen darkened but what the arrow points at,
// and the card with SKIP, BACK and NEXT. The app fills TourWidgetState,
// tour_widget_draw draws it and says what was pressed (app_tour.h acts).

#include <cstdint>

#include "localization.h"
#include "retro_ui.h"
#include "retro_ui_font.h"
#include "tour.h"
#include "ui_toolkit.h"

struct TourWidget
{
    bool     open = false;
    TourName name = TourName::open;
    uint32_t steps[TOUR_STEPS_MAX] = {};   // the ones shown, by their index in tour_steps
    uint32_t count = 0;
    uint32_t at = 0;
    // The frame's:
    RetroUiSpot spot;              // where the menu's item is
    float       guide_left = 0.0f;   // where the button guide starts, as last drawn (retro pixels)
    UiPointer   pointer;           // kept from everything under the tour
};

struct TourWidgetState
{
    const Localization* strings = nullptr;
    TourTarget target = TourTarget::none;
    int32_t    item = 0;           // the target's id in the menus
    TourBox    box;                // window pixels: the tabs, the touch controls, the four buttons (no width: not there)
    const char* title = "";
    char       text[512] = {};     // key_text.h's marks in it
    uint32_t   at = 0;
    uint32_t   count = 0;
    bool       touch = false;      // buttons for a finger
    uint64_t   now_ms = 0;
};

enum class TourPress
{
    none,
    skip,
    back,
    next,
};

// `spot`: where the target is, window pixels (not found: the card in the middle).
TourPress tour_widget_draw(const TourWidgetState* state, const RetroUiSpot* spot, const UiPointer* pointer,
                           RetroUiFont* pixel_font, int32_t scale, float screen_width, float screen_height);

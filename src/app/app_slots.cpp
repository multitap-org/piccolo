// SAVE SLOTS in the app (app_slots.h). The slots and their pictures are the
// QUICK MENU's: read and uploaded in one place, whichever shows them.

#include "app_slots.h"

#include <cstdio>

#include <SDL3/SDL.h>

#include "app.h"
#include "button_guide.h"
#include "piccolo_text.h"
#include "quick_menu.h"
#include "slots_window.h"
#include "ui.h"
#include "ui_mode.h"
#include "video_texture.h"

#include "app_button_guide.h"
#include "app_second.h"
#include "app_states.h"
#include "app_ui_modes.h"

static_assert(SLOTS_WINDOW_COUNT == QUICK_MENU_SLOT_LAST - QUICK_MENU_SLOT_FIRST + 1, "a card for every slot");

// app_open_widget's: a game runs.
void app_slots_open(App* app)
{
    AppSlots* slots = &app->slots;
    if (slots->open)
    {
        return;
    }
    slots->open = true;
    slots->opening = true;
    slots->on = SlotsWindowFocus::card;
    app->modes.quick_menu.slots_shown = true;
    quick_menu_refresh(&app->modes.quick_menu);
}

void app_slots_closed(App* app)
{
    app->slots.open = false;
    app->modes.quick_menu.slots_shown = false;
}

// The slot in use; with the quick slot in use (nothing picked yet), the one
// saved last, else the first.
static uint32_t slot_in_use(const App* app)
{
    uint32_t slot = app->session.state_slot;
    if (slot < QUICK_MENU_SLOT_FIRST || slot > QUICK_MENU_SLOT_LAST)
    {
        slot = quick_menu_latest_slot(&app->modes.quick_menu, QUICK_MENU_SLOT_FIRST);
    }
    return slot < QUICK_MENU_SLOT_FIRST || slot > QUICK_MENU_SLOT_LAST ? QUICK_MENU_SLOT_FIRST : slot;
}

// PREVIOUS SLOT / NEXT SLOT (hotkeys): the slot before or after the one in
// use, around at the ends. Only in the game: SAVE SLOTS and QUICK MENU have
// their own way to pick one.
void app_slots_step(App* app, int32_t direction)
{
    if (!game_has_keyboard(app))
    {
        return;
    }
    if (app->session.state_slot == QUICK_SLOT)
    {
        // Nothing picked yet: outside the QUICK MENU and SAVE SLOTS, what was read may be another game's.
        quick_menu_read_slots(&app->modes.quick_menu, &app->session);
    }
    uint32_t card = slot_in_use(app) - QUICK_MENU_SLOT_FIRST;
    card = (card + (direction < 0 ? SLOTS_WINDOW_COUNT - 1u : 1u)) % SLOTS_WINDOW_COUNT;
    app->session.state_slot = QUICK_MENU_SLOT_FIRST + card;
    char text[64] = {};
    std::snprintf(text, sizeof(text), piccolo_text(&app->strings, Str::status_slot), app->session.state_slot);
    set_status(app, text);
}

void app_slots_view(App* app, UiView* view)
{
    AppSlots* slots = &app->slots;
    view->slots_shown = slots->open && ui_top(&app->ui) == UiLayer::slots;   // (under anything else: out of sight)
    view->slots_opening = slots->opening;
    slots->opening = false;
    if (!view->slots_shown)
    {
        return;
    }
    const QuickMenu* menu = &app->modes.quick_menu;
    SlotsWindowState* state = &view->slots;
    *state = {};
    state->strings = &app->strings;
    state->picked = slot_in_use(app) - QUICK_MENU_SLOT_FIRST;
    state->now_ms = SDL_GetTicks();
    state->touch = app->phone_ui;
    state->no_load = app_second_rewind_off(app);
    uint32_t latest = quick_menu_latest_slot(menu, QUICK_SLOT);   // (the quick slot may be it: then none here, as in QUICK MENU)
    for (uint32_t c = 0; c < SLOTS_WINDOW_COUNT; c++)
    {
        uint32_t slot = QUICK_MENU_SLOT_FIRST + c;
        const StateSlotInfo* info = &menu->slots[slot];
        const UiPicture* thumb = &menu->thumbs[slot];
        SlotsWindowCard* card = &state->cards[c];
        std::snprintf(card->name, sizeof(card->name), "%s %u", piccolo_text(&app->strings, Str::quick_menu_slot), slot);
        quick_menu_slot_when(info, card->when, sizeof(card->when));
        card->used = info->used;
        card->unreadable = info->unreadable;
        card->latest = slot == latest;
        if (info->used && thumb->shown && thumb->width > 0 && thumb->height > 0)
        {
            card->picture = thumb->texture.ui_texture;
            card->picture_width = thumb->width;
            card->picture_height = thumb->height;
            video_texture_uv_max(&thumb->texture, &card->u_max, &card->v_max);
        }
    }
    if (app->input_state.button_guide.driver != ButtonGuideDriver::mouse)   // (a finger or the mouse: nothing to name)
    {
        app_input_driver_keys(app, InputAction::hotkey_save_state, false, state->save_key, sizeof(state->save_key));
        app_input_driver_keys(app, InputAction::hotkey_load_state, false, state->load_key, sizeof(state->load_key));
    }
}

void app_slots_apply(App* app, const UiActions* actions)
{
    if (!app->slots.open)
    {
        return;
    }
    const SlotsWindowAction* action = &actions->slots;
    if (action->focused)
    {
        app->session.state_slot = QUICK_MENU_SLOT_FIRST + action->card;   // F2 / F4 follow it
        app->slots.on = action->on;
    }
    if (action->save)
    {
        save_state_from(app);   // (closes it)
    }
    else if (action->load)
    {
        load_state_from(app);   // (closes it)
    }
    else if (action->close)
    {
        app_close(app, UiLayer::slots);
    }
}

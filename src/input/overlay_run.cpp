#include "overlay_run.h"

#include <cmath>
#include <cstdlib>

void overlay_run_clear(OverlayRun* run)
{
    *run = OverlayRun{};
}

static void make_slots(OverlayRun* run, const PadExtras* extras)
{
    size_t slots = 0;
    for (size_t i = 0; i < extras->extras.size(); i++)
    {
        slots += 1 + extras->extras[i].entries.size();
    }
    if (run->slots.size() == slots && run->first.size() == extras->extras.size())
    {
        return;
    }
    overlay_run_clear(run);
    run->slots.resize(slots);
    uint32_t at = 0;
    for (size_t i = 0; i < extras->extras.size(); i++)
    {
        run->first.push_back(at);
        at += 1 + static_cast<uint32_t>(extras->extras[i].entries.size());
    }
}

// Whether picking it from a menu turns it on until it's picked again.
static bool goes_on(const OverlayRun* run, const PadExtraAction* action)
{
    InputAction hotkey = InputAction::count;
    if (action->kind == PadExtraKind::hotkey && input_action_parse(action->id.c_str(), &hotkey))
    {
        return (hotkey == InputAction::hotkey_fast_forward && !run->forward_on) || hotkey == InputAction::hotkey_rewind ||
               hotkey == InputAction::hotkey_slow_motion;
    }
    return action->kind == PadExtraKind::turbo;
}

// One frame of a macro: from its press to its end, again while held if it repeats.
static uint16_t macro_frame(OverlaySlot* slot, const InputMacro* macro, bool down)
{
    uint32_t total = input_macro_frames(macro);
    if (!slot->playing && down && !slot->down && total > 0)
    {
        slot->playing = true;
        slot->frame = 0;
    }
    if (slot->playing && slot->frame >= total)
    {
        slot->playing = macro->repeat && down;
        slot->frame = 0;
    }
    if (!slot->playing)
    {
        return 0;
    }
    uint32_t end = 0;
    for (size_t s = 0; s < macro->steps.size(); s++)
    {
        end += macro->steps[s].frames;
        if (slot->frame < end)
        {
            slot->frame++;
            return macro->steps[s].buttons;
        }
    }
    return 0;
}

static void play_action(OverlayRun* run, OverlaySlot* slot, const PadExtraAction* action, bool down, const InputSystem* input)
{
    const char* core = input->core_name.c_str();
    switch (action->kind)
    {
    case PadExtraKind::combo:
    {
        const InputCombo* combo = input_combo(input, core, action->id.c_str());
        run->buttons |= down && combo != nullptr ? combo->buttons : static_cast<uint16_t>(0);
        break;
    }
    case PadExtraKind::macro:
    {
        const InputMacro* macro = input_macro(input, core, action->id.c_str());
        run->buttons |= macro != nullptr ? macro_frame(slot, macro, down) : static_cast<uint16_t>(0);
        break;
    }
    case PadExtraKind::turbo:
    {
        long button = std::strtol(action->id.c_str(), nullptr, 10);
        bool pressed = down && slot->held_frames / INPUT_TURBO_DEFAULT % 2 == 0;
        if (pressed && button >= 0 && button < static_cast<long>(INPUT_PAD_BUTTON_COUNT))
        {
            run->buttons = static_cast<uint16_t>(run->buttons | (1u << button));
        }
        break;
    }
    case PadExtraKind::hotkey:
    {
        InputAction hotkey = InputAction::count;
        bool plays = input_action_parse(action->id.c_str(), &hotkey) && input_action_is_fired_hotkey(hotkey);
        slot->hotkey = plays ? hotkey : InputAction::count;
        if (down && plays)
        {
            run->hotkey_held[static_cast<uint32_t>(hotkey)] = true;
            run->hotkey_pressed[static_cast<uint32_t>(hotkey)] |= !slot->down;
        }
        break;
    }
    case PadExtraKind::key:
        if (down && run->key_count < OVERLAY_KEYS_MAX)
        {
            run->keys[run->key_count] = &action->id;
            run->key_count++;
        }
        break;
    case PadExtraKind::mouse:
        if (down)
        {
            InputFrameMouse button = action->id == "right"    ? InputFrameMouse::right
                                     : action->id == "middle" ? InputFrameMouse::middle
                                                              : InputFrameMouse::left;
            run->mouse_buttons = static_cast<uint16_t>(run->mouse_buttons | (1u << static_cast<uint32_t>(button)));
        }
        break;
    case PadExtraKind::count:
        break;
    }
    slot->held_frames = down ? slot->held_frames + 1 : 0;
    slot->down = down;
}

void overlay_run_update(OverlayRun* run, const PadExtras* extras, const PadExtrasPlay* play, const InputSystem* input)
{
    make_slots(run, extras);
    run->buttons = 0;
    run->mouse_buttons = 0;
    run->key_count = 0;
    for (uint32_t a = 0; a < INPUT_ACTION_COUNT; a++)
    {
        run->hotkey_held[a] = false;
        run->hotkey_pressed[a] = false;
    }
    run->mouse_dx += play->mouse_dx;
    run->mouse_dy += play->mouse_dy;
    for (size_t i = 0; i < extras->extras.size() && i < PAD_EXTRAS_MAX; i++)
    {
        const PadExtra* extra = &extras->extras[i];
        const PadExtraPlay* one = &play->plays[i];
        OverlaySlot* slots = &run->slots[run->first[i]];
        if (extra->shape == PadExtraShape::button)
        {
            play_action(run, &slots[0], &extra->action, one->held, input);
        }
        else if (extra->shape == PadExtraShape::mouse_area && one->tapped)
        {
            run->mouse_tap_left = OVERLAY_TAP_FRAMES;
        }
        for (size_t e = 0; pad_extra_is_menu(extra) && e < extra->entries.size(); e++)
        {
            const PadExtraAction* action = &extra->entries[e];
            OverlaySlot* slot = &slots[1 + e];
            if (one->picked == static_cast<int32_t>(e))
            {
                bool lasts = goes_on(run, action);
                slot->on = lasts && !slot->on;
                slot->tap_left = lasts ? 0 : OVERLAY_TAP_FRAMES;
            }
            play_action(run, slot, action, slot->on || slot->tap_left > 0, input);
            slot->tap_left -= slot->tap_left > 0 ? 1u : 0u;
        }
    }
    if (run->mouse_tap_left > 0)
    {
        run->mouse_tap_left--;
        run->mouse_buttons = static_cast<uint16_t>(run->mouse_buttons | (1u << static_cast<uint32_t>(InputFrameMouse::left)));
    }
}

bool overlay_run_goes_on(const OverlayRun* run, size_t extra, size_t entry)
{
    size_t slot = extra < run->first.size() ? run->first[extra] + 1 + entry : run->slots.size();
    if (slot >= run->slots.size())
    {
        return false;
    }
    return run->slots[slot].on || (run->forward_on && run->slots[slot].hotkey == InputAction::hotkey_fast_forward);
}

// A key pressed whose hotkey a menu keeps going stops it.
static void stop_by_key(OverlayRun* run, InputFrame* frame)
{
    for (size_t i = 0; i < run->slots.size(); i++)
    {
        OverlaySlot* slot = &run->slots[i];
        uint32_t a = static_cast<uint32_t>(slot->hotkey);
        if (slot->on && a < INPUT_ACTION_COUNT && frame->pressed[a])
        {
            slot->on = false;
            run->hotkey_held[a] = false;
            run->hotkey_pressed[a] = false;
            run->key_stopped[a] = true;
        }
    }
    for (uint32_t a = 0; a < INPUT_ACTION_COUNT; a++)
    {
        run->key_stopped[a] = run->key_stopped[a] && frame->held[a];
        frame->held[a] = frame->held[a] && !run->key_stopped[a];
        frame->pressed[a] = frame->pressed[a] && !run->key_stopped[a];
    }
}

void overlay_run_merge(OverlayRun* run, InputFrame* frame)
{
    stop_by_key(run, frame);
    for (uint32_t a = 0; a < INPUT_ACTION_COUNT; a++)
    {
        frame->held[a] = frame->held[a] || run->hotkey_held[a];
        frame->pressed[a] = frame->pressed[a] || run->hotkey_pressed[a];
    }
    frame->mouse_buttons[0] = static_cast<uint16_t>(frame->mouse_buttons[0] | run->mouse_buttons);
    float dx = std::trunc(run->mouse_dx);
    float dy = std::trunc(run->mouse_dy);
    run->mouse_dx -= dx;
    run->mouse_dy -= dy;
    frame->mouse_dx[0] = static_cast<int16_t>(frame->mouse_dx[0] + static_cast<int16_t>(dx));
    frame->mouse_dy[0] = static_cast<int16_t>(frame->mouse_dy[0] + static_cast<int16_t>(dy));
}

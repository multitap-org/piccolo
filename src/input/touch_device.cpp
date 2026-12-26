#include "touch_device.h"

#include <SDL3/SDL_log.h>

#include "input_devices.h"

// Whether two devices' controllers share a port (any port either is on).
static bool share_a_port(const InputSystem* input, uint32_t device_a, uint32_t device_b)
{
    for (uint32_t p = 0; p < INPUT_PORT_COUNT; p++)
    {
        bool has_a = false;
        bool has_b = false;
        for (size_t m = 0; m < input->ports[p].size(); m++)
        {
            uint32_t controller = input->ports[p][m];
            if (controller < input->controllers.size())
            {
                has_a = has_a || input->controllers[controller].device_id == device_a;
                has_b = has_b || input->controllers[controller].device_id == device_b;
            }
        }
        if (has_a && has_b)
        {
            return true;
        }
    }
    return false;
}

// A real gamepad on the touch pad's port pressed something: the player there
// picked up a controller (Andrés: a gamepad on another port, another
// player, leaves the touch pad alone).
static bool real_gamepad_played(const TouchDevice* touch, const InputSystem* input)
{
    if (!touch->plugged)
    {
        return false;
    }
    for (size_t i = 0; i < input->devices.devices.size(); i++)
    {
        const InputDevice* device = &input->devices.devices[i];
        if (device->kind != InputDeviceKind::gamepad || !device->connected || device->game_only || device->retropad ||
            device->id == touch->device || !share_a_port(input, device->id, touch->device))
        {
            continue;
        }
        for (uint32_t b = 0; b < INPUT_BUTTON_COUNT; b++)
        {
            if (device->held[b] != 0)
            {
                return true;
            }
        }
    }
    return false;
}

uint32_t touch_device_plug_retropad(InputSystem* input, const char* key, const char* name)
{
    uint32_t id = input_devices_add(&input->devices, InputDeviceKind::gamepad, key, name);
    InputDevice* device = input_devices_find(&input->devices, id);
    if (device != nullptr)
    {
        device->retropad = true;               // hands a RetroPad (the layouts' parts)
        device->shares_port1 = true;           // on port 1 at once, a gamepad's START still takes port 1
        device->ignore = InputIgnore::no;      // (a finger held on a stick isn't a stuck receiver)
    }
    input_add_controllers_for_device(input, id);
    return id;
}

void touch_device_update(TouchDevice* touch, InputSystem* input, bool enabled, bool automatic, bool finger_began,
                         bool playing, const RetroPad* pad)
{
    if (enabled && !touch->plugged)
    {
        touch->device = touch_device_plug_retropad(input, TOUCH_DEVICE_KEY, "TOUCH PAD");
        touch->plugged = true;
        SDL_Log("Touch pad: plugged in");
    }
    else if (!enabled && touch->plugged)
    {
        input_devices_disconnect(&input->devices, touch->device);   // (plugged again later: the same device comes back)
        touch->plugged = false;
        SDL_Log("Touch pad: unplugged");
    }
    // AUTO: a real gamepad hides it, a finger on the screen brings it back.
    if (automatic)
    {
        if (real_gamepad_played(touch, input))
        {
            touch->hidden = true;
        }
        touch->hidden = touch->hidden && !finger_began;
    }
    else
    {
        touch->hidden = false;
    }
    if (touch->plugged)
    {
        RetroPad none;
        const RetroPad* state = playing && touch_device_visible(touch) ? pad : &none;
        input_devices_set_retropad(&input->devices, touch->device, state->buttons, state->analog);
    }
}

bool touch_device_in_use(const TouchDevice* touch)
{
    return touch->plugged && !touch->hidden;
}

bool touch_device_visible(const TouchDevice* touch)
{
    return touch_device_in_use(touch) && !touch->put_away;
}

void touch_device_show(TouchDevice* touch)
{
    touch->hidden = false;
    touch->put_away = false;
}

void touch_device_put_away(TouchDevice* touch)
{
    touch->put_away = true;
}

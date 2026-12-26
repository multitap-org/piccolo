#pragma once

// The touch pad as a device of the input router, with no GUI (Andrés,
// 2026-11-20): a "TOUCH PAD" gamepad that hands a RetroPad
// (input_devices_set_retropad, as phones' pads do), so START joins a port and
// remaps, turbo and DEVICES all work on it. The on-screen pad (onscreen_pad.h)
// draws it and says what the fingers hold; what is decided here:
//
//   - Plugged while the SHOW setting allows it, unplugged otherwise (plugged
//     again later, the same device comes back: its port and remaps stay).
//   - On port 1 from the moment it is there (shares_port1), a gamepad's START
//     still takes port 1.
//   - AUTO hides it when a real gamepad on a port it shares is played; a
//     finger that touches the screen brings it back.
//   - The router gets what the fingers held while the game is played, else
//     nothing held.

#include <cstdint>

#include "input_bindings.h"
#include "input_devices.h"
#include "retropad.h"

// The on-screen pads' keys in the router (touch_device_plug_retropad): the
// touch pad's and the browser page's.
constexpr const char* TOUCH_DEVICE_KEY = "touch";
constexpr const char* TOUCH_DEVICE_WEB_KEY = "screen";

// An on-screen pad: no remap and no turbo of its own (Andrés, 2026-12-21),
// its layout editor (EDIT LAYOUT) places what it plays, a turbo button
// included. The remapper doesn't open for it and REMAP is greyed on it.
inline bool touch_device_screen_pad(const InputDevice* device)
{
    return device != nullptr && device->kind == InputDeviceKind::gamepad &&
           (device->guid == TOUCH_DEVICE_KEY || device->guid == TOUCH_DEVICE_WEB_KEY);
}

struct TouchDevice
{
    bool     plugged = false;
    uint32_t device = 0;      // in the router while plugged
    bool     hidden = false;  // AUTO: a real gamepad played (a finger touching the screen shows it again)
    bool     put_away = false;   // the player hid it (its square, the QUICK MENU): only they bring it back
};

// Every frame before input_update: plugs or unplugs the device as `enabled`;
// with `automatic` (SHOW AUTO) hides it when a real gamepad on its port plays
// and shows it again when `finger_began` (a finger went down this frame), else
// never hidden. While plugged hands the router `pad`'s buttons when `playing`
// (the game is played, the pad not being edited) and it isn't hidden, else
// nothing held.
void touch_device_update(TouchDevice* touch, InputSystem* input, bool enabled, bool automatic, bool finger_began,
                         bool playing, const RetroPad* pad);

// The pad is there for the player: plugged, not hidden by a real gamepad nor put away.
bool touch_device_visible(const TouchDevice* touch);
// The same, put away or not: the touch screen is what is played with (SHOW on
// ON, or on AUTO with no gamepad playing). The overlay's squares go by it.
bool touch_device_in_use(const TouchDevice* touch);

// Shows it again whatever AUTO or the player decided (EDIT LAYOUT starts).
void touch_device_show(TouchDevice* touch);
// The player hides it.
void touch_device_put_away(TouchDevice* touch);

// A gamepad that hands a RetroPad (the touch pad, the browser page's pad) put
// into the router under `key` / `name`: on port 1 at once (shares_port1, a
// gamepad's START still takes port 1), its controllers added, a finger held
// on a stick not taken for a stuck receiver. Returns its device id; unplug it
// with input_devices_disconnect (the same device comes back when plugged again).
uint32_t touch_device_plug_retropad(InputSystem* input, const char* key, const char* name);

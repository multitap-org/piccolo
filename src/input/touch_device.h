#pragma once

// The touch pad as a device of the input router, with no GUI (Andrés,
// 2026-11-20): a "TOUCH PAD" gamepad that hands a RetroPad
// (input_devices_set_retropad, as phones' pads do), so START joins a port and
// remaps, turbo and DEVICES all work on it. The on-screen pad (onscreen_pad.h)
// draws it and says what the fingers hold; what is decided here:
//
//   - Plugged while the SHOW setting allows it, unplugged otherwise (plugged
//     again later, the same device comes back: its port and remaps stay).
//   - It joins a port with its START, as any other (Andrés, 2026-12-27: "para
//     usar un device se presione algo, incluso el touchpad").
//   - AUTO hides it when a real gamepad that shares its port, or is on none
//     yet, is played; a finger that touches the screen brings it back. Hidden,
//     its place on the port is that gamepad's for START.
//   - The player shows or hides it by hand (the overlay's square, the QUICK
//     MENU, the hotkey) for this game only, whatever SHOW says and without
//     changing it (Andrés, 2026-12-26).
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

enum class TouchByHand
{
    none,     // SHOW decides
    shown,
    hidden,
};

struct TouchDevice
{
    bool     plugged = false;
    uint32_t device = 0;      // in the router while plugged
    bool     hidden = false;  // AUTO: a real gamepad played (a finger touching the screen shows it again)
    bool     allowed = false; // SHOW has it: ON, or AUTO with a touch screen
    TouchByHand by_hand = TouchByHand::none;
    bool     squares_by_hand = false;   // the overlay's squares came with it, where SHOW has none
};

// Every frame before input_update: plugs or unplugs the device as `enabled`
// (SHOW) or the player says;
// with `automatic` (SHOW AUTO) hides it when a real gamepad on its port plays
// and shows it again when `finger_began` (a finger went down this frame), else
// never hidden. While plugged hands the router `pad`'s buttons when `playing`
// (the game is played, the pad not being edited) and it isn't hidden, else
// nothing held.
void touch_device_update(TouchDevice* touch, InputSystem* input, bool enabled, bool automatic, bool finger_began,
                         bool playing, const RetroPad* pad);

// The pad is there for the player: plugged, and by hand or by SHOW (not hidden by a real gamepad).
bool touch_device_visible(const TouchDevice* touch);
// Whether the overlay's squares show: the touch screen is what is played with
// (SHOW on ON, or on AUTO with no gamepad playing), the pad hidden by hand or
// not; or the pad was shown by hand.
bool touch_device_in_use(const TouchDevice* touch);

// The player shows it, until they hide it. Where SHOW shows it already, SHOW
// decides again (AUTO goes on giving way to a gamepad).
void touch_device_show(TouchDevice* touch);
// The player hides it. `squares_stay`: from the overlay's own square, which stays.
void touch_device_hide(TouchDevice* touch, bool squares_stay);
// SHOW decides again: the game ended, or SHOW changed.
void touch_device_forget(TouchDevice* touch);
// EDIT LAYOUT starts: no longer hidden, by a gamepad or by hand.
void touch_device_unhide(TouchDevice* touch);

// A gamepad that hands a RetroPad (the touch pad, the browser page's pad) put
// into the router under `key` / `name` as a screen_pad, its controllers added, a finger held
// on a stick not taken for a stuck receiver. Returns its device id; unplug it
// with input_devices_disconnect (the same device comes back when plugged again).
uint32_t touch_device_plug_retropad(InputSystem* input, const char* key, const char* name);

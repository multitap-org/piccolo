#pragma once

// TOOLS > DEVICES: the devices connected now and the paired ones (Andrés,
// 2026-12-20: a window of its own, not part of SETTINGS > NETWORK).
//
//   +- DEVICES ----------------------------------------------------+
//   |   CONNECTED NOW        PAIRED DEVICES                         |
//   |   (a card each)        (a card each: both directions)         |
//   +--------------------------------------------------------------+
//
// DEVICES (Andrés, 2026-11-25: one record per device, pairing v3 page):
// CONNECTED NOW lists the connections, ours to a device (FILE MANAGER's)
// and theirs to us; PAIRED DEVICES has one card per paired device with both
// directions: PERMISSIONS GRANTED HERE (checkboxes, only what that device
// uses; FILE TRANSFER and SETTINGS for an unsigned build only after the red
// question, net_caps_ui.h) and PERMISSIONS GRANTED ON <NAME> (read only, the
// other device decides; the last it said). CONNECT opens FILE MANAGER
// connected to it; FORGET unpairs. Every action names its device by key.
// No PAIR button here (Andrés, 2026-12-15): pairing is an action, TOOLS >
// PAIR A DEVICE does it.
//
// Drawing only: what it shows is NETWORK's state and what is pressed goes into
// its action (net_window.h: net_window_state, net_window_apply).

#include <cstdint>
#include <string>

#include "net_caps_ui.h"
#include "net_window.h"

#include "retro_ui_font.h"

// What it keeps between frames: the red question asked for a card's
// checkbox, and FORGET's (the device by key: the list may change meanwhile).
struct DevicesWindow
{
    bool        open = false;
    NetCapsUnsignedAsk ask;
    bool        forget_asking = false;   // FORGET pressed: its NO / YES question is up
    std::string forget_name;
    uint8_t     forget_key[NET_KEY_SIZE] = {};
};

void devices_window_draw(DevicesWindow* window, const NetWindowState* state, RetroUiFont* pixel_font, int32_t scale,
                         NetWindowAction* action);

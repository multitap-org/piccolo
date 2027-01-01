#pragma once

// device_game.h's other device, over FILE MANAGER's connection (the app has
// one NetShareLink, for one device at a time). While device_game_busy, only
// the worker takes the link's listings and ended copies: the app's own loop
// leaves them alone, and doesn't connect it to another device.

#include <cstdint>
#include <string>

#include "device_game.h"
#include "net_noise.h"   // NET_KEY_SIZE
#include "net_share_link.h"

struct DeviceGameLink
{
    NetShareLink*      link = nullptr;       // started
    uint8_t            key[NET_KEY_SIZE] = {};   // the device's (device_address_split)
    std::string        beacon;               // SETTINGS' beacon server ("" = only this network)
    NetShareLinkStatus status;               // the worker's own (net_share_link_status)
};

// A source that uses `link`, which outlives the run.
DeviceGameSource device_game_link_source(DeviceGameLink* link);

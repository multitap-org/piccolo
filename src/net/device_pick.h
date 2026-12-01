#pragma once

// What is picked in a list of devices to connect to or pair with (FILE
// TRANSFER's connect box; TOOLS > PAIR's list), held by what it is and not by
// its row (Andrés, 2026-11-30, n11). The lists change while they are shown:
// devices on this network come and go, newest first, so a row kept as a number
// comes to mean another device, or a device turns into ENTER A CODE. A device
// on this network is held by its address; a paired one (across the internet)
// by its key. Each frame the window asks for the pick's row in the list as it
// is now; a device that left is no longer picked (device_pick_follow).
// piccoletto holds PAIR's pick the same way (its PairPick, be1fa89).
//
// Also here, from the same status: whether a picked paired device is known
// not to give us FILE TRANSFER (n-granted: CONNECT grey, no connection).
//
// No GUI: the windows keep a DevicePick and draw from its row.

#include <cstdint>

#include "net_address.h"
#include "net_noise.h"
#include "net_share_link.h"

enum class DevicePickKind
{
    none,
    found,    // a device on this network: `address`
    paired,   // a paired device, across the internet: `key`
    code,     // ENTER A CODE (pair across the internet with the code the other shows)
};

struct DevicePick
{
    DevicePickKind kind = DevicePickKind::none;
    NetAddress     address;
    uint8_t        key[NET_KEY_SIZE] = {};
};

// The pick of `row` in the status' found list (none when out of range).
DevicePick device_pick_found(const NetShareLinkStatus* status, int32_t row);
// The pick of `row` in the status' paired list (none when out of range).
DevicePick device_pick_paired(const NetShareLinkStatus* status, int32_t row);
DevicePick device_pick_code();

// The row of the pick in the found / paired list as it is now; -1 when the
// pick is something else or its device is no longer there.
int32_t device_pick_found_row(const NetShareLinkStatus* status, const DevicePick* pick);
int32_t device_pick_paired_row(const NetShareLinkStatus* status, const DevicePick* pick);

// A picked device that is no longer in its list is no longer picked.
void device_pick_follow(DevicePick* pick, const NetShareLinkStatus* status);

// The picked device is paired and its last word was that we may not use FILE
// TRANSFER there. Its record's `granted` is what it said at our last
// connection, or in a grant it sent while connected to us; 0 is never taken as
// a no: a device that paired with us (we were the host) has 0 until it says,
// and older lists have 0 too. A device on this network is matched to its
// record by the start of its key (discovery's key id).
bool device_pick_denies_share(const NetShareLinkStatus* status, const DevicePick* pick);

// CHECK AGAIN (FILE MANAGER, Andrés 2026-12-01): connected to a piccolo whose
// last word was no FILE TRANSFER only to read what it gives us now (the
// client keeps that as its record's `granted`). What the connection's status
// says of it, each frame after CONNECT was asked:
enum class DevicePickCheck
{
    waiting,        // still connecting
    granted,        // connected with FILE TRANSFER: stay, the pane opens
    still_denied,   // connected without it: disconnect at once (CONNECT stays grey)
    failed,         // didn't connect (the refusal says why)
};
DevicePickCheck device_pick_check_step(const NetShareLinkStatus* status);

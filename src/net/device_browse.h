#pragma once

// LOAD GAME's look at another device: one of its folders at a time, listed on
// a thread of its own over device_game.h's source, so the window goes on while
// the device connects or doesn't answer. No GUI.
//
// Main thread only, but for its worker.

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "device_game.h"

enum class DeviceBrowseStep
{
    idle,
    connecting,
    listing,
    done,     // `entries` is the folder
    failed,   // `answer` says why
};

struct DeviceBrowseStatus
{
    DeviceBrowseStep           step = DeviceBrowseStep::idle;
    std::string                address;   // what was asked
    DeviceGameAnswer           answer = DeviceGameAnswer::ok;
    std::vector<NetShareEntry> entries;
};

struct DeviceBrowse
{
    std::mutex         lock;     // guards `status`
    DeviceBrowseStatus status;
    DeviceGameSource   source;
    std::atomic<bool>  cancel{false};
    std::atomic<bool>  ended{false};
    std::thread        worker;
};

// Asks for the folder at `address` (device_address.h; the device alone: its
// shared folders). One at a time: another one going is stopped first.
void device_browse_start(DeviceBrowse* browse, const DeviceGameSource* source, const char* address);
// Cheap enough for every frame: `entries` only comes with `done`, once (the
// step is `idle` after `done` or `failed` was given).
void device_browse_take(DeviceBrowse* browse, DeviceBrowseStatus* status);
// Is the worker using the other device's connection?
bool device_browse_busy(const DeviceBrowse* browse);
// Stops it and waits for the worker (it gives up within a few milliseconds).
void device_browse_stop(DeviceBrowse* browse);

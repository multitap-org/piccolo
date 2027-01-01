// device_game.h's other device, over FILE MANAGER's connection (device_game_link.h).

#include "device_game_link.h"

#include <chrono>
#include <cstring>
#include <thread>
#include <vector>

#include "host_hex.h"

constexpr uint32_t WAIT_MS = 5;
// How long this network's devices have to answer before the beacon is asked.
constexpr double   NETWORK_SECONDS = 1.5;
constexpr double   BUSY_RETRY_SECONDS = 1.0;   // the device has too many copies going: asked again

static double seconds_since(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

static void wait_a_little()
{
    std::this_thread::sleep_for(std::chrono::milliseconds(WAIT_MS));
}

// Connected to the device that is wanted, and not to the one before it?
static bool is_connected(const DeviceGameLink* link)
{
    const NetShareLinkStatus* status = &link->status;
    return status->state == NetShareLinkState::ready && status->device >= 0 &&
           static_cast<size_t>(status->device) < status->paired_devices.size() &&
           std::memcmp(status->paired_devices[static_cast<size_t>(status->device)].key, link->key, NET_KEY_SIZE) == 0;
}

static int32_t found_row(const DeviceGameLink* link)
{
    for (size_t i = 0; i < link->status.found.size(); i++)
    {
        const NetFoundDevice* device = &link->status.found[i];
        if (device->key_id_known && std::memcmp(device->key_id, link->key, sizeof(device->key_id)) == 0)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

static int32_t paired_row(const DeviceGameLink* link)
{
    for (size_t i = 0; i < link->status.paired_devices.size(); i++)
    {
        if (std::memcmp(link->status.paired_devices[i].key, link->key, NET_KEY_SIZE) == 0)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

// Did the try that is going end without a connection?
static bool try_ended(DeviceGameLink* link, NetClientRefusal* refusal)
{
    std::vector<NetClientEvent> events;
    net_share_link_take_events(link->link, &events);
    bool ended = false;
    for (size_t i = 0; i < events.size(); i++)
    {
        if (events[i].type == NetClientEventType::refused || events[i].type == NetClientEventType::closed)
        {
            ended = true;
            *refusal = events[i].refusal;
        }
    }
    return ended;
}

static DeviceGameAnswer link_connect(void* user, double seconds, const std::atomic<bool>* cancel)
{
    DeviceGameLink* link = static_cast<DeviceGameLink*>(user);
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    bool tried_network = false;
    bool tried_beacon = false;
    bool trying = false;
    while (seconds_since(start) < seconds)
    {
        if (*cancel)
        {
            return DeviceGameAnswer::cancelled;
        }
        net_share_link_status(link->link, &link->status);
        if (is_connected(link))
        {
            return (link->status.caps & NET_CAP_SHARE) != 0 ? DeviceGameAnswer::ok : DeviceGameAnswer::not_allowed;
        }
        NetClientRefusal refusal = NetClientRefusal::none;
        if (trying && try_ended(link, &refusal))
        {
            trying = false;
            if (refusal == NetClientRefusal::not_paired)
            {
                return DeviceGameAnswer::not_allowed;
            }
        }
        int32_t found = found_row(link);
        int32_t paired = paired_row(link);
        if (paired < 0)
        {
            return DeviceGameAnswer::not_allowed;   // forgotten here
        }
        if (!trying && found >= 0 && !tried_network)
        {
            tried_network = true;
            trying = net_share_link_connect(link->link, link->status.found[static_cast<size_t>(found)].address, false);
        }
        else if (!trying && !tried_beacon && (tried_network || seconds_since(start) >= NETWORK_SECONDS))
        {
            tried_beacon = true;
            net_share_link_set_beacon(link->link, link->beacon.c_str());
            trying = net_share_link_connect_paired(link->link, static_cast<uint32_t>(paired));
        }
        else if (!trying && tried_beacon && (tried_network || seconds_since(start) >= 2.0 * NETWORK_SECONDS))
        {
            return DeviceGameAnswer::away;
        }
        wait_a_little();
    }
    return DeviceGameAnswer::away;
}

static DeviceGameAnswer link_list(void* user, const char* path, std::vector<NetShareEntry>* entries,
                                  const std::atomic<bool>* cancel)
{
    DeviceGameLink* link = static_cast<DeviceGameLink*>(user);
    net_share_link_list(link->link, path);
    while (true)
    {
        std::string listed;
        NetShareStatus status = NetShareStatus::ok;
        bool ended = net_share_link_listing(link->link, &listed, &status, entries) && listed == path;
        if (ended && status == NetShareStatus::ok)
        {
            return DeviceGameAnswer::ok;
        }
        if (ended && status == NetShareStatus::not_found)
        {
            return DeviceGameAnswer::not_found;
        }
        net_share_link_status(link->link, &link->status);
        if (!is_connected(link))
        {
            return DeviceGameAnswer::away;
        }
        if (ended)
        {
            return DeviceGameAnswer::failed;
        }
        if (*cancel)
        {
            return DeviceGameAnswer::cancelled;
        }
        wait_a_little();
    }
}

static DeviceGameAnswer answer_of(NetShareStatus status)
{
    switch (status)
    {
        case NetShareStatus::ok:
        case NetShareStatus::same:
            return DeviceGameAnswer::ok;
        case NetShareStatus::not_found:
            return DeviceGameAnswer::not_found;
        case NetShareStatus::no_space:
            return DeviceGameAnswer::no_space;
        case NetShareStatus::timed_out:
            return DeviceGameAnswer::away;   // connected, but nothing comes any more
        default:
            return DeviceGameAnswer::failed;
    }
}

// Waits for the copy `id`. False when it didn't end: `answer` says why.
static bool wait_copy(DeviceGameLink* link, uint32_t id, std::atomic<uint64_t>* copied, const std::atomic<bool>* cancel,
                      NetShareClientDone* ended, DeviceGameAnswer* answer)
{
    bool cancelling = false;
    while (true)
    {
        std::vector<NetShareClientDone> done;
        net_share_link_take_done(link->link, &done);
        for (size_t i = 0; i < done.size(); i++)
        {
            if (done[i].copy.id == id)
            {
                *ended = done[i];
                *answer = DeviceGameAnswer::cancelled;
                return !cancelling || ended->status == NetShareStatus::ok;
            }
        }
        net_share_link_status(link->link, &link->status);
        if (!is_connected(link))
        {
            *answer = *cancel ? DeviceGameAnswer::cancelled : DeviceGameAnswer::away;
            return false;
        }
        NetShareProgress progress;
        NetShareClientCopy copy;
        uint32_t queued = 0;
        net_share_link_progress(link->link, &progress, &copy, &queued);
        bool running = progress.role != NetShareRole::none && copy.id == id;
        if (running)
        {
            *copied = progress.done;
        }
        if (cancelling && !running && queued == 0)
        {
            *answer = DeviceGameAnswer::cancelled;   // it hadn't begun: nothing is told about it
            return false;
        }
        if (*cancel && !cancelling)
        {
            cancelling = true;
            net_share_link_cancel(link->link);   // its part file stays
        }
        wait_a_little();
    }
}

static DeviceGameAnswer link_get(void* user, const char* into, const char* local, const char* remote,
                                 const NetShareEntry* file, std::atomic<uint64_t>* copied, std::string* hash,
                                 const std::atomic<bool>* cancel)
{
    DeviceGameLink* link = static_cast<DeviceGameLink*>(user);
    hash->clear();
    while (!*cancel)
    {
        uint32_t id = net_share_link_get_into(link->link, into, local, remote, file->size, file->mtime,
                                              NET_SHARE_PUT_REPLACE);
        NetShareClientDone ended;
        DeviceGameAnswer answer = DeviceGameAnswer::failed;
        if (!wait_copy(link, id, copied, cancel, &ended, &answer))
        {
            return answer;
        }
        if (ended.status != NetShareStatus::busy)
        {
            if (ended.hashed)
            {
                char text[2 * NET_SHARE_HASH_SIZE + 1] = {};
                host_bytes_to_hex(ended.hash, NET_SHARE_HASH_SIZE, text, sizeof(text));
                *hash = text;
            }
            // A connection that drops ends the copy before its state says so.
            net_share_link_status(link->link, &link->status);
            return ended.status == NetShareStatus::failed && !is_connected(link) ? DeviceGameAnswer::away
                                                                                 : answer_of(ended.status);
        }
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        while (!*cancel && seconds_since(start) < BUSY_RETRY_SECONDS)
        {
            wait_a_little();
        }
    }
    return DeviceGameAnswer::cancelled;
}

DeviceGameSource device_game_link_source(DeviceGameLink* link)
{
    DeviceGameSource source;
    source.user = link;
    source.connect = link_connect;
    source.list = link_list;
    source.get = link_get;
    return source;
}

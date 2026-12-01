#include "device_pick.h"

#include <cstring>

#include "net_trust.h"

// --- State: what a row is ---------------------------------------------------

DevicePick device_pick_found(const NetShareLinkStatus* status, int32_t row)
{
    DevicePick pick;
    if (row >= 0 && static_cast<size_t>(row) < status->found.size())
    {
        pick.kind = DevicePickKind::found;
        pick.address = status->found[static_cast<size_t>(row)].address;
    }
    return pick;
}

DevicePick device_pick_paired(const NetShareLinkStatus* status, int32_t row)
{
    DevicePick pick;
    if (row >= 0 && static_cast<size_t>(row) < status->paired_devices.size())
    {
        pick.kind = DevicePickKind::paired;
        std::memcpy(pick.key, status->paired_devices[static_cast<size_t>(row)].key, sizeof(pick.key));
    }
    return pick;
}

DevicePick device_pick_code()
{
    DevicePick pick;
    pick.kind = DevicePickKind::code;
    return pick;
}

// --- State: where a pick is now ---------------------------------------------

int32_t device_pick_found_row(const NetShareLinkStatus* status, const DevicePick* pick)
{
    if (pick->kind != DevicePickKind::found)
    {
        return -1;
    }
    for (size_t i = 0; i < status->found.size(); i++)
    {
        if (net_address_equal(status->found[i].address, pick->address))
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

int32_t device_pick_paired_row(const NetShareLinkStatus* status, const DevicePick* pick)
{
    if (pick->kind != DevicePickKind::paired)
    {
        return -1;
    }
    for (size_t i = 0; i < status->paired_devices.size(); i++)
    {
        if (std::memcmp(status->paired_devices[i].key, pick->key, sizeof(pick->key)) == 0)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

void device_pick_follow(DevicePick* pick, const NetShareLinkStatus* status)
{
    bool gone = (pick->kind == DevicePickKind::found && device_pick_found_row(status, pick) < 0) ||
                (pick->kind == DevicePickKind::paired && device_pick_paired_row(status, pick) < 0);
    if (gone)
    {
        *pick = DevicePick{};
    }
}

// --- State: what a paired device lets us use --------------------------------

// The paired record of the picked device; nullptr when it is not paired (or
// not a device).
static const NetTrustedDevice* picked_record(const NetShareLinkStatus* status, const DevicePick* pick)
{
    int32_t row = device_pick_paired_row(status, pick);
    if (row >= 0)
    {
        return &status->paired_devices[static_cast<size_t>(row)];
    }
    row = device_pick_found_row(status, pick);
    if (row < 0)
    {
        return nullptr;
    }
    const NetShareLinkFound* found = &status->found[static_cast<size_t>(row)];
    if (!found->key_id_known)
    {
        return nullptr;
    }
    for (size_t i = 0; i < status->paired_devices.size(); i++)
    {
        if (std::memcmp(status->paired_devices[i].key, found->key_id, NET_DISCOVERY_KEY_ID_SIZE) == 0)
        {
            return &status->paired_devices[i];
        }
    }
    return nullptr;
}

bool device_pick_denies_share(const NetShareLinkStatus* status, const DevicePick* pick)
{
    const NetTrustedDevice* record = picked_record(status, pick);
    return record != nullptr && record->granted != 0 && (record->granted & NET_CAP_SHARE) == 0;
}

// --- State: CHECK AGAIN -----------------------------------------------------

DevicePickCheck device_pick_check_step(const NetShareLinkStatus* status)
{
    if (status->state == NetShareLinkState::ready)
    {
        return (status->caps & NET_CAP_SHARE) != 0 ? DevicePickCheck::granted : DevicePickCheck::still_denied;
    }
    if (status->state == NetShareLinkState::connecting)
    {
        return DevicePickCheck::waiting;
    }
    // Idle (or off): a connect clears the last refusal, so one here is this try's.
    return status->refusal != NetClientRefusal::none || status->state == NetShareLinkState::off
               ? DevicePickCheck::failed
               : DevicePickCheck::waiting;
}

#include "speed_summary.h"

#include <cstddef>
#include <cstring>

const NetSpeedSummary* speed_summary_find(const std::vector<NetSpeedSummary>* results, const uint8_t* key)
{
    for (size_t i = 0; results != nullptr && i < results->size(); i++)
    {
        if (std::memcmp((*results)[i].key, key, NET_KEY_SIZE) == 0)
        {
            return &(*results)[i];
        }
    }
    return nullptr;
}

void speed_summary_add(std::vector<NetSpeedSummary>* results, const uint8_t* key, const NetSpeedResult* result)
{
    NetSpeedSummary* summary = nullptr;
    for (size_t i = 0; i < results->size() && summary == nullptr; i++)
    {
        if (std::memcmp((*results)[i].key, key, NET_KEY_SIZE) == 0)
        {
            summary = &(*results)[i];
        }
    }
    if (summary == nullptr)
    {
        NetSpeedSummary entry;
        std::memcpy(entry.key, key, NET_KEY_SIZE);
        results->push_back(entry);
        summary = &results->back();
    }
    bool down = result->direction == NetSpeedDirection::down;
    uint32_t* best = down ? &summary->down_kbps : &summary->up_kbps;
    uint32_t* last_asked = down ? &summary->down_last_asked : &summary->up_last_asked;
    bool* tested = down ? &summary->down_tested : &summary->up_tested;
    if (result->asked_kbps <= *last_asked)
    {
        *best = 0;   // a new test (its first, lowest step)
    }
    *last_asked = result->asked_kbps;
    *tested = true;
    if (result->loss_per_mille <= NET_SPEED_SUMMARY_MAX_LOSS && result->got_kbps > *best)
    {
        *best = result->got_kbps;
    }
}
